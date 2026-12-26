#requires -Version 7.4
param([Parameter(Mandatory)][string]$Csv)
$ErrorActionPreference = 'Stop'
$info = Get-Content -Raw ([IO.Path]::ChangeExtension($Csv,'json')) | ConvertFrom-Json
$rows = Import-Csv -LiteralPath $Csv
$other = if ($info.files.Baseline) { 'Baseline' } else { 'Go' }
$ci = [Globalization.CultureInfo]::InvariantCulture
if ($rows.Count -ne 6 * ($info.rounds + 1)) { throw "Incomplete benchmark" }
function Get-Median([double[]]$Values) {
    $ordered = $Values | Sort-Object
    $middle = [int][math]::Floor($Values.Length / 2)
    if ($Values.Length % 2) { return $ordered[$middle] }
    return ($ordered[$middle-1] + $ordered[$middle]) / 2
}

foreach ($case in 'blank','64KiB','1MiB') {
    $runs = @{}
    foreach ($app in 'Blood',$other) {
        $runs[$app] = @($rows | Where-Object {
            $_.scenario -eq $case -and $_.app -eq $app -and [int]$_.round -gt 0
        } | Sort-Object { [int]$_.round })
        for ($i=0; $i -lt $info.rounds; $i++) {
            if ([int]$runs[$app][$i].round -ne $i+1) { throw 'Missing or repeated sample.' }
        }
    }
    foreach ($metric in 'ready_ms','working_mib','private_mib','peak_working_mib','cpu_ms','close_ms') {
        $values = @{}
        foreach ($app in 'Blood',$other) {
            $values[$app] = @($runs[$app] | ForEach-Object { [double]::Parse($_.$metric, $ci) })
        }
        $b = Get-Median $values.Blood
        $g = Get-Median $values[$other]
        $wins = 0
        for ($i=0; $i -lt $info.rounds; $i++) {
            if ($values.Blood[$i] -lt $values[$other][$i]) { $wins++ }
        }
        [pscustomobject]@{
            scenario = $case
            metric = $metric
            Blood = [math]::Round($b,2)
            $other = [math]::Round($g,2)
            BloodChangePct = if ($g) { [math]::Round(100*($b/$g-1),1) }
            BloodLowerPairs = $wins
            BloodMin = [math]::Round(($values.Blood | Measure-Object -Minimum).Minimum,2)
            BloodMax = [math]::Round(($values.Blood | Measure-Object -Maximum).Maximum,2)
            "${other}Min" = [math]::Round(($values[$other] | Measure-Object -Minimum).Minimum,2)
            "${other}Max" = [math]::Round(($values[$other] | Measure-Object -Maximum).Maximum,2)
        }
    }
}
