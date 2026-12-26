#requires -Version 7.4
param([switch]$Capture)
# Exercise only the process started here. It has its own session and fixture.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $root 'build\NotepadBlood.exe'
$folder = Join-Path $root "build\smoke-$([Guid]::NewGuid().ToString('N'))"
$session = Join-Path $folder 'NotepadBlood\session.json'
$file = Join-Path $folder 'Hội An.md'
if (Get-Process -Name NotepadBlood -ErrorAction SilentlyContinue) { throw 'Close Notepad Blood before running the smoke test.' }
New-Item -ItemType Directory -Path $folder | Out-Null
[IO.File]::WriteAllText($file, "# smoke test 📝`r`n")
if (!('SmokeWindow' -as [type])) {
    Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class SmokeWindow {
    [DllImport("user32", SetLastError=true)]
    public static extern bool PrintWindow(IntPtr hwnd, IntPtr dc, uint flags);
    [DllImport("user32")]
    public static extern bool GetWindowRect(IntPtr hwnd, [Out] int[] rect);
    [DllImport("user32")]
    public static extern bool PostMessage(IntPtr h, uint msg, IntPtr w, IntPtr l);
}
"@
}
function Invoke-TestEditor([int[]]$Commands, [switch]$First, [switch]$Crash, [switch]$Forward) {
    $options = @{
        FilePath = $exe
        WorkingDirectory = $folder
        Environment = @{ LOCALAPPDATA = $folder; NOTEPAD_BLOOD_PROFILE = $null; NOTEPAD_BLOOD_ENGINE = 'richedit' }
        WindowStyle = 'Hidden'
        PassThru = $true
    }
    if ($First) { $options.ArgumentList = '"Hội An.md"' }
    $process = Start-Process @options
    try {
        for ($i = 0; $i -lt 100; $i++) {
            Start-Sleep -Milliseconds 100
            $process.Refresh()
            if ($process.HasExited) { throw "Early exit $($process.ExitCode)" }
            if ($process.MainWindowHandle -and $process.MainWindowTitle.EndsWith('Notepad Blood')) { break }
        }
        if (!$process.MainWindowHandle -or !$process.MainWindowTitle.EndsWith('Notepad Blood')) { throw 'Editor did not initialize.' }
        if ($Forward) {
            [IO.File]::WriteAllText("$folder\sample.ts", "const value = 42;")
            $options.ArgumentList = '--richedit sample.ts'
            $sender = Start-Process @options
            try {
                if (!$sender.WaitForExit(8000) -or $sender.ExitCode) { throw 'Second launch did not forward its file.' }
            } finally {
                if (!$sender.HasExited) { $sender.Kill() }
                $sender.Dispose()
            }
            for ($i=0; $i -lt 50; $i++) {
                $process.Refresh()
                if ($process.MainWindowTitle.StartsWith('sample.ts')) { break }
                Start-Sleep -Milliseconds 100
            }
            if (!$process.MainWindowTitle.StartsWith('sample.ts')) { throw 'Forwarded tab did not open.' }
        }
        foreach ($command in $Commands) {
            if (![SmokeWindow]::PostMessage($process.MainWindowHandle, 0x111, $command, 0)) { throw 'Command delivery failed.' }
            Start-Sleep -Milliseconds 150
            if ($Capture -and $command -eq 21) {
                Add-Type -AssemblyName System.Drawing
                $rect = [int[]]::new(4)
                $h = $process.MainWindowHandle
                if (![SmokeWindow]::GetWindowRect($h, $rect)) { throw "Cannot measure the window" }
                $bmp = [Drawing.Bitmap]::new(($rect[2]-$rect[0]), ($rect[3]-$rect[1]))
                $graphics = [Drawing.Graphics]::FromImage($bmp)
                $dc = $graphics.GetHdc()
                try { $ok = [SmokeWindow]::PrintWindow($h, $dc, 2) }
                finally { $graphics.ReleaseHdc($dc); $graphics.Dispose() }
                try {
                    if (!$ok) { throw "Could not capture the test window" }
                    $bmp.Save("$root\build\smoke.png", [Drawing.Imaging.ImageFormat]::Png)
                } finally { $bmp.Dispose() }
            }
        }
        if ($Crash) {
            # Stop only our disposable process after its own timed checkpoint.
            for ($i=0; $i -lt 80; $i++) {
                if (Test-Path -LiteralPath $session) {
                    $saved = Get-Content -LiteralPath $session -Raw | ConvertFrom-Json
                    if ($saved.tabs.Count -eq 2 -and $saved.tabs[1].dirty -and $saved.theme -eq 1) { break }
                }
                Start-Sleep -Milliseconds 100
            }
            if ($i -eq 80) { throw 'No complete timed checkpoint.' }
            $process.Kill()
            $process.WaitForExit()
            return $saved
        }
        if (!$process.WaitForExit(10000)) { throw 'Editor failed to shut down.' }
        if ($process.ExitCode -ne 0) { throw "Exit code $($process.ExitCode)" }
    } finally {
        if (!$process.HasExited) { $process.Kill() }
        $process.Dispose()
    }
    Get-Content -LiteralPath $session -Raw | ConvertFrom-Json
}
$first = Invoke-TestEditor -First -Crash -Commands 61,3,1,77,21
if ([IO.File]::ReadAllText($file) -cne "# smoke test 📝`n") { throw 'Unicode save failed.' }
if ($first.tabs.Count -ne 2 -or !$first.tabs[1].dirty -or !$first.tabs[1].text) { throw 'Draft checkpoint failed.' }
$second = Invoke-TestEditor -Commands 8,10
if ($second.active -ne 0 -or $second.theme -ne 1 -or $second.tabs[1].text -cne $first.tabs[1].text) { throw 'Restart failed.' }
$third = Invoke-TestEditor -Forward -Commands 10
if ($third.tabs.Count -ne 3 -or $third.tabs[2].path -ne "$folder\sample.ts" -or $third.tabs[1].text -cne $first.tabs[1].text) {
    throw 'Forwarded file or inactive draft missing.'
}
"[$(Get-Date -Format o)] Passed Unicode save, timed recovery, restart, theme, file forwarding and quit." |
    Tee-Object -FilePath "$root\logs\smoke.log" -Append
