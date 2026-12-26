#requires -Version 7.4
# Phase 5 cross-backend smoke test:
# 1. Runs NotepadBlood.exe in Blood-engine mode (--engine), edits/saves Unicode LF, creates an unsaved draft,
#    switches to Dark theme, waits for the 3s timed checkpoint, and force-kills the process.
# 2. Reopens the exact recovered profile with the default RichEdit fallback build and verifies identical recovery.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $root 'build\NotepadBlood.exe'
$folder = Join-Path $root "build\smoke-engine-$([Guid]::NewGuid().ToString('N'))"
$profileDir = Join-Path $folder 'NotepadBlood'
$session = Join-Path $profileDir 'session.json'
$file = Join-Path $folder 'Hội An.md'
if (Get-Process -Name NotepadBlood -ErrorAction SilentlyContinue) { throw 'Close Notepad Blood before running the engine smoke test.' }
New-Item -ItemType Directory -Path $folder | Out-Null
[IO.File]::WriteAllText($file, "# engine smoke test 📝`r`n")
if (!('SmokeWindow' -as [type])) {
    Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class SmokeWindow {
    [DllImport("user32", SetLastError=true)]
    public static extern bool PostMessage(IntPtr h, uint msg, IntPtr w, IntPtr l);
}
"@
}
function Invoke-Backend([int[]]$Commands, [string]$ArgList, [switch]$UseEngine, [switch]$Crash) {
    $envMap = @{ LOCALAPPDATA = $folder }
    if ($UseEngine) {
        $envMap['NOTEPAD_BLOOD_ENGINE'] = 'blood'
        $envMap['NOTEPAD_BLOOD_PROFILE'] = $profileDir
    }
    $options = @{
        FilePath = $exe
        WorkingDirectory = $folder
        Environment = $envMap
        WindowStyle = 'Hidden'
        PassThru = $true
    }
    if ($ArgList) { $options.ArgumentList = $ArgList }
    $process = Start-Process @options
    try {
        for ($i = 0; $i -lt 100; $i++) {
            Start-Sleep -Milliseconds 100
            $process.Refresh()
            if ($process.HasExited) { throw "Early exit $($process.ExitCode)" }
            if ($process.MainWindowHandle -and $process.MainWindowTitle.EndsWith('Notepad Blood')) { break }
        }
        if (!$process.MainWindowHandle -or !$process.MainWindowTitle.EndsWith('Notepad Blood')) { throw 'Editor did not initialize.' }
        foreach ($command in $Commands) {
            if (![SmokeWindow]::PostMessage($process.MainWindowHandle, 0x111, $command, 0)) { throw 'Command delivery failed.' }
            Start-Sleep -Milliseconds 150
        }
        if ($Crash) {
            for ($i = 0; $i -lt 80; $i++) {
                if (Test-Path -LiteralPath $session) {
                    $saved = Get-Content -LiteralPath $session -Raw | ConvertFrom-Json
                    if ($saved.tabs.Count -eq 2 -and $saved.tabs[1].dirty -and $saved.tabs[1].text -and $saved.theme -eq 1) { break }
                }
                Start-Sleep -Milliseconds 100
            }
            if ($i -eq 80) { throw 'No complete timed checkpoint from Blood engine.' }
            $process.Kill()
            $process.WaitForExit()
            return $saved
        }
        if (!$process.WaitForExit(10000)) { throw 'Fallback editor failed to shut down.' }
        if ($process.ExitCode -ne 0) { throw "Exit code $($process.ExitCode)" }
    } finally {
        if (!$process.HasExited) { $process.Kill() }
        $process.Dispose()
    }
    Get-Content -LiteralPath $session -Raw | ConvertFrom-Json
}

# Step 1: Run Blood-engine backend, save Unicode LF, create draft via F5 (77), dark theme (21), force kill!
$first = Invoke-Backend -UseEngine -Crash -ArgList '"Hội An.md"' -Commands 61,3,1,77,21
if ([IO.File]::ReadAllText($file) -cne "# engine smoke test 📝`n") { throw 'Engine Unicode LF save failed.' }
if ($first.tabs.Count -ne 2 -or !$first.tabs[1].dirty -or !$first.tabs[1].text) { throw 'Engine draft checkpoint failed.' }

# Step 2: Reopen recovered session in the default RichEdit fallback build!
$second = Invoke-Backend -Commands 8,10
if ($second.active -ne 0 -or $second.theme -ne 1 -or $second.tabs[1].text -cne $first.tabs[1].text) {
    throw 'Fallback RichEdit build did not recover Blood-engine draft cleanly.'
}
"[$(Get-Date -Format o)] Passed Blood-engine Unicode save, forced-exit draft recovery, and RichEdit fallback reopen." |
    Tee-Object -FilePath "$root\logs\smoke.log" -Append
