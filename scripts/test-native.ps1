#requires -Version 7.4
# Run the editor control tests without using a live profile or consuming a real update.
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    $dir = New-Item -ItemType Directory -Path "build/native-$([guid]::NewGuid().ToString('N'))"
    $compiler = if (Test-Path .tools/llvm/bin/clang.exe) { '.tools/llvm/bin/clang.exe' } else { 'clang' }
    foreach ($test in 'search','syntax','trackers','background','commands','web') {
        $exe = Join-Path $dir "$test.exe"
        $sources = @("native/tests/$test.c")
        if ($test -eq 'commands') { $sources += 'native/web.c' }
        & $compiler @sources -o $exe -fuse-ld=lld -luser32 -lgdi32 -lcomdlg32 -lcomctl32 -lshell32 -lole32 -luuid -lwindowscodecs -ladvapi32
        if ($LASTEXITCODE) { throw "$test compiler error" }
        if ($test -eq 'web') {
            Copy-Item native/vendor/WebView2Loader.dll $dir
            & "$PSScriptRoot/icon.ps1" $exe
        }
        $proc = Start-Process $exe -WindowStyle Hidden -PassThru -WorkingDirectory $PWD -Environment @{LOCALAPPDATA=$dir.FullName} -RedirectStandardOutput "$dir/$test.out" -RedirectStandardError "$dir/$test.err"
        try {
            if (!$proc.WaitForExit(25000)) { $proc.Kill(); throw "$test timed out" }
            $proc.WaitForExit()
            Get-Content "$dir/$test.out","$dir/$test.err"
            if ($proc.ExitCode) { throw "$test failed with $($proc.ExitCode)" }
        } finally { $proc.Dispose() }
    }
    & "$PSScriptRoot/test-updates.ps1"
} finally { Pop-Location }
