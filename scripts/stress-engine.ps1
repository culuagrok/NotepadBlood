#requires -Version 7.4
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (Get-Process NotepadBlood -ErrorAction SilentlyContinue) {
    throw 'Close NotepadBlood before running.'
}
if (!('EngineBenchmarkWindow' -as [type])) { Add-Type -Path "$PSScriptRoot\EngineBenchmarkWindow.cs" }

$exe = Join-Path $root 'build\NotepadBlood.exe'
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$base = Join-Path $root "build\benchmark\stress-$stamp"
$log = Join-Path $root "logs\stress-engine-$stamp.csv"
New-Item -ItemType Directory -Path $base -Force | Out-Null
New-Item -ItemType Directory -Path (Join-Path $root 'logs') -Force | Out-Null

$rows = @()

# 1. 500 MiB file (generated outside Blood source discovery, exact 128 B/line, no NUL bytes)
$p500 = Join-Path $base 'fivehundred.txt'
Write-Host "Generating 500 MiB fixture..."
$text500 = 'Hội An 📝 | The quick brown fox jumps over the lazy dog. | 0123456789 '
$chunkLine = '00000000' + $text500 + ('.' * (128 - 8 - 2 - [Text.Encoding]::UTF8.GetByteCount($text500))) + "`r`n"
$chunkBytes = [Text.Encoding]::UTF8.GetBytes($chunkLine)
if ($chunkBytes.Length -ne 128) { throw "Expected 128-byte line, got $($chunkBytes.Length)" }
$block = New-Object byte[] (1024 * 1024)
for ($off = 0; $off -lt $block.Length; $off += 128) {
    [Buffer]::BlockCopy($chunkBytes, 0, $block, $off, 128)
}
$fs = [IO.File]::Create($p500)
try {
    for ($m = 0; $m -lt 500; $m++) { $fs.Write($block, 0, $block.Length) }
} finally { $fs.Dispose() }

$dir500 = Join-Path $base 'run-500mib'
New-Item -ItemType Directory $dir500 | Out-Null
$s500 = [EngineBenchmarkWindow]::Measure($exe, $dir500, $p500, 'fivehundred.txt', $true, $false)
$rows += [pscustomobject]@{
    workload = '500MiB'; ready_ms = [math]::Round($s500.ready_ms, 1); first_paint_ms = [math]::Round($s500.first_paint_ms, 1)
    working_mib = [math]::Round($s500.working_mib, 1); peak_working_mib = [math]::Round($s500.peak_working_mib, 1)
    close_ms = [math]::Round($s500.close_ms, 1); key_p95_ms = 0; scroll_fps = 0
}
Write-Host ("500MiB          ready={0,7:N1} ms  paint={1,7:N1} ms  ws={2,6:N1} MiB  peak={3,6:N1} MiB" -f $s500.ready_ms, $s500.first_paint_ms, $s500.working_mib, $s500.peak_working_mib)
Remove-Item -Force $p500

# 2. 10 MiB minified single-line TypeScript file (with typing probe)
$pMin = Join-Path $base 'minified.ts'
$unit = 'export const a=1,b="hello",c=true;function f(x:number){return x+42;}'
$sw = [IO.StreamWriter]::new($pMin, $false, [Text.UTF8Encoding]::new($false))
try {
    $reps = [int](10MB / $unit.Length)
    for ($i = 0; $i -lt $reps; $i++) { $sw.Write($unit) }
} finally { $sw.Dispose() }
$dirMin = Join-Path $base 'run-minified'
New-Item -ItemType Directory $dirMin | Out-Null
$sMin = [EngineBenchmarkWindow]::Measure($exe, $dirMin, $pMin, 'minified.ts', $true, $true)
$rows += [pscustomobject]@{
    workload = '10MiB-minified-1line'; ready_ms = [math]::Round($sMin.ready_ms, 1); first_paint_ms = [math]::Round($sMin.first_paint_ms, 1)
    working_mib = [math]::Round($sMin.working_mib, 1); peak_working_mib = [math]::Round($sMin.peak_working_mib, 1)
    close_ms = [math]::Round($sMin.close_ms, 1); key_p95_ms = [math]::Round($sMin.key_p95_ms, 2); scroll_fps = [math]::Round($sMin.scroll_fps, 0)
}
Write-Host ("10MiB-minified  ready={0,7:N1} ms  paint={1,7:N1} ms  key_p95={2,5:N2} ms  ws={3,5:N1} MiB  peak={4,5:N1} MiB" -f $sMin.ready_ms, $sMin.first_paint_ms, $sMin.key_p95_ms, $sMin.working_mib, $sMin.peak_working_mib)

# 3. 20 simultaneous tabs with mixed scripts (Latin, Vietnamese, CJK, Korean, Arabic, Emoji)
$tabPaths = @()
$mixed = "Hội An 📝 | 中文测试 | 안녕하세요 | مرحبا بالعالم | export const x = 42; // comment`r`n"
for ($t = 1; $t -le 20; $t++) {
    $tp = Join-Path $base ("tab-{0:D2}.ts" -f $t)
    $sw = [IO.StreamWriter]::new($tp, $false, [Text.UTF8Encoding]::new($false))
    try {
        for ($l = 0; $l -lt 400; $l++) { $sw.Write($mixed) }
    } finally { $sw.Dispose() }
    $tabPaths += $tp
}
$dirTabs = Join-Path $base 'run-20tabs'
New-Item -ItemType Directory $dirTabs | Out-Null
$psi = [Diagnostics.ProcessStartInfo]::new($exe)
$psi.UseShellExecute = $false
$psi.WorkingDirectory = $dirTabs
$psi.Environment['APPDATA'] = $dirTabs
$psi.Environment['LOCALAPPDATA'] = $dirTabs
$psi.Environment['NOTEPAD_BLOOD_ENGINE'] = 'blood'
$psi.Environment['NOTEPAD_BLOOD_PROFILE'] = (Join-Path $dirTabs 'NotepadBlood-Engine')
$psi.ArgumentList.Add('--engine')
foreach ($tp in $tabPaths) { $psi.ArgumentList.Add($tp) }
$clock = [Diagnostics.Stopwatch]::StartNew()
$proc = [Diagnostics.Process]::Start($psi)
try {
    while ($proc.MainWindowHandle -eq 0 -or $proc.MainWindowTitle -notlike '*tab-20.ts*') {
        if ($proc.HasExited) { throw "20-tab launch exited early: $($proc.ExitCode)" }
        if ($clock.ElapsedMilliseconds -gt 30000) { throw "20-tab launch timed out" }
        Start-Sleep -Milliseconds 5
        $proc.Refresh()
    }
    $ready20 = $clock.Elapsed.TotalMilliseconds
    Start-Sleep -Milliseconds 1000
    $proc.Refresh()
    $ws20 = $proc.WorkingSet64 / 1MB
    $peak20 = $proc.PeakWorkingSet64 / 1MB
    $closeClock = [Diagnostics.Stopwatch]::StartNew()
    $proc.CloseMainWindow() | Out-Null
    if (!$proc.WaitForExit(15000)) { throw "20-tab close timed out" }
    $close20 = $closeClock.Elapsed.TotalMilliseconds
    $sess = Get-Content -Raw (Join-Path $dirTabs 'NotepadBlood-Engine\session.json') | ConvertFrom-Json
    if (@($sess.tabs).Count -ne 20) { throw "Expected 20 tabs in session, got $(@($sess.tabs).Count)" }
    $rows += [pscustomobject]@{
        workload = '20-tabs-mixed-script'; ready_ms = [math]::Round($ready20, 1); first_paint_ms = [math]::Round($ready20, 1)
        working_mib = [math]::Round($ws20, 1); peak_working_mib = [math]::Round($peak20, 1)
        close_ms = [math]::Round($close20, 1); key_p95_ms = 0; scroll_fps = 0
    }
    Write-Host ("20-tabs-mixed   ready={0,7:N1} ms  ws={1,6:N1} MiB  peak={2,6:N1} MiB  close={3,5:N1} ms" -f $ready20, $ws20, $peak20, $close20)
} finally {
    if (!$proc.HasExited) { $proc.Kill() }
}

$rows | Export-Csv -NoTypeInformation $log
Remove-Item -Recurse -Force $base
Write-Host "Stress complete: $log"
