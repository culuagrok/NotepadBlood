#requires -Version 7.0
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    $work = New-Item -ItemType Directory -Path "build/update-test-$([guid]::NewGuid().ToString('N'))"
    $old = Join-Path $work.FullName 'update-test.exe'
    $new = Join-Path $work.FullName 'NotepadBlood.exe'
    $pub = Join-Path $work.FullName 'test.pub'
    Write-Host "Disposable test folder $work"
    $compiler = if (Test-Path .tools/llvm/bin/clang.exe) { '.tools/llvm/bin/clang.exe' } else { 'clang' }
    & $compiler native/tests/updates.c -o $old -fuse-ld=lld -luser32 -lcomdlg32 -ladvapi32
    if ($LASTEXITCODE) { throw 'Failed to compile update test.' }
    Copy-Item -LiteralPath $old -Destination $new
    & "$PSScriptRoot/icon.ps1" $old
    & "$PSScriptRoot/icon.ps1" $new
    $oldHash = (Get-FileHash -LiteralPath $old).Hash
    $newHash = (Get-FileHash -LiteralPath $new).Hash
    if ($newHash -eq $oldHash) { throw 'Expected different build stamps.' }
    $key = [Security.Cryptography.RSA]::Create(3072)
    try {
        & "$PSScriptRoot/update.ps1" -Executable $new -SigningKey $key -PublicKeyPath $pub
    } finally {
        $key.Dispose()
    }
    Push-Location $work.FullName
    try {
        & $old --disposable-update-test
        if ($LASTEXITCODE) { throw 'Update tests failed.' }
        if ((Get-FileHash -LiteralPath $old).Hash -ne $newHash) { throw 'Installed bytes differ from signed bytes.' }
        $backup = Get-ChildItem -Filter 'update-test.exe.previous-*' -File
        if ($backup.Count -ne 1 -or (Get-FileHash -LiteralPath $backup.FullName).Hash -ne $oldHash) {
            throw 'Previous executable was not preserved.'
        }
        Write-Host 'Installed and backup hashes verified.'
    } finally { Pop-Location }
} finally { Pop-Location }
