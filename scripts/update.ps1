#requires -Version 7.0
# Sign only the final packaged executable. The caller owns the private key.
param(
    [Parameter(Mandatory)][string]$Executable,
    [Parameter(Mandatory)][Security.Cryptography.RSA]$SigningKey,
    [Parameter(Mandatory)][string]$PublicKeyPath
)
$ErrorActionPreference = 'Stop'
if ($SigningKey.KeySize -ne 3072) { throw 'Use a dedicated RSA-3072 release signing key.' }
$exe = (Resolve-Path -LiteralPath $Executable).ProviderPath
if ([IO.Path]::GetFileName($exe) -ne 'NotepadBlood.exe') { throw 'Expected NotepadBlood.exe.' }
$data = [IO.File]::ReadAllBytes($exe)
$signature = $SigningKey.SignData($data, [Security.Cryptography.HashAlgorithmName]::SHA256,
    [Security.Cryptography.RSASignaturePadding]::Pkcs1)
# CryptoAPI uses little-endian public moduli and signatures.
[Array]::Reverse($signature)
$public = [Security.Cryptography.RSACryptoServiceProvider]::new()
try {
    $public.PersistKeyInCsp = $false
    $public.ImportParameters($SigningKey.ExportParameters($false))
    $blob = $public.ExportCspBlob($false)
} finally { $public.Dispose() }
$dest = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($PublicKeyPath)
if ([IO.File]::Exists($dest)) {
    if ([Convert]::ToBase64String([IO.File]::ReadAllBytes($dest)) -cne [Convert]::ToBase64String($blob)) {
        throw 'Public key already exists and differs from this signer.'
    }
} else {
    $stream = [IO.File]::Open($dest,[IO.FileMode]::CreateNew)
    try { $stream.Write($blob) } finally { $stream.Dispose() }
}
[IO.File]::WriteAllBytes("$exe.sig", $signature)
