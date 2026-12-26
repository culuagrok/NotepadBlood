#requires -Version 7.4
# Run the editor control tests without using a live profile.
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    $dir = New-Item -ItemType Directory -Path "build/native-$([guid]::NewGuid().ToString('N'))"
    $compiler = if (Test-Path .tools/llvm/bin/clang.exe) { '.tools/llvm/bin/clang.exe' } else { 'clang' }
    foreach ($test in 'search','syntax','commands','viewport','input','clipboard') {
        $exe = Join-Path $dir "$test.exe"
        $sources = @("native/tests/$test.c")
        $extra = @()
        if ($test -in 'commands','viewport','input','clipboard') {
            if ($test -eq 'clipboard') { $sources = @('native/tests/clipboard.cpp') }
            else { $sources += 'native/viewport.cpp' }
            $extra = @('-fno-exceptions', '-fno-rtti', '-lole32', '-loleaut32', '-ld2d1', '-ldwrite', '-limm32', '-luiautomationcore')
        }
        & $compiler @sources @extra -o $exe -fuse-ld=lld -luser32 -lgdi32 -lcomdlg32 -lcomctl32 -lshell32 -ladvapi32
        if ($LASTEXITCODE) { throw "$test compiler error" }
        $proc = Start-Process $exe -WindowStyle Hidden -PassThru -WorkingDirectory $PWD -Environment @{LOCALAPPDATA=$dir.FullName} -RedirectStandardOutput "$dir/$test.out" -RedirectStandardError "$dir/$test.err"
        try {
            if (!$proc.WaitForExit(25000)) { $proc.Kill(); throw "$test timed out" }
            $proc.WaitForExit()
            Get-Content "$dir/$test.out","$dir/$test.err"
            if ($proc.ExitCode) { throw "$test failed with $($proc.ExitCode)" }
        } finally { $proc.Dispose() }
    }
} finally { Pop-Location }
