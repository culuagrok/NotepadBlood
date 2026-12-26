#requires -Version 7.4
param([ValidateRange(1,50)][int]$Rounds = 8, [switch]$LargeProbe,
    [string]$Baseline, [switch]$Stress, [switch]$EditProbe)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if ($EditProbe -and (!$Baseline -or $Stress -or $LargeProbe)) { throw 'EditProbe requires only the previous Blood build via -Baseline.' }
if (Get-Process NotepadGo,NotepadBlood,Baseline -ErrorAction SilentlyContinue) {
    throw 'Close both editors before running. The benchmark never closes existing instances.'
}
if (!('BenchmarkWindow' -as [type])) { Add-Type -Path "$PSScriptRoot\BenchmarkWindow.cs" }
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$base = Join-Path $root "build\benchmark\$stamp"
$log = Join-Path $root "logs\benchmark-$stamp"
New-Item -ItemType Directory -Path $base | Out-Null
$apps = @{
    Blood = "$root\build\NotepadBlood.exe"
    Go = "$root\build\benchmark\NotepadGo.exe"
}
$other = 'Go'
if ($Baseline) {
    $apps.Remove('Go')
    $other = 'Baseline'
    $apps.Baseline = (Resolve-Path -LiteralPath $Baseline).Path
}
$info = [ordered]@{
    date = (Get-Date -Format o)
    rounds = $Rounds
    os = [Environment]::OSVersion.VersionString
    cpu = (Get-ItemProperty 'HKLM:\HARDWARE\DESCRIPTION\System\CentralProcessor\0' -Name ProcessorNameString).ProcessorNameString.Trim()
    logical_cpus = [Environment]::ProcessorCount
    go = if (!$Baseline) { go version }
    files = @{}
}
foreach ($app in $apps.Keys) {
    $info.files[$app] = @{ size = (Get-Item $apps[$app]).Length; sha256 = (Get-FileHash $apps[$app]).Hash }
}
# 128 bytes per line including CRLF, no BOM. Use a non-ASCII line with a varying number.
$cases = [ordered]@{ blank = ''; '64KiB' = 'small.txt'; '1MiB' = 'one.txt' }
if ($LargeProbe -or $Stress -or $EditProbe) {
    $cases = [ordered]@{ '10MiB' = 'ten.txt' }
    if ($Stress) { $cases['50MiB']='fifty.txt'; $cases['100MiB']='hundred.txt' }
    if ($EditProbe) { $cases = [ordered]@{ '1MiB'='sample.ts' } }
    # One diagnostic launch per app, without a warm-up.
    $info.rounds = 0
    $info.probe = $true
}
$fileCases = @($cases.Keys | Where-Object { $_ -ne 'blank' })
foreach ($case in $fileCases) {
    $path = Join-Path $base $cases[$case]
    $size = @{ '64KiB'=64KB; '1MiB'=1MB; '10MiB'=10MB; '50MiB'=50MB; '100MiB'=100MB }[$case]
    $text = 'Hội An 📝 | The quick brown fox jumps over the lazy dog. | 0123456789 '
    $line = $text + ('.' * (128 - 8 - 2 - [Text.Encoding]::UTF8.GetByteCount($text)))
    $writer = [IO.StreamWriter]::new($path,$false,[Text.UTF8Encoding]::new($false))
    try {
        $writer.NewLine = [Environment]::NewLine
        for ($i=0; $i -lt $size/128; $i++) { $writer.WriteLine($i.ToString('D8') + $line) }
    } finally { $writer.Dispose() }
    if ((Get-Item $path).Length -ne $size) { throw 'Invalid fixture size' }
    $info.files[$case] = @{ size = $size; sha256 = (Get-FileHash $path).Hash }
}
$info | ConvertTo-Json -Depth 5 | Set-Content "$log.json"
Write-Host "Benchmark $stamp"
for ($round = 0; $round -le $info.rounds; $round++) {
    $order = if ($round % 2) { 'Blood',$other } else { $other,'Blood' }
    foreach ($case in $cases.Keys) {
        $file = $cases[$case]
        $title = if ($file) { $file } else { 'Untitled' }
        $arg = if ($file) { Join-Path $base $file } else { '' }
        foreach ($app in $order) {
            $dir = Join-Path $base "$round-$case-$app"
            New-Item -ItemType Directory $dir | Out-Null
            try { $s = [BenchmarkWindow]::Measure($apps[$app],$dir,$arg,$title,[bool]$EditProbe) }
            catch {
                "$app $case round $round failed - $($_.Exception.Message)" | Set-Content "$log.error.txt"
                throw
            }
            $session = if ($app -ne 'Go') { 'NotepadBlood\session.json' } else { 'NotepadGo\Session\session.json' }
            $data = Get-Content -Raw -LiteralPath (Join-Path $dir $session) | ConvertFrom-Json
            if ($app -eq 'Go' -and !$file -and !$data.windows) {
                # NotepadGo omits empty, unedited tabs from the session.
                if ($data.version -ne 2) { throw "Unexpected empty Go session" }
                $tabs = [pscustomobject]@{path=''}
            } elseif ($app -ne 'Go') { $tabs = $data.tabs } else { $tabs = $data.windows[0].tabs }
            if (@($tabs).Count -ne 1 -or [string]$tabs.path -ne $arg) { throw "Unexpected $app session for $case" }
            $row = [pscustomobject]@{
                round=$round; scenario=$case; app=$app
                ready_ms=$s.ready_ms; cpu_ms=$s.cpu_ms; working_mib=$s.working_mib
                private_mib=$s.private_mib; peak_working_mib=$s.peak_working_mib; close_ms=$s.close_ms
            }
            if ($EditProbe) {
                $expected = ('x' * 160) + [IO.File]::ReadAllText($arg).Replace("`r`n","`n")
                if (!$tabs[0].dirty -or $tabs[0].text -cne $expected) { throw 'Edited text did not survive exit.' }
                foreach ($metric in 'idle_cpu_ms','key_median_ms','key_p95_ms','key_max_ms') {
                    $row | Add-Member -NotePropertyName $metric -NotePropertyValue $s.$metric
                }
            }
            $row | Export-Csv -NoTypeInformation -Append "$log.csv"
            Write-Host ("{0} {1,-5} {2,-5} {3,7:N1} ms  {4,7:N1} MiB" -f $round,$case,$app,$s.ready_ms,$s.working_mib)
        }
    }
}
foreach ($case in $fileCases) {
    if ((Get-FileHash (Join-Path $base $cases[$case])).Hash -ne $info.files[$case].sha256) { throw 'Fixture changed' }
}
Write-Host "Complete: $log.csv"
