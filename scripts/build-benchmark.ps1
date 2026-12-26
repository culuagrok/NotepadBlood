#requires -Version 7.4
param([string]$GoSource = "$PSScriptRoot\..\..\mygo-notepad")
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$GoSource = (Resolve-Path $GoSource).Path
$copy = Join-Path $root "build\benchmark\source-$([guid]::NewGuid().ToString('N'))"
New-Item -ItemType Directory -Path $copy | Out-Null
foreach ($name in 'main.go','go.mod','go.sum','mygo.json','internal','assets','resources') {
    Copy-Item -LiteralPath (Join-Path $GoSource $name) -Destination $copy -Recurse
}
Push-Location $copy
try {
    go tool mygo build -skip-installer
    if ($LASTEXITCODE) { throw "MyGo build failed ($LASTEXITCODE)." }
    Copy-Item -LiteralPath build\windows-amd64\NotepadGo.exe -Destination ..\NotepadGo.exe
} finally {
    Pop-Location
}
& "$PSScriptRoot\build.ps1"
