#requires -Version 7.4
param([switch]$CaptureScreenshot)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (Get-Process -Name NotepadBlood -ErrorAction SilentlyContinue) {
    throw 'Close Notepad Blood before running release verification.'
}

$zip = Join-Path $root 'build\NotepadBlood-win-x64.zip'
$sums = Join-Path $root 'build\SHA256SUMS'
if (!(Test-Path $zip) -or !(Test-Path $sums)) {
    throw 'Release assets missing. Run .\scripts\build.ps1 first.'
}

# 1. Verify SHA256SUMS and ZIP layout (NotepadBlood.exe + LICENSE only, 0 bundled DLLs)
$expectedLine = (Get-Content -Raw -LiteralPath $sums).Trim()
$actualHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $zip).Hash.ToLowerInvariant()
if ($expectedLine -ne "$actualHash  NotepadBlood-win-x64.zip") {
    throw "SHA256SUMS mismatch: expected '$actualHash  NotepadBlood-win-x64.zip', got '$expectedLine'"
}

Add-Type -AssemblyName System.IO.Compression.FileSystem
$archive = [IO.Compression.ZipFile]::OpenRead($zip)
try {
    $entries = @($archive.Entries | ForEach-Object { $_.FullName } | Sort-Object)
} finally { $archive.Dispose() }
if (($entries -join ',') -ne 'LICENSE,NotepadBlood.exe') {
    throw "Unexpected ZIP entries: $($entries -join ', ')"
}

$work = Join-Path $root "build\release-verify-$([Guid]::NewGuid().ToString('N'))"
$extract = Join-Path $work 'dist'
$profile = Join-Path $work 'profile'
New-Item -ItemType Directory -Path $extract, $profile | Out-Null

try {
    Expand-Archive -LiteralPath $zip -DestinationPath $extract -Force
    $exe = Join-Path $extract 'NotepadBlood.exe'
    $exeSize = (Get-Item $exe).Length
    if ($exeSize -gt 2MB) { throw "EXE exceeds 2 MiB budget: $exeSize bytes" }

    # Verify PE subsystem == Windows GUI (2) and stamped version matches app/package.blood
    $bytes = [IO.File]::ReadAllBytes($exe)
    $peOff = [BitConverter]::ToInt32($bytes, 0x3C)
    $subsys = [BitConverter]::ToUInt16($bytes, $peOff + 24 + 68)
    if ($subsys -ne 2) { throw "Expected Windows GUI subsystem (2), got $subsys" }
    $pkg = Get-Content -Raw (Join-Path $root 'app\package.blood')
    if ($pkg -notmatch 'version:\s*"(\d+\.\d+\.\d+)"') { throw 'No version in app/package.blood' }
    $expectedVer = $Matches[1]
    $actualVer = (Get-Item $exe).VersionInfo.FileVersion
    if ((Get-Item $exe).VersionInfo.ProductVersion -ne "$expectedVer-beta") { throw 'Expected beta product version' }
    if ($actualVer -ne $expectedVer) { throw "Version mismatch: EXE=$actualVer, package=$expectedVer" }

    if (!('ReleaseWin' -as [type])) {
        Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class ReleaseWin {
    [DllImport("user32", SetLastError=true)] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr w, IntPtr l);
    [DllImport("user32", SetLastError=true)] public static extern bool PrintWindow(IntPtr hwnd, IntPtr dc, uint flags);
    [DllImport("user32", SetLastError=true)] public static extern bool GetWindowRect(IntPtr hwnd, [Out] int[] rect);
    [DllImport("user32", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindowEx(IntPtr p, IntPtr a, string c, IntPtr n);
    [DllImport("user32")] public static extern IntPtr SendMessageTimeoutW(IntPtr h, uint m, IntPtr w, IntPtr l, uint f, uint t, out IntPtr r);
}
"@
    }

    function Run-Extracted([string[]]$ArgList, [int[]]$Commands, [switch]$Capture,
                           [string]$ExpectedControl = 'NotepadBlood.Viewport', [string]$BackendEnv) {
        $psi = [Diagnostics.ProcessStartInfo]::new($exe)
        $psi.UseShellExecute = $false
        $psi.WorkingDirectory = $work
        $psi.Environment.Remove('NOTEPAD_BLOOD_PROFILE') | Out-Null
        $psi.Environment.Remove('NOTEPAD_BLOOD_ENGINE') | Out-Null
        if ($BackendEnv) { $psi.Environment['NOTEPAD_BLOOD_ENGINE'] = $BackendEnv }
        $psi.Environment['APPDATA'] = $profile
        $psi.Environment['LOCALAPPDATA'] = $profile
        foreach ($a in $ArgList) { $psi.ArgumentList.Add($a) }
        $proc = [Diagnostics.Process]::Start($psi)
        try {
            for ($i = 0; $i -lt 100; $i++) {
                Start-Sleep -Milliseconds 50
                $proc.Refresh()
                if ($proc.HasExited) { throw "Early exit $($proc.ExitCode)" }
                if ($proc.MainWindowHandle -ne 0 -and $proc.MainWindowTitle.EndsWith('Notepad Blood')) { break }
            }
            if ($proc.MainWindowHandle -eq 0) { throw 'Window failed to appear' }
            $control = [ReleaseWin]::FindWindowEx($proc.MainWindowHandle, [IntPtr]::Zero, $ExpectedControl, [IntPtr]::Zero)
            if ($control -eq [IntPtr]::Zero) { throw "Expected editor control $ExpectedControl" }
            foreach ($cmd in $Commands) {
                [ReleaseWin]::PostMessage($proc.MainWindowHandle, 0x111, [IntPtr]$cmd, [IntPtr]::Zero) | Out-Null
                Start-Sleep -Milliseconds 180
            }
            if ($Capture) {
                Start-Sleep -Milliseconds 300
                Add-Type -AssemblyName System.Drawing
                $rect = [int[]]::new(4)
                [ReleaseWin]::GetWindowRect($proc.MainWindowHandle, $rect) | Out-Null
                $bmp = [Drawing.Bitmap]::new(($rect[2] - $rect[0]), ($rect[3] - $rect[1]))
                $g = [Drawing.Graphics]::FromImage($bmp)
                $dc = $g.GetHdc()
                try { $ok = [ReleaseWin]::PrintWindow($proc.MainWindowHandle, $dc, 2) }
                finally { $g.ReleaseHdc($dc); $g.Dispose() }
                try {
                    if (!$ok) { throw 'Screenshot capture failed' }
                    $bmp.Save((Join-Path $root 'docs\editor-engine.png'), [Drawing.Imaging.ImageFormat]::Png)
                } finally { $bmp.Dispose() }
            }
            [ReleaseWin]::PostMessage($proc.MainWindowHandle, 0x10, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
            if (!$proc.WaitForExit(10000) -or $proc.ExitCode -ne 0) {
                throw "Process failed to close cleanly (code=$($proc.ExitCode))"
            }
        } finally {
            if (!$proc.HasExited) { $proc.Kill() }
            $proc.Dispose()
        }
    }

    # 2. Clean-profile Blood engine run: open Unicode TS file, add unsaved draft tab, save & exit
    $sample = Join-Path $work 'example.ts'
    $tsSource = @(
        '// Notepad Blood — piece-tree engine + DirectWrite syntax highlighting'
        'export interface NoteTab {'
        '    readonly title: string;'
        '    readonly lines: number;'
        '    readonly dirty: boolean;'
        '}'
        ''
        'export function summarize(tabs: NoteTab[]): string {'
        '    const count = tabs.length;'
        '    return `Hội An 📝 — ${count} active tabs`;'
        '}'
        ''
        'export const DEFAULT_ZOOM = 100;'
        'export const MAX_HISTORY_BYTES = 16 * 1024 * 1024;'
    ) -join "`r`n"
    [IO.File]::WriteAllText($sample, $tsSource, [Text.UTF8Encoding]::new($false))

    if ($CaptureScreenshot) {
        # Capture the default editor in Dark theme.
        Run-Extracted -ArgList @($sample) -Commands @(21) -Capture
    }

    # No switches or environment overrides. Check the actual window class
    # as well as the shared session path, since both backends use this schema.
    Run-Extracted -ArgList @($sample) -Commands @(1, 77)
    $sessionPath = Join-Path $profile 'NotepadBlood\session.json'
    $engSess = Get-Content -Raw $sessionPath | ConvertFrom-Json
    if (@($engSess.tabs).Count -ne 2 -or !$engSess.tabs[1].dirty -or !$engSess.tabs[1].text) {
        throw 'Clean-profile default engine session check failed.'
    }

    # Reopen the draft with the fallback, then launch with no arguments.
    Run-Extracted -ArgList @('--richedit') -BackendEnv blood -ExpectedControl 'RICHEDIT50W' -Commands @(77)
    $richSess = Get-Content -Raw $sessionPath | ConvertFrom-Json
    if (@($richSess.tabs).Count -ne 2 -or !$richSess.tabs[1].dirty -or
        $richSess.tabs[1].text.Length -le $engSess.tabs[1].text.Length -or
        !$richSess.tabs[1].text.Contains($engSess.tabs[1].text)) {
        throw 'RichEdit did not preserve and edit the Blood draft.'
    }
    Run-Extracted -ArgList @() -Commands @()
    $roundTripSess = Get-Content -Raw $sessionPath | ConvertFrom-Json
    if (@($roundTripSess.tabs).Count -ne 2 -or $roundTripSess.tabs[1].text -cne $richSess.tabs[1].text) {
        throw 'Default Blood engine did not restore the RichEdit draft.'
    }
    Run-Extracted -ArgList @() -BackendEnv richedit -ExpectedControl 'RICHEDIT50W' -Commands @()
    Run-Extracted -ArgList @('--engine') -BackendEnv richedit -Commands @()

    Write-Host ("Verified portable ZIP ({0:N0} B, EXE {1:N2} KiB, v{2}, GUI, 0 DLLs), Blood by default, backend overrides and shared draft recovery." -f (Get-Item $zip).Length, ($exeSize / 1024.0), $actualVer)
} finally {
    Remove-Item -Recurse -Force -ErrorAction SilentlyContinue $work
}
