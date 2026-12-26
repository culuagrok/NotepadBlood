#requires -Version 7.0
param([switch]$Test, [switch]$Dev)
$ErrorActionPreference = 'Stop'
$oldPath = $env:Path
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    $env:Path = "$PWD\.tools\bin;$PWD\.tools\llvm\bin;$oldPath"
    New-Item -ItemType Directory -Force build,logs | Out-Null
    $log = "logs/build-$(Get-Date -Format 'yyyyMMdd-HHmmss').log"
    function Invoke-BloodStep([string[]]$Arguments) {
        "[$(Get-Date -Format o)] blood $Arguments" | Tee-Object -Append $log
        & blood @Arguments 2>&1 | Tee-Object -Append $log
        if ($LASTEXITCODE -ne 0) { throw "blood $Arguments failed. See $log" }
    }
    Invoke-BloodStep @('check')
    if ($Test) { Invoke-BloodStep @('test') }
    $mode = if ($Dev) { '--dev' } else { '--release' }
    Invoke-BloodStep @('build', 'notepad.main', $mode, '-o', 'build/NotepadBlood.exe')
    & "$PSScriptRoot/icon.ps1" (Resolve-Path build/NotepadBlood.exe).Path
    if (!$Dev) {
        $archive = 'NotepadBlood-win-x64.zip'
        Compress-Archive -Path build/NotepadBlood.exe,LICENSE -DestinationPath "build/$archive" -Force
        $hash = (Get-FileHash -Algorithm SHA256 -LiteralPath "build/$archive").Hash.ToLowerInvariant()
        "$hash  $archive" | Set-Content -LiteralPath build/SHA256SUMS -Encoding ascii
    }
    "[$(Get-Date -Format o)] Ready: build/NotepadBlood.exe" | Tee-Object -Append $log
} finally {
    $env:Path = $oldPath
    Pop-Location
}
