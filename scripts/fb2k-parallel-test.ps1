# Windows PowerShell 5.1 turns a native program's stderr into terminating
# errors under $ErrorActionPreference = 'Stop'; PowerShell 7 does not.
#Requires -Version 7.0
<#
.SYNOPSIS
    Times "Detect key" on a folder of music with different numbers of tracks
    analysed at once, inside a throwaway foobar2000, and checks that every
    run gives the same keys.

.DESCRIPTION
    Never touches the user's real foobar2000 (see fb2k-common.ps1).
    For each entry of -Workers: resets the test install's profile, installs
    the built component and starts foobar2000 minimised with
    FMK_SELFTEST_TIME_DIR (src/self_test.cpp). The component runs the code of
    "Detect key" (detect_keys) on every playable file below -MusicDir, first
    subsong only, writes the keys to its report instead of tagging, and
    quits. Only the analysis is timed. The peak private memory of the whole
    foobar2000 process is measured too.

    Every run must give exactly the keys of the first run, and no track may
    fail in one run but not in another. The default list starts and ends
    with 1 worker, so the difference between the two shows how much the
    operating system's file cache alone speeds up a second pass.

    The files are only read. A run loads every processor core for its
    duration (workers run at below-normal priority). Refuses to run while any
    foobar2000 is open; tell the user before every run. Output is plain
    line-by-line text; ends with a tone (-NoTone: none).

.EXAMPLE
    pwsh -NoProfile -File scripts\fb2k-parallel-test.ps1
    pwsh -NoProfile -File scripts\fb2k-parallel-test.ps1 -Target x86 -Workers 1,4
#>
param(
    [string]$MusicDir = '',
    # A comma-separated list, as text: pwsh -File passes "1,4" as one string,
    # which an [int[]] parameter would read as 14.
    [string]$Workers = '1,2,4,8,1',
    [ValidateSet('x64', 'x86', 'x86-1.6')]
    [string]$Target = 'x64',
    [int]$TimeoutMinutes = 60,
    [string]$Root = '',
    [switch]$NoTone
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'fb2k-common.ps1')
$repoRoot = Split-Path -Parent $PSScriptRoot
$Root = Get-Fb2kTestRoot $Root $repoRoot
# The user's own sample of many genres (ignored by Git, AGENTS.md).
if (-not $MusicDir) { $MusicDir = Join-Path $repoRoot 'music_sample' }

$log = { param([string]$text) Write-Host "fb2k-parallel: $text" }

function Finish([bool]$ok, [string]$text) {
    & $log $text
    if (-not $NoTone) {
        try { if ($ok) { [console]::Beep(880, 250) } else { [console]::Beep(220, 600) } }
        catch { & $log "(tone unavailable: $($_.Exception.Message))" }
    }
    if ($ok) { exit 0 } else { exit 1 }
}

function ConvertFrom-Hex([string]$hex) {
    if (-not $hex) { return '' }
    return [Text.Encoding]::UTF8.GetString([Convert]::FromHexString($hex))
}

if (-not (Test-Path -LiteralPath $MusicDir -PathType Container)) { Finish $false "FAILED: music folder not found: $MusicDir" }
$counts = @()
foreach ($part in ($Workers -split ',')) {
    $n = 0
    if (-not [int]::TryParse($part.Trim(), [ref]$n) -or $n -lt 1) { Finish $false "FAILED: -Workers needs counts of 1 or more, separated by commas, not '$Workers'." }
    $counts += $n
}

$name = $Target
$dll = Get-BuiltComponent $repoRoot $name
$baseKeys = $null
$baseSeconds = $null
$problems = @()
$run = 0
& $log "$name`: timing Detect key on $MusicDir with $($counts -join ', ') workers, in foobar2000 $($Fb2kTargets[$name].Version) (minimised) ..."
foreach ($count in $counts) {
    try {
        Assert-NoFoobarRunning $name
        $install = Initialize-Fb2kInstall $Root $name $log
        Reset-Fb2kProfile $Root $name
        Install-Fb2kComponent $Root $name $dll
        $report = Invoke-Fb2kSelfTest -Root $Root -Name $name `
            -Environment @{ FMK_SELFTEST_TIME_DIR = $MusicDir; FMK_SELFTEST_TIME_WORKERS = "$count" } `
            -TimeoutSeconds ($TimeoutMinutes * 60) -MeasureMemory -Log $log
    }
    catch { Finish $false "FAILED: $($_.Exception.Message)" }
    if ($report['time_complete'] -ne '1') { Finish $false "FAILED: $count workers: the run did not complete ($(ConvertFrom-Hex $report['time_failure']))." }

    # One line per track; the report hashtable keeps only the last of each key.
    $keys = [ordered]@{}
    $unopened = @()
    $perTrack = @()
    foreach ($line in Get-Content (Join-Path (Get-Fb2kInstall $Root $name) 'fmk-selftest.txt') -Encoding UTF8) {
        if ($line -match '^time_key=([^|]*)\|([^|]*)\|(.*)$') {
            $path = ConvertFrom-Hex $Matches[1]
            $keys[$path] = [int]$Matches[2]
            $perTrack += "$path`t$($Matches[2])`t$($Matches[3])"
        }
        elseif ($line -match '^time_error=([^|]*)\|(.*)$') { $unopened += "$(ConvertFrom-Hex $Matches[1]): $(ConvertFrom-Hex $Matches[2])" }
    }
    $seconds = [double]::Parse($report['time_seconds'], [Globalization.CultureInfo]::InvariantCulture)
    $privateMB = $report['peak_private_bytes'] / 1MB
    # Path, key and seconds per track (invariant numbers, as the component
    # writes them), one file per run.
    $run = if ($run) { $run + 1 } else { 1 }
    $tsv = Join-Path $Root "musical-key\parallel-run$run-$($count)workers.tsv"
    $perTrack | Set-Content -LiteralPath $tsv -Encoding UTF8

    $differ = @()
    if ($null -eq $baseKeys) {
        $baseKeys = $keys
        $baseSeconds = $seconds
        $speed = ''
    } else {
        foreach ($k in $baseKeys.Keys) { if ($keys[$k] -ne $baseKeys[$k]) { $differ += $k } }
        foreach ($k in $keys.Keys) { if (-not $baseKeys.Contains($k)) { $differ += $k } }
        $speed = (", {0:N2} times as fast as the first run" -f ($baseSeconds / $seconds))
    }
    & $log ("{0} workers ({1} cores): {2} tracks in {3:N1} s{4}; peak private memory {5:N0} MB; {6} failed, {7} could not be opened; {8} keys differ from the first run." -f `
        $report['time_workers'], $report['time_cores'], $report['time_tracks'], $seconds, $speed, $privateMB, $report['time_failed'], $report['time_unopened'], $differ.Count)
    foreach ($u in $unopened) { & $log "  not opened: $u" }
    foreach ($d in $differ) { & $log "  differs: $d (first run $($baseKeys[$d]), this run $($keys[$d]))" }
    if ([int]$report['time_unreadable_folders'] -gt 0) { & $log "  WARNING: $($report['time_unreadable_folders']) folders could not be read." }
    if ($differ.Count -gt 0) { $problems += "$count workers: $($differ.Count) keys differ" }
}
if ($problems.Count -gt 0) { Finish $false "FAILED: $($problems -join '; ')." }
Finish $true "PASSED: every run gave the same keys ($($counts -join ', ') workers)."
