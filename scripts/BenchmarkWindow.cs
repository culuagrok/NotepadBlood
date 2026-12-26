using System;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

// Use the same external observation for both UI frameworks. No internal timers.
public static class BenchmarkWindow {
    delegate bool WindowCallback(IntPtr window, IntPtr param);
    [DllImport("user32.dll")] static extern bool EnumWindows(WindowCallback cb, IntPtr data);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window, out uint pid);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr window, StringBuilder buf, int capacity);
    [DllImport("user32.dll")] static extern IntPtr SendMessageTimeoutW(IntPtr window, uint msg, IntPtr wp, IntPtr lp, uint flags, uint ms, out IntPtr result);
    [DllImport("user32.dll")] static extern bool PostMessageW(IntPtr window, uint msg, IntPtr wp, IntPtr lp);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string cls, string name);
    [DllImport("winmm.dll")] static extern uint timeBeginPeriod(uint ms);
    [DllImport("winmm.dll")] static extern uint timeEndPeriod(uint ms);

    public sealed class Sample {
        public double idle_cpu_ms, key_median_ms, key_p95_ms, key_max_ms;
        public double ready_ms, cpu_ms, working_mib, private_mib, peak_working_mib, close_ms;
    }

    public static Sample Measure(string exe, string dir, string file, string title, bool editProbe = false) {
        var start = new ProcessStartInfo(exe) {
            UseShellExecute = false, WorkingDirectory = dir
        };
        start.Environment.Remove("NOTEPAD_BLOOD_PROFILE");
        // This historical edit probe targets RichEdit in both builds.
        if (editProbe) start.Environment["NOTEPAD_BLOOD_ENGINE"] = "richedit";
        else start.Environment.Remove("NOTEPAD_BLOOD_ENGINE");
        start.Environment["APPDATA"] = dir;
        start.Environment["LOCALAPPDATA"] = dir;
        if (file.Length != 0) start.ArgumentList.Add(file);
        using var p = new Process {StartInfo = start};
        IntPtr main = IntPtr.Zero;
        var caption = new StringBuilder(512);
        int id = -1;
        WindowCallback cb = (hwnd, arg) => {
            GetWindowThreadProcessId(hwnd, out uint owner);
            if (owner != id || !IsWindowVisible(hwnd)) return true;
            GetWindowText(hwnd, caption, caption.Capacity);
            if (!caption.ToString().Contains(title, StringComparison.OrdinalIgnoreCase)) return true;
            // WM_NULL probes the UI thread without issuing an editor command.
            if (SendMessageTimeoutW(hwnd, 0, IntPtr.Zero, IntPtr.Zero, 2, 200, out _) == IntPtr.Zero) return true;
            main = hwnd;
            return false;
        };
        bool timer = timeBeginPeriod(1)==0;
        try {
            var clock = Stopwatch.StartNew();
            p.Start();
            id = p.Id;
            while (true) {
                EnumWindows(cb, IntPtr.Zero);
                if (main != IntPtr.Zero) break;
                if (p.HasExited) throw new Exception("Exited before ready: " + p.ExitCode);
                if (clock.ElapsedMilliseconds > 120000) throw new Exception("No responsive visible editor titled " + title + ". Last title: " + caption);
                Thread.Sleep(2);
            }
            var sample = new Sample { ready_ms = clock.Elapsed.TotalMilliseconds };
            Thread.Sleep(1000);
            p.Refresh();
            sample.cpu_ms = p.TotalProcessorTime.TotalMilliseconds;
            sample.working_mib = p.WorkingSet64 / 1048576d;
            sample.private_mib = p.PrivateMemorySize64 / 1048576d;
            sample.peak_working_mib = p.PeakWorkingSet64 / 1048576d;
            if (editProbe) {
                var edit = FindWindowEx(main, IntPtr.Zero, "RICHEDIT50W", null);
                if (edit == IntPtr.Zero) throw new Exception("No RichEdit in benchmark window");
                Thread.Sleep(4000);
                p.Refresh();
                sample.idle_cpu_ms = p.TotalProcessorTime.TotalMilliseconds - sample.cpu_ms;
                // Measure synchronous WM_CHAR handling, including any wait
                // for a busy UI thread. Display presentation is excluded.
                var keys = new double[160];
                for (int i=0; i<keys.Length; ++i) {
                    clock.Restart();
                    if (SendMessageTimeoutW(edit, 0x102, (IntPtr)'x', (IntPtr)1, 2, 5000, out _) == IntPtr.Zero)
                        throw new Exception("Typing timed out");
                    keys[i] = clock.Elapsed.TotalMilliseconds;
                    Thread.Sleep(25);
                }
                Array.Sort(keys);
                sample.key_median_ms = (keys[79]+keys[80])/2;
                sample.key_p95_ms = keys[151];
                sample.key_max_ms = keys[159];
            }
            clock.Restart();
            if (!PostMessageW(main, 0x10, IntPtr.Zero, IntPtr.Zero) || !p.WaitForExit(15000))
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
