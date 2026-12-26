using System;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

// External observation harness supporting both the RichEdit baseline and the
// Blood engine (--engine) using the exact same readiness and memory probes as
// BenchmarkWindow.cs, plus first-paint, input-to-paint, recovery pause, and scroll FPS.
public static class EngineBenchmarkWindow {
    delegate bool WindowCallback(IntPtr window, IntPtr param);
    [StructLayout(LayoutKind.Sequential)] struct RECT { public int Left, Top, Right, Bottom; }
    [StructLayout(LayoutKind.Sequential)] struct BITMAPINFOHEADER {
        public uint biSize; public int biWidth, biHeight; public ushort biPlanes, biBitCount;
        public uint biCompression, biSizeImage; public int biXPelsPerMeter, biYPelsPerMeter;
        public uint biClrUsed, biClrImportant;
    }

    [DllImport("user32.dll")] static extern bool EnumWindows(WindowCallback cb, IntPtr data);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window, out uint pid);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr window, StringBuilder buf, int capacity);
    [DllImport("user32.dll")] static extern IntPtr SendMessageTimeoutW(IntPtr window, uint msg, IntPtr wp, IntPtr lp, uint flags, uint ms, out IntPtr result);
    [DllImport("user32.dll")] static extern bool PostMessageW(IntPtr window, uint msg, IntPtr wp, IntPtr lp);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string cls, string name);
    [DllImport("user32.dll")] static extern bool GetClientRect(IntPtr hwnd, out RECT r);
    [DllImport("user32.dll")] static extern IntPtr GetDC(IntPtr hwnd);
    [DllImport("user32.dll")] static extern int ReleaseDC(IntPtr hwnd, IntPtr dc);
    [DllImport("user32.dll")] static extern bool UpdateWindow(IntPtr hwnd);
    [DllImport("user32.dll")] static extern bool PrintWindow(IntPtr hwnd, IntPtr hdcBlt, uint nFlags);
    [DllImport("gdi32.dll")] static extern IntPtr CreateCompatibleDC(IntPtr dc);
    [DllImport("gdi32.dll")] static extern bool DeleteDC(IntPtr dc);
    [DllImport("gdi32.dll")] static extern IntPtr CreateDIBSection(IntPtr dc, ref BITMAPINFOHEADER bmi, uint usage, out IntPtr bits, IntPtr section, uint offset);
    [DllImport("gdi32.dll")] static extern IntPtr SelectObject(IntPtr dc, IntPtr obj);
    [DllImport("gdi32.dll")] static extern bool DeleteObject(IntPtr obj);
    [DllImport("winmm.dll")] static extern uint timeBeginPeriod(uint ms);
    [DllImport("winmm.dll")] static extern uint timeEndPeriod(uint ms);

    public sealed class Sample {
        public double ready_ms, first_paint_ms, cpu_ms, working_mib, private_mib, peak_working_mib, close_ms;
        public double idle_cpu_ms, first_edit_ms;
        public double key_median_ms, key_p95_ms, key_max_ms;
        public double paint_median_ms, paint_p95_ms, paint_max_ms;
        public double recovery_pause_ms, scroll_fps;
    }

    static bool HasPaintedContent(IntPtr edit) {
        if (!GetClientRect(edit, out RECT rc)) return false;
        int w = Math.Min(Math.Max(rc.Right - rc.Left, 0), 400);
        int h = Math.Min(Math.Max(rc.Bottom - rc.Top, 0), 200);
        if (w < 16 || h < 16) return false;
        IntPtr sdc = GetDC(IntPtr.Zero);
        IntPtr mdc = CreateCompatibleDC(sdc);
        var bmi = new BITMAPINFOHEADER {
            biSize = (uint)Marshal.SizeOf<BITMAPINFOHEADER>(),
            biWidth = w, biHeight = -h, biPlanes = 1, biBitCount = 32
        };
        IntPtr bmp = CreateDIBSection(sdc, ref bmi, 0, out IntPtr bits, IntPtr.Zero, 0);
        bool painted = false;
        if (mdc != IntPtr.Zero && bmp != IntPtr.Zero && bits != IntPtr.Zero) {
            IntPtr old = SelectObject(mdc, bmp);
            // Try PW_CLIENTONLY | PW_RENDERFULLCONTENT first (works on both RichEdit and D2D),
            // then fall back to WM_PRINTCLIENT.
            bool ok = PrintWindow(edit, mdc, 3) ||
                      (SendMessageTimeoutW(edit, 0x0318, mdc, (IntPtr)4, 2, 1000, out _) != IntPtr.Zero);
            if (ok) {
                int count = w * h;
                int[] px = new int[count];
                Marshal.Copy(bits, px, 0, count);
                int bg = px[0] & 0xFFFFFF;
                int diff = 0;
                for (int i = 1; i < count; i += 3) {
                    if ((px[i] & 0xFFFFFF) != bg) {
                        diff++;
                        if (diff >= 20) { painted = true; break; }
                    }
                }
            }
            SelectObject(mdc, old);
        }
        if (bmp != IntPtr.Zero) DeleteObject(bmp);
        if (mdc != IntPtr.Zero) DeleteDC(mdc);
        ReleaseDC(IntPtr.Zero, sdc);
        return painted;
    }

    public static Sample Measure(string exe, string dir, string file, string title, bool useEngine, bool editProbe = false) {
        var start = new ProcessStartInfo(exe) {
            UseShellExecute = false, WorkingDirectory = dir
        };
        start.Environment["APPDATA"] = dir;
        start.Environment["LOCALAPPDATA"] = dir;
        if (useEngine) {
            start.Environment["NOTEPAD_BLOOD_ENGINE"] = "blood";
            start.Environment["NOTEPAD_BLOOD_PROFILE"] = System.IO.Path.Combine(dir, "NotepadBlood-Engine");
            start.ArgumentList.Add("--engine");
        } else {
            start.Environment.Remove("NOTEPAD_BLOOD_ENGINE");
            start.Environment.Remove("NOTEPAD_BLOOD_PROFILE");
        }
        if (file.Length != 0) start.ArgumentList.Add(file);
        using var p = new Process { StartInfo = start };
        IntPtr main = IntPtr.Zero;
        var caption = new StringBuilder(512);
        int id = -1;
        WindowCallback cb = (hwnd, arg) => {
            GetWindowThreadProcessId(hwnd, out uint owner);
            if (owner != id || !IsWindowVisible(hwnd)) return true;
            GetWindowText(hwnd, caption, caption.Capacity);
            if (!caption.ToString().Contains(title, StringComparison.OrdinalIgnoreCase)) return true;
            if (SendMessageTimeoutW(hwnd, 0, IntPtr.Zero, IntPtr.Zero, 2, 200, out _) == IntPtr.Zero) return true;
            main = hwnd;
            return false;
        };
        bool timer = timeBeginPeriod(1) == 0;
        try {
            var clock = Stopwatch.StartNew();
            p.Start();
            id = p.Id;
            while (true) {
                EnumWindows(cb, IntPtr.Zero);
                if (main != IntPtr.Zero) break;
                if (p.HasExited) throw new Exception("Exited before ready: " + p.ExitCode);
                if (clock.ElapsedMilliseconds > 180000)
                    throw new Exception("No responsive visible editor titled " + title + ". Last title: " + caption);
                Thread.Sleep(2);
            }
            var sample = new Sample { ready_ms = clock.Elapsed.TotalMilliseconds };

            string editClass = useEngine ? "NotepadBlood.Viewport" : "RICHEDIT50W";
            var edit = FindWindowEx(main, IntPtr.Zero, editClass, null);
            if (edit != IntPtr.Zero && file.Length > 0) {
                // Probe first painted text (capped at 5s after readiness).
                var paintLimit = clock.ElapsedMilliseconds + 5000;
                while (!HasPaintedContent(edit) && clock.ElapsedMilliseconds < paintLimit) {
                    UpdateWindow(edit);
                    SendMessageTimeoutW(main, 0, IntPtr.Zero, IntPtr.Zero, 2, 200, out _);
                    Thread.Sleep(2);
                }
                sample.first_paint_ms = clock.Elapsed.TotalMilliseconds;
            } else {
                sample.first_paint_ms = sample.ready_ms;
            }

            Thread.Sleep(1000);
            p.Refresh();
            sample.cpu_ms = p.TotalProcessorTime.TotalMilliseconds;
            sample.working_mib = p.WorkingSet64 / 1048576d;
            sample.private_mib = p.PrivateMemorySize64 / 1048576d;
            sample.peak_working_mib = p.PeakWorkingSet64 / 1048576d;

            if (editProbe) {
                if (edit == IntPtr.Zero) throw new Exception("No editor control (" + editClass + ") in benchmark window");
                Thread.Sleep(4000);
                p.Refresh();
                sample.idle_cpu_ms = p.TotalProcessorTime.TotalMilliseconds - sample.cpu_ms;

                var keys = new double[160];
                var paints = new double[160];
                for (int i = 0; i < keys.Length; ++i) {
                    clock.Restart();
                    if (SendMessageTimeoutW(edit, 0x102, (IntPtr)'x', (IntPtr)1, 2, 5000, out _) == IntPtr.Zero)
                        throw new Exception("Typing timed out");
                    // For Blood engine, drain the queued event by probing WM_NULL on main frame
                    // so we measure actual engine mutation + viewport sync (not just queue push).
                    if (useEngine) {
                        if (SendMessageTimeoutW(main, 0, IntPtr.Zero, IntPtr.Zero, 2, 5000, out _) == IntPtr.Zero)
                            throw new Exception("Engine drain timed out");
                    }
                    keys[i] = clock.Elapsed.TotalMilliseconds;
                    // Force paint (WM_PAINT via RedrawWindow/UpdateWindow) to measure input-to-paint latency.
                    UpdateWindow(edit);
                    SendMessageTimeoutW(edit, 0, IntPtr.Zero, IntPtr.Zero, 2, 5000, out _);
                    paints[i] = clock.Elapsed.TotalMilliseconds;
                    if (i == 0) sample.first_edit_ms = paints[0];
                    Thread.Sleep(25);
                }
                Array.Sort(keys);
                Array.Sort(paints);
                sample.key_median_ms = (keys[79] + keys[80]) / 2;
                sample.key_p95_ms = keys[151];
                sample.key_max_ms = keys[159];
                sample.paint_median_ms = (paints[79] + paints[80]) / 2;
                sample.paint_p95_ms = paints[151];
                sample.paint_max_ms = paints[159];

                // Measure longest UI-thread pause while the 3-second recovery checkpoint fires.
                var recWatch = Stopwatch.StartNew();
                double maxPause = 0;
                while (recWatch.ElapsedMilliseconds < 3800) {
                    clock.Restart();
                    if (SendMessageTimeoutW(main, 0, IntPtr.Zero, IntPtr.Zero, 2, 10000, out _) == IntPtr.Zero)
                        throw new Exception("Recovery probe timed out");
                    double dt = clock.Elapsed.TotalMilliseconds;
                    if (dt > maxPause) maxPause = dt;
                    Thread.Sleep(5);
                }
                sample.recovery_pause_ms = maxPause;

                // Measure sustained mouse-wheel scrolling frame rate (60 scroll steps + paint).
                const int scrollFrames = 60;
                clock.Restart();
                for (int f = 0; f < scrollFrames; ++f) {
                    IntPtr wp = (IntPtr)((unchecked((short)-120)) << 16);
                    SendMessageTimeoutW(edit, 0x020A, wp, IntPtr.Zero, 2, 5000, out _);
                    if (useEngine) {
                        SendMessageTimeoutW(main, 0, IntPtr.Zero, IntPtr.Zero, 2, 5000, out _);
                    }
                    UpdateWindow(edit);
                }
                double scrollSec = clock.Elapsed.TotalSeconds;
                sample.scroll_fps = scrollSec > 0 ? scrollFrames / scrollSec : 0;

                p.Refresh();
                sample.peak_working_mib = Math.Max(sample.peak_working_mib, p.PeakWorkingSet64 / 1048576d);
            }

            clock.Restart();
            if (!PostMessageW(main, 0x10, IntPtr.Zero, IntPtr.Zero) || !p.WaitForExit(30000))
                throw new Exception("WM_CLOSE did not exit the benchmark process");
            sample.close_ms = clock.Elapsed.TotalMilliseconds;
            if (p.ExitCode != 0) throw new Exception("Abnormal exit " + p.ExitCode);
            return sample;
        } finally {
            if (timer) timeEndPeriod(1);
            if (id > 0 && !p.HasExited) p.Kill();
        }
    }
}
