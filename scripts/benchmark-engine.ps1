#requires -Version 7.4
param(
    [ValidateRange(1, 50)][int]$Rounds = 8,
    [ValidateRange(0, 20)][int]$ProbeRounds = 0,
    [switch]$Stress,
    [switch]$EditProbe,
    [switch]$CodeProbe,
    [string]$Tag = ''
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (Get-Process NotepadBlood -ErrorAction SilentlyContinue) {
    throw 'Close NotepadBlood before running. The benchmark never closes existing instances.'
}
if (!('EngineBenchmarkWindow' -as [type])) { Add-Type -Path "$PSScriptRoot\EngineBenchmarkWindow.cs" }

$exe = Join-Path $root 'build\NotepadBlood.exe'
if (!(Test-Path $exe)) { throw 'Build build/NotepadBlood.exe first with .\scripts\build.ps1' }

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$suffix = if ($Tag) { "-$Tag" } else { '' }
$base = Join-Path $root "build\benchmark\engine-$stamp$suffix"
$log = Join-Path $root "logs\benchmark-engine-$stamp$suffix"
New-Item -ItemType Directory -Path $base -Force | Out-Null
New-Item -ItemType Directory -Path (Join-Path $root 'logs') -Force | Out-Null

$info = [ordered]@{
    date = (Get-Date -Format o)
    rounds = $Rounds
    os = [Environment]::OSVersion.VersionString
    cpu = (Get-ItemProperty 'HKLM:\HARDWARE\DESCRIPTION\System\CentralProcessor\0' -Name ProcessorNameString).ProcessorNameString.Trim()
    logical_cpus = [Environment]::ProcessorCount
    exe = @{ size = (Get-Item $exe).Length; sha256 = (Get-FileHash $exe).Hash }
    files = @{}
}

$cases = [ordered]@{ blank = ''; '64KiB' = 'small.txt'; '1MiB' = 'one.txt' }
if ($Stress) {
    $cases = [ordered]@{ '10MiB' = 'ten.txt'; '50MiB' = 'fifty.txt'; '100MiB' = 'hundred.txt' }
    $info.rounds = 0
    $info.probe = $true
} elseif ($EditProbe) {
    $cases = [ordered]@{ '1MiB' = 'sample.ts' }
    $info.rounds = $ProbeRounds
    $info.probe = $true
} elseif ($CodeProbe) {
    $cases = [ordered]@{ '1MiB-TS' = 'code.ts' }
    $info.rounds = $ProbeRounds
    $info.probe = $true
}

$fileCases = @($cases.Keys | Where-Object { $_ -ne 'blank' })
foreach ($case in $fileCases) {
    $path = Join-Path $base $cases[$case]
    $size = @{ '64KiB'=64KB; '1MiB'=1MB; '1MiB-TS'=1MB; '10MiB'=10MB; '50MiB'=50MB; '100MiB'=100MB }[$case]
    $writer = [IO.StreamWriter]::new($path, $false, [Text.UTF8Encoding]::new($false))
    try {
        $writer.NewLine = [Environment]::NewLine
        if ($case -eq '1MiB-TS') {
            $body = 'export function computeItem(x: number): string { return "val_" + x; } // ok '
            $pad = ' ' * (128 - 8 - 2 - [Text.Encoding]::UTF8.GetByteCount($body))
            for ($i = 0; $i -lt $size / 128; $i++) { $writer.WriteLine($body + $i.ToString('D8') + $pad) }
        } else {
            $text = 'Hội An 📝 | The quick brown fox jumps over the lazy dog. | 0123456789 '
            $line = $text + ('.' * (128 - 8 - 2 - [Text.Encoding]::UTF8.GetByteCount($text)))
            for ($i = 0; $i -lt $size / 128; $i++) { $writer.WriteLine($i.ToString('D8') + $line) }
        }
    } finally { $writer.Dispose() }
    if ((Get-Item $path).Length -ne $size) { throw 'Invalid fixture size' }
    $info.files[$case] = @{ size = $size; sha256 = (Get-FileHash $path).Hash }
}
$info | ConvertTo-Json -Depth 5 | Set-Content "$log.json"
Write-Host "Engine Benchmark $stamp$suffix"

for ($round = 0; $round -le $info.rounds; $round++) {
    $order = if ($round % 2) { 'Engine', 'RichEdit' } else { 'RichEdit', 'Engine' }
    foreach ($case in $cases.Keys) {
        $file = $cases[$case]
        $title = if ($file) { $file } else { 'Untitled' }
        $arg = if ($file) { Join-Path $base $file } else { '' }
        foreach ($backend in $order) {
            $useEngine = ($backend -eq 'Engine')
            $dir = Join-Path $base "$round-$case-$backend"
            New-Item -ItemType Directory $dir | Out-Null
            try {
                $s = [EngineBenchmarkWindow]::Measure($exe, $dir, $arg, $title, $useEngine, ([bool]$EditProbe -or [bool]$CodeProbe))
            } catch {
                "$backend $case round $round failed - $($_.Exception.Message)" | Set-Content "$log.error.txt"
                throw
            }
            $sessionRel = if ($useEngine) { 'NotepadBlood-Engine\session.json' } else { 'NotepadBlood\session.json' }
            $data = Get-Content -Raw -LiteralPath (Join-Path $dir $sessionRel) | ConvertFrom-Json
            $tabs = @($data.tabs)
            if ($tabs.Count -ne 1 -or [string]$tabs[0].path -ne $arg) {
                throw "Unexpected $backend session for $case"
            }
            $row = [pscustomobject]@{
                round = $round; scenario = $case; app = $backend
                ready_ms = $s.ready_ms; first_paint_ms = $s.first_paint_ms
                window_ms = $s.window_ms; gfx_ms = $s.gfx_ms; first_paint_draw_ms = $s.first_paint_draw_ms
                cpu_ms = $s.cpu_ms; working_mib = $s.working_mib
                private_mib = $s.private_mib; peak_working_mib = $s.peak_working_mib
                close_ms = $s.close_ms
            }
            if ($EditProbe -or $CodeProbe) {
                $expected = ('x' * 160) + [IO.File]::ReadAllText($arg).Replace("`r`n", "`n")
                if (!$tabs[0].dirty -or $tabs[0].text -cne $expected) {
                    throw "Edited text did not survive exit for $backend (got len $($tabs[0].text.Length) vs $($expected.Length))."
                }
                foreach ($metric in 'idle_cpu_ms','first_edit_ms','key_median_ms','key_p95_ms','key_max_ms','paint_median_ms','paint_p95_ms','paint_max_ms','recovery_pause_ms','scroll_fps') {
                    $row | Add-Member -NotePropertyName $metric -NotePropertyValue $s.$metric
                }
            }
            $row | Export-Csv -NoTypeInformation -Append "$log.csv"
            if ($EditProbe -or $CodeProbe) {
                Write-Host ("{0} {1,-6} {2,-8} ready={3,6:N1}ms paint={4,6:N1}ms key_p95={5,5:N2}ms paint_p95={6,5:N2}ms rec_pause={7,5:N1}ms scroll={8,5:N0}fps ws={9,5:N1}MiB" -f `
                    $round, $case, $backend, $s.ready_ms, $s.first_paint_ms, $s.key_p95_ms, $s.paint_p95_ms, $s.recovery_pause_ms, $s.scroll_fps, $s.working_mib)
            } else {
                Write-Host ("{0} {1,-6} {2,-8} ready={3,7:N1} ms  paint={4,7:N1} ms  ws={5,6:N1} MiB  peak={6,6:N1} MiB" -f `
                    $round, $case, $backend, $s.ready_ms, $s.first_paint_ms, $s.working_mib, $s.peak_working_mib)
            }
        }
    }
}
foreach ($case in $fileCases) {
    if ((Get-FileHash (Join-Path $base $cases[$case])).Hash -ne $info.files[$case].sha256) { throw 'Fixture changed' }
}
Write-Host "Complete: $log.csv"
