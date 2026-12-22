# Windows PowerShell 5.1 turns a native program's stderr into terminating
# errors under $ErrorActionPreference = 'Stop'; PowerShell 7 does not.
#Requires -Version 7.0
<#
.SYNOPSIS
    Measures foobar2000's peak memory while "Detect key" analyses one long
    track, and fails if the built component needs more than a threshold.

.DESCRIPTION
    Never touches the user's real foobar2000 (see fb2k-common.ps1).
    1. Writes one C major cadence of -Minutes minutes, 44.1 kHz stereo
       (the signal of tests/synth.h, repeated), into
       <fb2k-test>\musical-key\memory-audio.
    2. For each target: resets the test install's profile, installs the
       built component and runs "Detect key" on the file through the
       component's self-test (FMK_SELFTEST_DETECT_DIR), as
       fb2k-detect-test.ps1 does.
    3. Reads the peak working set and the peak private memory of the whole
       foobar2000 process after it exits (exact peaks, not samples), checks
       that the file got C and that the peak private memory stays under
       -MaxPrivateMB.

    Up to v1.2.1 the detector held the whole track in memory and peaked at
    about 2.3 GB here on x64; the streaming detector stays in tens of MB
    (HANDOFF.md 3.5). -BaselineDir measures an older build too, for the
    comparison only: a folder laid out like an unzipped .fb2k-component
    (foo_musical_key.dll for x86, x64\foo_musical_key.dll for x64).

    Refuses to run while any foobar2000 is open. foobar2000 windows appear
    minimised for a few seconds per target and build: tell the user before
    every run. Output is plain line-by-line text; ends with a tone (-NoTone:
    none).

.EXAMPLE
    pwsh -NoProfile -File scripts\fb2k-memory-test.ps1
    pwsh -NoProfile -File scripts\fb2k-memory-test.ps1 -Target x64 -BaselineDir C:\temp\v1.2.1
#>
param(
    [ValidateSet('x64', 'x86', 'x86-1.6')]
    [string[]]$Target = @('x64', 'x86', 'x86-1.6'),
    # The self-test gives detection 120 s (kDetectWatchdogMs in
    # src/self_test.cpp); 30 minutes keeps well inside that on every target.
    [ValidateRange(1, 30)]
    [int]$Minutes = 10,
    # Measured 2026-12-22 with 10 minutes: 24 MB on x64 and 19 MB on x86,
    # foobar2000 itself included. Four times that leaves room for other
    # foobar2000 versions while still failing at once if the whole track is
    # held again (over 1.5 GB).
    [int]$MaxPrivateMB = 100,
    [string]$BaselineDir = '',
    [string]$Root = '',
    [int]$TimeoutSeconds = 240,
    [switch]$NoTone
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'fb2k-common.ps1')
$repoRoot = Split-Path -Parent $PSScriptRoot
$Root = Get-Fb2kTestRoot $Root $repoRoot

$log = { param([string]$text) Write-Host "fb2k-memory: $text" }

function Finish([bool]$ok, [string]$text) {
    & $log $text
    if (-not $NoTone) {
        try { if ($ok) { [console]::Beep(880, 250) } else { [console]::Beep(220, 600) } }
        catch { & $log "(tone unavailable: $($_.Exception.Message))" }
    }
    if ($ok) { exit 0 } else { exit 1 }
}

$FileName = 'c-major-long.wav'
$ExpectedHex = -join ([Text.Encoding]::UTF8.GetBytes('C') | ForEach-Object { $_.ToString('x2') })

function Get-BaselineDll([string]$name) {
    $relative = if ($Fb2kTargets[$name].Platform -eq 'x64') { 'x64\foo_musical_key.dll' } else { 'foo_musical_key.dll' }
    $dll = Join-Path $BaselineDir $relative
    if (-not (Test-Path -LiteralPath $dll)) { throw "baseline for $name not found: $dll" }
    return $dll
}

# Returns @{ WorkingSetMB; PrivateMB; Seconds } for one build on one target.
function Measure-Build([string]$name, [string]$label, [string]$dll, [string]$audio) {
    Assert-NoFoobarRunning $name
    Initialize-Fb2kInstall $Root $name $log | Out-Null
    Reset-Fb2kProfile $Root $name
    Install-Fb2kComponent $Root $name $dll
    & $log "$name $label`: running Detect key in foobar2000 $($Fb2kTargets[$name].Version) (minimised) ..."
    $start = Get-Date
    $report = Invoke-Fb2kSelfTest -Root $Root -Name $name -Environment @{ FMK_SELFTEST_DETECT_DIR = $audio } -TimeoutSeconds $TimeoutSeconds -MeasureMemory -Log $log
    $seconds = ((Get-Date) - $start).TotalSeconds
    if ($report['detect_error']) { throw "$name $label`: $($report['detect_error'])" }
    if ($report['detect_complete'] -ne '1') { throw "$name $label`: detection did not complete" }
    # The report hashtable keeps the last "detect=" line, and there is one file.
    if ($report['detect'] -ne "$FileName|$ExpectedHex") { throw "$name $label`: expected key C, report says '$($report['detect'])'" }
    $result = @{ WorkingSetMB = $report['peak_working_set_bytes'] / 1MB; PrivateMB = $report['peak_private_bytes'] / 1MB; Seconds = $seconds }
    & $log ("$name $label`: detected C; peak working set {0:N0} MB, peak private memory {1:N0} MB, {2:N1} s in all." -f $result.WorkingSetMB, $result.PrivateMB, $result.Seconds)
    return $result
}

try {
    $audio = Join-Path $Root 'musical-key\memory-audio'
    if (Test-Path $audio) { Remove-Item $audio -Recurse -Force }
    New-Item -ItemType Directory -Path $audio | Out-Null
    # One file for every target and build: with the default settings the
    # key goes into foobar2000's database in the profile, which
    # Reset-Fb2kProfile wipes before each build, and never into the file
    # (checked 2026-12-22: identical to a fresh one after detection), so no
    # later build finds the track already tagged and skips analysing it.
    # 6 s per repeat of the cadence.
    [FmkCadence]::WriteWav((Join-Path $audio $FileName), 0, $false, $Minutes * 10, 2)
    & $log "generated a $Minutes-minute 44.1 kHz stereo C major file in $audio"
}
catch { Finish $false "FAILED: could not generate test audio: $($_.Exception.Message)" }

$over = @()
$baselineFailed = @()
foreach ($name in $Target) {
    try {
        $built = Measure-Build $name 'built' (Get-BuiltComponent $repoRoot $name) $audio
        if ($built.PrivateMB -gt $MaxPrivateMB) { $over += ("{0} ({1:N0} MB)" -f $name, $built.PrivateMB) }
    }
    catch { Finish $false "FAILED: $($_.Exception.Message)" }
    if ($BaselineDir) {
        # For comparison only: an old whole-track build may run out of
        # memory on a long track (1.5 GB at 10 minutes on x86), which says
        # nothing about the built component, so it is reported, not failed.
        try {
            $old = Measure-Build $name 'baseline' (Get-BaselineDll $name) $audio
            & $log ("$name`: the baseline peaked at {0:N1} times the built component's private memory." -f ($old.PrivateMB / $built.PrivateMB))
        }
        catch {
            & $log "$name`: WARNING: the baseline could not be measured: $($_.Exception.Message)"
            $baselineFailed += $name
        }
    }
}
if ($over.Count -gt 0) { Finish $false "FAILED: peak private memory over $MaxPrivateMB MB on $($over -join ', ')." }
$note = if ($baselineFailed.Count -gt 0) { " Baseline not measured on $($baselineFailed -join ', ') (see the warnings above)." } else { '' }
Finish $true "PASSED: Detect key on a $Minutes-minute track stays under $MaxPrivateMB MB of private memory ($($Target -join ', ')).$note"
