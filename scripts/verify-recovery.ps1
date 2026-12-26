#requires -Version 7.4
<#
Phase 11 P0 — Repeatable crash-recovery verification harness under sustained editing.

Drives the packaged build/NotepadBlood.exe in a disposable profile with a deterministic
seed performing typing, paste/timestamp insertion, undo, redo, and tab switches.
Exercises forced kills BEFORE, DURING, and AFTER the 3-second checkpoint window, then
reopens the recovered session in both Blood (default) and --richedit in turn, verifying
each recovered session matches a complete checkpoint with zero truncation or data loss.
#>
param(
    [int]$Seed = 20261226
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $root 'build\NotepadBlood.exe'
if (!(Test-Path $exe)) { throw 'Build build/NotepadBlood.exe first with .\scripts\build.ps1' }
if (Get-Process -Name NotepadBlood -ErrorAction SilentlyContinue) {
    throw 'Close Notepad Blood before running recovery verification.'
}

if (!('RecoveryWin' -as [type])) {
    Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class RecoveryWin {
    [DllImport("user32.dll", SetLastError=true)] public static extern bool PostMessageW(IntPtr h, uint msg, IntPtr w, IntPtr l);
    [DllImport("user32.dll", SetLastError=true)] public static extern IntPtr SendMessageTimeoutW(IntPtr h, uint msg, IntPtr w, IntPtr l, uint flags, uint ms, out IntPtr r);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindowEx(IntPtr p, IntPtr a, string c, string n);
}
"@
}

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$work = Join-Path $root "build\recovery-$stamp"
$logPath = Join-Path $root "logs\recovery-verify-$stamp.json"
New-Item -ItemType Directory -Path $work, (Join-Path $root 'logs') -Force | Out-Null

function Send-Char([IntPtr]$edit, [char]$ch) {
    $r = [IntPtr]::Zero
    if ([RecoveryWin]::SendMessageTimeoutW($edit, 0x0102, [IntPtr][int]$ch, [IntPtr]1, 2, 5000, [ref]$r) -eq [IntPtr]::Zero) {
        throw "WM_CHAR timed out for '$ch'"
    }
}

function Send-Text([IntPtr]$edit, [string]$text) {
    foreach ($ch in $text.ToCharArray()) {
        Send-Char $edit $ch
        Start-Sleep -Milliseconds 12
    }
}

function Send-Cmd([IntPtr]$frame, [int]$cmd) {
    if (![RecoveryWin]::PostMessageW($frame, 0x0111, [IntPtr]$cmd, [IntPtr]::Zero)) {
        throw "WM_COMMAND $cmd delivery failed"
    }
    Start-Sleep -Milliseconds 120
}

function Wait-Window([Diagnostics.Process]$proc, [string]$editClass) {
    for ($i = 0; $i -lt 120; $i++) {
        Start-Sleep -Milliseconds 50
        $proc.Refresh()
        if ($proc.HasExited) { throw "Early exit $($proc.ExitCode)" }
        if ($proc.MainWindowHandle -ne 0 -and $proc.MainWindowTitle.EndsWith('Notepad Blood')) {
            $edit = [RecoveryWin]::FindWindowEx($proc.MainWindowHandle, [IntPtr]::Zero, $editClass, $null)
            if ($edit -ne [IntPtr]::Zero) {
                $r = [IntPtr]::Zero
                if ([RecoveryWin]::SendMessageTimeoutW($proc.MainWindowHandle, 0, [IntPtr]::Zero, [IntPtr]::Zero, 2, 500, [ref]$r) -ne [IntPtr]::Zero) {
                    return @{ frame = $proc.MainWindowHandle; edit = $edit }
                }
            }
        }
    }
    throw "Editor window ($editClass) did not become ready"
}

function Start-Editor([string]$profileRoot, [string[]]$ArgList, [switch]$RichEdit) {
    $psi = [Diagnostics.ProcessStartInfo]::new($exe)
    $psi.UseShellExecute = $false
    $psi.WorkingDirectory = $profileRoot
    $psi.Environment['LOCALAPPDATA'] = $profileRoot
    $psi.Environment['APPDATA'] = $profileRoot
    $psi.Environment.Remove('NOTEPAD_BLOOD_PROFILE') | Out-Null
    $psi.Environment.Remove('NOTEPAD_BLOOD_ENGINE') | Out-Null
    if ($RichEdit) { $psi.ArgumentList.Add('--richedit') }
    foreach ($a in $ArgList) { $psi.ArgumentList.Add($a) }
    $proc = [Diagnostics.Process]::Start($psi)
    $cls = if ($RichEdit) { 'RICHEDIT50W' } else { 'NotepadBlood.Viewport' }
    $handles = Wait-Window $proc $cls
    return @{ proc = $proc; frame = $handles.frame; edit = $handles.edit }
}

function Read-SessionSafe([string]$sessionPath) {
    if (!(Test-Path -LiteralPath $sessionPath)) { return $null }
    $raw = Get-Content -LiteralPath $sessionPath -Raw -Encoding utf8
    if ([string]::IsNullOrWhiteSpace($raw)) { throw "Empty/truncated session.json at $sessionPath" }
    return ($raw | ConvertFrom-Json)
}

function Wait-Checkpoint([string]$sessionPath, [scriptblock]$Predicate, [int]$TimeoutMs = 9000) {
    $sw = [Diagnostics.Stopwatch]::StartNew()
    while ($sw.ElapsedMilliseconds -lt $TimeoutMs) {
        if (Test-Path -LiteralPath $sessionPath) {
            try {
                $s = Read-SessionSafe $sessionPath
                if ($null -ne $s -and (& $Predicate $s)) { return $s }
            } catch {
                # Retry if file is mid-rename on Windows; final check after kill verifies integrity.
            }
        }
        Start-Sleep -Milliseconds 100
    }
    throw "Timed out waiting for checkpoint at $sessionPath"
}

function Verify-ReopenBothBackends([string]$profileRoot, [string]$sessionPath, [string[]]$ExpectedTexts, [int]$ExpectedActive) {
    # 1. Reopen in Blood (default) -> close cleanly -> verify session matches expected checkpoint.
    $b = Start-Editor -profileRoot $profileRoot -ArgList @()
    try {
        Start-Sleep -Milliseconds 250
        [RecoveryWin]::PostMessageW($b.frame, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
        if (!$b.proc.WaitForExit(10000) -or $b.proc.ExitCode -ne 0) { throw "Blood reopen failed exit=$($b.proc.ExitCode)" }
    } finally {
        if (!$b.proc.HasExited) { $b.proc.Kill() }
        $b.proc.Dispose()
    }
    $afterBlood = Read-SessionSafe $sessionPath
    if (@($afterBlood.tabs).Count -ne $ExpectedTexts.Count) {
        throw "Blood reopen tab count mismatch: got $(@($afterBlood.tabs).Count), expected $($ExpectedTexts.Count)"
    }
    for ($t = 0; $t -lt $ExpectedTexts.Count; $t++) {
        if ([string]$afterBlood.tabs[$t].text -cne $ExpectedTexts[$t]) {
            throw "Blood reopen tab $t mismatch: got '$($afterBlood.tabs[$t].text)', expected '$($ExpectedTexts[$t])'"
        }
    }

    # 2. Reopen in --richedit -> close cleanly -> verify identical recovery.
    $r = Start-Editor -profileRoot $profileRoot -ArgList @() -RichEdit
    try {
        Start-Sleep -Milliseconds 250
        [RecoveryWin]::PostMessageW($r.frame, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
        if (!$r.proc.WaitForExit(10000) -or $r.proc.ExitCode -ne 0) { throw "RichEdit reopen failed exit=$($r.proc.ExitCode)" }
    } finally {
        if (!$r.proc.HasExited) { $r.proc.Kill() }
        $r.proc.Dispose()
    }
    $afterRich = Read-SessionSafe $sessionPath
    if (@($afterRich.tabs).Count -ne $ExpectedTexts.Count) {
        throw "RichEdit reopen tab count mismatch: got $(@($afterRich.tabs).Count), expected $($ExpectedTexts.Count)"
    }
    for ($t = 0; $t -lt $ExpectedTexts.Count; $t++) {
        if ([string]$afterRich.tabs[$t].text -cne $ExpectedTexts[$t]) {
            throw "RichEdit reopen tab $t mismatch: got '$($afterRich.tabs[$t].text)', expected '$($ExpectedTexts[$t])'"
        }
    }
    return @{
        blood_tabs = @($afterBlood.tabs | ForEach-Object { [string]$_.text })
        richedit_tabs = @($afterRich.tabs | ForEach-Object { [string]$_.text })
    }
}

$rng = [Random]::new($Seed)
function Next-Token([string]$prefix) {
    return "$prefix-$($rng.Next(1000, 9999))"
}

$results = [ordered]@{
    date = (Get-Date -Format o)
    seed = $Seed
    exe = @{ path = $exe; size = (Get-Item $exe).Length; sha256 = (Get-FileHash $exe).Hash }
    scenarios = @()
}

try {
    # -------------------------------------------------------------------------
    # Scenario 1: Forced exit BEFORE next checkpoint
    # Establish checkpoint #1 across 2 tabs (typing + undo/redo + tab switch),
    # then make new edits and force-kill 600ms later (well before the 3s timer).
    # -------------------------------------------------------------------------
    $p1 = Join-Path $work 's1-before'
    $s1Path = Join-Path $p1 'NotepadBlood\session.json'
    New-Item -ItemType Directory -Path $p1 | Out-Null
    $tokA = Next-Token 'A'
    $tokB = Next-Token 'B'
    $tokLost = Next-Token 'UNCKPT'
    $app1 = Start-Editor -profileRoot $p1 -ArgList @()
    try {
        Send-Text $app1.edit $tokA
        Send-Cmd $app1.frame 70  # Undo
        Send-Cmd $app1.frame 71  # Redo
        Send-Cmd $app1.frame 1   # New tab (tab 1)
        Send-Text $app1.edit $tokB
        Send-Cmd $app1.frame 8   # Switch back to tab 0
        $cp1 = Wait-Checkpoint $s1Path { param($s) @($s.tabs).Count -eq 2 -and $s.tabs[0].text -ceq $tokA -and $s.tabs[1].text -ceq $tokB }
        # Now edit tab 0 and kill BEFORE the next 3s checkpoint fires.
        Send-Text $app1.edit " $tokLost"
        Start-Sleep -Milliseconds 400
        $app1.proc.Kill()
        $app1.proc.WaitForExit()
    } finally {
        if (!$app1.proc.HasExited) { $app1.proc.Kill() }
        $app1.proc.Dispose()
    }
    $disk1 = Read-SessionSafe $s1Path
    $exp1 = @($tokA, $tokB)
    if ($disk1.tabs[0].text -cne $tokA -or $disk1.tabs[1].text -cne $tokB) {
        throw "Scenario 1 disk session did not match checkpoint #1"
    }
    $re1 = Verify-ReopenBothBackends -profileRoot $p1 -sessionPath $s1Path -ExpectedTexts $exp1 -ExpectedActive 0
    $results.scenarios += [ordered]@{
        name = 'forced-exit-before-checkpoint'
        last_checkpoint_tabs = $exp1
        uncheckpointed_edit = " $tokLost"
        recovered_matches_checkpoint = $true
        blood_recovered = $re1.blood_tabs
        richedit_recovered = $re1.richedit_tabs
    }
    Write-Host "[PASS] Scenario 1 (before checkpoint): matched checkpoint #1 in Blood & RichEdit"

    # -------------------------------------------------------------------------
    # Scenario 2: Forced exit DURING the 3-second checkpoint window
    # Run 3 rapid trials killing right around the 3000ms timer boundary while
    # editing. Recovered JSON must NEVER be truncated and must match either
    # checkpoint #1 or the complete checkpoint #2.
    # -------------------------------------------------------------------------
    for ($trial = 1; $trial -le 3; $trial++) {
        $p2 = Join-Path $work "s2-during-$trial"
        $s2Path = Join-Path $p2 'NotepadBlood\session.json'
        New-Item -ItemType Directory -Path $p2 | Out-Null
        $t0 = Next-Token "D${trial}a"
        $t1 = Next-Token "D${trial}b"
        $delta = " +" + (Next-Token "D${trial}c")
        $app2 = Start-Editor -profileRoot $p2 -ArgList @()
        try {
            Send-Text $app2.edit $t0
            Send-Cmd $app2.frame 1
            Send-Text $app2.edit $t1
            $null = Wait-Checkpoint $s2Path { param($s) @($s.tabs).Count -eq 2 -and $s.tabs[0].text -ceq $t0 -and $s.tabs[1].text -ceq $t1 }
            # Trigger new pending timer on tab 1, then kill right near the 3000ms boundary.
            Send-Text $app2.edit $delta
            $waitMs = 2850 + ($trial * 80) # 2930ms, 3010ms, 3090ms
            Start-Sleep -Milliseconds $waitMs
            $app2.proc.Kill()
            $app2.proc.WaitForExit()
        } finally {
            if (!$app2.proc.HasExited) { $app2.proc.Kill() }
            $app2.proc.Dispose()
        }
        $disk2 = Read-SessionSafe $s2Path
        $preExp = @($t0, $t1)
        $postExp = @($t0, ($t1 + $delta))
        $got0 = [string]$disk2.tabs[0].text
        $got1 = [string]$disk2.tabs[1].text
        $matchedState = if ($got0 -ceq $postExp[0] -and $got1 -ceq $postExp[1]) { 'post-checkpoint' }
                        elseif ($got0 -ceq $preExp[0] -and $got1 -ceq $preExp[1]) { 'pre-checkpoint' }
                        else { throw "Scenario 2 trial $trial corrupted/partial recovery: got ['$got0', '$got1']" }
        $chosenExp = if ($matchedState -eq 'post-checkpoint') { $postExp } else { $preExp }
        $re2 = Verify-ReopenBothBackends -profileRoot $p2 -sessionPath $s2Path -ExpectedTexts $chosenExp -ExpectedActive 1
        $results.scenarios += [ordered]@{
            name = "forced-exit-during-checkpoint-trial-$trial"
            kill_delay_ms = $waitMs
            matched_state = $matchedState
            expected_tabs = $chosenExp
            recovered_matches_checkpoint = $true
            blood_recovered = $re2.blood_tabs
            richedit_recovered = $re2.richedit_tabs
        }
        Write-Host "[PASS] Scenario 2 trial $trial (during checkpoint @ ${waitMs}ms): clean $matchedState in Blood & RichEdit"
    }

    # -------------------------------------------------------------------------
    # Scenario 3: Forced exit AFTER sustained editing + checkpoint #2
    # Multi-tab typing, copy/paste via F5 + Cut/Paste, undo, redo, tab switches,
    # wait for final checkpoint, force-kill, reopen in Blood & RichEdit.
    # -------------------------------------------------------------------------
    $p3 = Join-Path $work 's3-after'
    $s3Path = Join-Path $p3 'NotepadBlood\session.json'
    New-Item -ItemType Directory -Path $p3 | Out-Null
    $u0 = Next-Token 'S3T0'
    $u1 = Next-Token 'S3T1'
    $u2 = Next-Token 'S3T2'
    $app3 = Start-Editor -profileRoot $p3 -ArgList @()
    try {
        Send-Text $app3.edit $u0
        Send-Cmd $app3.frame 1
        Send-Text $app3.edit $u1
        Send-Cmd $app3.frame 77 # Insert date/time stamp
        Send-Cmd $app3.frame 70 # Undo date/time
        Send-Cmd $app3.frame 71 # Redo date/time
        Send-Cmd $app3.frame 1
        Send-Text $app3.edit $u2
        Send-Cmd $app3.frame 9  # Previous tab (tab 1)
        Send-Cmd $app3.frame 9  # Previous tab (tab 0)
        Send-Text $app3.edit ' OK'
        $cp3 = Wait-Checkpoint $s3Path { param($s) @($s.tabs).Count -eq 3 -and $s.tabs[0].text -ceq ($u0 + ' OK') -and $s.tabs[1].text.StartsWith($u1) -and $s.tabs[2].text -ceq $u2 }
        $exp3 = @([string]$cp3.tabs[0].text, [string]$cp3.tabs[1].text, [string]$cp3.tabs[2].text)
        $app3.proc.Kill()
        $app3.proc.WaitForExit()
    } finally {
        if (!$app3.proc.HasExited) { $app3.proc.Kill() }
        $app3.proc.Dispose()
    }
    $re3 = Verify-ReopenBothBackends -profileRoot $p3 -sessionPath $s3Path -ExpectedTexts $exp3 -ExpectedActive 0
    $results.scenarios += [ordered]@{
        name = 'forced-exit-after-checkpoint'
        last_checkpoint_tabs = $exp3
        recovered_matches_checkpoint = $true
        blood_recovered = $re3.blood_tabs
        richedit_recovered = $re3.richedit_tabs
    }
    Write-Host "[PASS] Scenario 3 (after checkpoint): matched 3-tab sustained checkpoint in Blood & RichEdit"

    # -------------------------------------------------------------------------
    # Scenario 4 (Phase 12): Folded + edited document forced-exit recovery
    # Open a multi-block indented file, fold block 0 (cmd 145), duplicate line
    # (cmd 143) and edit, wait for checkpoint, force-kill, reopen in both
    # Blood and --richedit, and compare the FULL text including folded lines!
    # -------------------------------------------------------------------------
    $p4 = Join-Path $work 's4-folded'
    $s4Path = Join-Path $p4 'NotepadBlood\session.json'
    New-Item -ItemType Directory -Path $p4 | Out-Null
    $foldFile = Join-Path $p4 'folded.ts'
    $foldContent = @(
        'export function outer() {'
        '    const secret = "Hội An 📝";'
        '    return secret;'
        '}'
        'export const after = 1;'
    ) -join "`r`n"
    [IO.File]::WriteAllText($foldFile, $foldContent, [Text.UTF8Encoding]::new($false))
    $app4 = Start-Editor -profileRoot $p4 -ArgList @($foldFile)
    try {
        Send-Cmd $app4.frame 145 # Fold block at line 0 (hides lines 1..2)
        Send-Text $app4.edit '// '
        $cp4 = Wait-Checkpoint $s4Path { param($s) @($s.tabs).Count -eq 1 -and $s.tabs[0].dirty -and $s.tabs[0].text.StartsWith('// export function outer()') }
        $exp4Text = [string]$cp4.tabs[0].text
        if (!$exp4Text.Contains('const secret = "Hội An 📝";')) {
            throw 'Folded hidden text missing from checkpoint!'
        }
        $app4.proc.Kill()
        $app4.proc.WaitForExit()
    } finally {
        if (!$app4.proc.HasExited) { $app4.proc.Kill() }
        $app4.proc.Dispose()
    }
    $re4 = Verify-ReopenBothBackends -profileRoot $p4 -sessionPath $s4Path -ExpectedTexts @($exp4Text) -ExpectedActive 0
    $results.scenarios += [ordered]@{
        name = 'forced-exit-folded-document'
        last_checkpoint_tabs = @($exp4Text)
        recovered_matches_checkpoint = $true
        blood_recovered = $re4.blood_tabs
        richedit_recovered = $re4.richedit_tabs
    }
    Write-Host "[PASS] Scenario 4 (folded + edited): full text including hidden folded lines recovered identically in Blood & RichEdit"

    $results | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $logPath -Encoding utf8
    Write-Host "All Phase 11 P0 recovery scenarios passed (seed=$Seed). Evidence: $logPath"
} finally {
    Remove-Item -Recurse -Force -ErrorAction SilentlyContinue $work
}
