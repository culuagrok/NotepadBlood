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
    Invoke-BloodStep @('build', $mode, '-o', 'build/NotepadBlood.exe')
    & "$PSScriptRoot/icon.ps1" (Resolve-Path build/NotepadBlood.exe).Path
    Copy-Item native/vendor/WebView2Loader.dll build/
    New-Item -ItemType Directory -Force build/licenses | Out-Null
    Copy-Item native/vendor/WebView2-LICENSE.txt build/licenses/
    Copy-Item LICENSE build/licenses/NotepadBlood-LICENSE.txt
    foreach ($lib in 'mathjax','pele') {
        Copy-Item "assets/render/$lib/LICENSE" "build/licenses/$lib-LICENSE.txt"
    }
    if (!$Dev) {
        Compress-Archive -Path build/NotepadBlood.exe,build/WebView2Loader.dll,build/licenses -DestinationPath build/NotepadBlood-win-x64.zip -Force
    }
    "[$(Get-Date -Format o)] Ready: build/NotepadBlood.exe" | Tee-Object -Append $log
} finally {
    $env:Path = $oldPath
    Pop-Location
}
