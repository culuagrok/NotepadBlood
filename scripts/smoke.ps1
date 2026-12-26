#requires -Version 7.4
param([switch]$Capture, [switch]$Features)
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
function Get-TestNote($Parent) {
    for ($i=0; $i -lt 50; ++$i) {
        $children = Get-CimInstance Win32_Process -Filter "ParentProcessId=$($Parent.Id) AND Name='NotepadBlood.exe'"
        foreach ($child in $children) {
            if ($child.ExecutablePath -ne $exe -or $child.CommandLine -notmatch ' --window \d+$') { continue }
            $note = Get-Process -Id $child.ProcessId
            if ($note.MainWindowHandle -and $note.MainWindowTitle.EndsWith('Notepad Blood')) { return $note }
        }
        Start-Sleep -Milliseconds 150
    }
    throw 'The independent sticky note did not open.'
}
function Invoke-TestEditor([int[]]$Commands, [switch]$First) {
    $options = @{
        FilePath = $exe
        WorkingDirectory = $folder
        Environment = @{ LOCALAPPDATA = $folder }
        WindowStyle = 'Hidden'
        PassThru = $true
    }
    if ($First) { $options.ArgumentList = '"Hội An.md"' }
    $note = $null
    $process = Start-Process @options
    try {
        for ($i = 0; $i -lt 100; $i++) {
            Start-Sleep -Milliseconds 100
            $process.Refresh()
            if ($process.HasExited) { throw "Early exit $($process.ExitCode)" }
            if ($process.MainWindowHandle -and $process.MainWindowTitle.EndsWith('Notepad Blood')) { break }
        }
        if (!$process.MainWindowHandle -or !$process.MainWindowTitle.EndsWith('Notepad Blood')) { throw 'Editor did not initialize.' }
        if ($Features -and !$First) { $note = Get-TestNote $process }
        foreach ($command in $Commands) {
            if ($Features -and $command -eq 10) {
                if (!$note) { $note = Get-TestNote $process }
                if (![SmokeWindow]::PostMessage($note.MainWindowHandle, 0x111, 10, 0) -or !$note.WaitForExit(8000) -or $note.ExitCode) {
                    throw 'The sticky note failed to close.'
                }
            }
            if (![SmokeWindow]::PostMessage($process.MainWindowHandle, 0x111, $command, 0)) { throw 'Command delivery failed.' }
            Start-Sleep -Milliseconds 150
            if ($Features -and $command -eq 21) { Start-Sleep -Seconds 4 }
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
        if (!$process.WaitForExit(10000)) { throw 'Editor failed to shut down.' }
        if ($process.ExitCode -ne 0) { throw "Exit code $($process.ExitCode)" }
    } finally {
        if ($note -and !$note.HasExited) { $note.Kill() }
        if (!$process.HasExited) { $process.Kill() }
        $process.Dispose()
    }
    Get-Content -LiteralPath $session -Raw | ConvertFrom-Json
}
if ($Features) {
    $fixture = @'
# Offline preview
Inline math $x^2+y^2=z^2$

$$\int_0^1 x^2\,dx = \frac{1}{3}$$

~~~mermaid
graph LR
  Draft --> Saved
  Draft --> Sticky
~~~
'@
    [IO.File]::WriteAllText($file, $fixture)
    $first = Invoke-TestEditor -First -Commands 35,21,35,1,50,16,10
    $paths = @(Get-ChildItem "$folder\NotepadBlood\window-*.json")
    if ($paths.Count -ne 1 -or $first.tabs.Count -ne 1) { throw 'Window isolation failed.' }
    $note = Get-Content $paths[0] -Raw | ConvertFrom-Json
    if (!$note.sticky -or !$note.pinned -or !$note.tabs[0].dirty -or !$note.tabs[0].text.Contains('<!-- tasks -->')) {
        throw 'Sticky draft missing.'
    }
    $second = Invoke-TestEditor -Commands 10
    $restored = Get-Content $paths[0] -Raw | ConvertFrom-Json
    if ($restored.tabs[0].text -cne $note.tabs[0].text -or $second.tabs.Count -ne 1) { throw 'Sticky restore failed.' }
    "[$(Get-Date -Format o)] Passed moving unsaved tab to a sticky window, separate recovery and restart." |
        Tee-Object -FilePath "$root\logs\smoke.log" -Append
    return
}
$first = Invoke-TestEditor -First -Commands 40,3,1,50,35,34,34,21,10
if ([IO.File]::ReadAllText($file) -cne "# SMOKE TEST 📝`r`n") { throw 'Unicode save failed.' }
if ($first.tabs.Count -ne 2 -or !$first.tabs[1].dirty -or !$first.tabs[1].text.Contains('<!-- tasks -->')) { throw 'Draft checkpoint failed.' }
$second = Invoke-TestEditor -Commands 8,10
if ($second.active -ne 0 -or $second.theme -ne 1 -or !$second.preview -or $second.tabs[1].text -cne $first.tabs[1].text) { throw 'Restart failed.' }
"[$(Get-Date -Format o)] Passed launch, Unicode save, tab editing, preview, sticky toggle, theme, quit and restart." |
    Tee-Object -FilePath "$root\logs\smoke.log" -Append

