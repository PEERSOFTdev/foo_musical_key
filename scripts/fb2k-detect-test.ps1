# Windows PowerShell 5.1 turns a native program's stderr into terminating
# errors under $ErrorActionPreference = 'Stop'; PowerShell 7 does not.
#Requires -Version 7.0
<#
.SYNOPSIS
    Runs "Detect key" inside a throwaway foobar2000 on generated audio and
    checks the key tags it writes.

.DESCRIPTION
    Never touches the user's real foobar2000 (see fb2k-common.ps1).
    1. Writes four 12-second WAV files with I-IV-V-I (or harmonic-minor
       i-iv-V-i) cadences in C major, A minor, Eb major and F# minor, the same
       signal as the unit tests' tests/synth.h, into
       <fb2k-test>\musical-key\detect-audio.
    2. For each target: resets the test install's profile (default settings:
       tag "Initial Key", Standard (flats) notation, no automatic file
       writing), installs the built component and starts foobar2000 minimised
       with FMK_SELFTEST_DETECT_DIR set. The component's self-test
       (src/self_test.cpp) loads the files, runs the context menu command
       "Detect key" on them by its GUID, waits for the tags and quits.
    3. Each file must carry the expected key in Standard (flats) notation:
       C, Am, Eb, Gbm.

    The files are only analysed: with the default settings the key goes into
    foobar2000's database, not into the files.

    Refuses to run while any foobar2000 is open. foobar2000 windows appear
    minimised for a few seconds per target: tell the user before every run.
    Output is plain line-by-line text; ends with a tone (-NoTone: none).

.EXAMPLE
    pwsh -NoProfile -File scripts\fb2k-detect-test.ps1
    pwsh -NoProfile -File scripts\fb2k-detect-test.ps1 -Target x86-1.6
#>
param(
    [ValidateSet('x64', 'x86', 'x86-1.6')]
    [string[]]$Target = @('x64', 'x86', 'x86-1.6'),
    [string]$Root = '',
    # Well above the self-test's 120 s watchdog plus start-up and loading, so
    # the watchdog's report is written before this script gives up.
    [int]$TimeoutSeconds = 240,
    [switch]$NoTone
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'fb2k-common.ps1')
$repoRoot = Split-Path -Parent $PSScriptRoot
$Root = Get-Fb2kTestRoot $Root $repoRoot

$log = { param([string]$text) Write-Host "fb2k-detect: $text" }

function Finish([bool]$ok, [string]$text) {
    & $log $text
    if (-not $NoTone) {
        try { if ($ok) { [console]::Beep(880, 250) } else { [console]::Beep(220, 600) } }
        catch { & $log "(tone unavailable: $($_.Exception.Message))" }
    }
    if ($ok) { exit 0 } else { exit 1 }
}

# Same cadence as tests/synth.h (kept in step by hand; the unit tests show
# that libkeyfinder detects these keys from exactly this signal). Compiled C#,
# because a PowerShell loop would take minutes for 4 x 529,200 samples.
Add-Type -TypeDefinition @'
using System;
using System.IO;
public static class FmkCadence {
    static double Hz(int note) { return 440.0 * Math.Pow(2.0, (note - 69) / 12.0); }
    public static void WriteWav(string path, int tonic, bool minor) {
        const int rate = 44100; const double secondsPerChord = 1.5; const int repeats = 2;
        int[][] chords = minor
            ? new[] { new[]{0,1}, new[]{5,1}, new[]{7,0}, new[]{0,1} }   // {root, minor triad}
            : new[] { new[]{0,0}, new[]{5,0}, new[]{7,0}, new[]{0,0} };
        int chordFrames = (int)(secondsPerChord * rate);
        int fade = rate / 100;
        int total = chordFrames * 4 * repeats;
        var pcm = new short[total];
        int pos = 0;
        for (int r = 0; r < repeats; ++r)
            for (int c = 0; c < 4; ++c) {
                int rootPc = (tonic + chords[c][0]) % 12;
                int third = chords[c][1] == 1 ? 3 : 4;
                int[] notes = { 48 + rootPc, 60 + rootPc, 60 + rootPc + third, 60 + rootPc + 7 };
                for (int f = 0; f < chordFrames; ++f) {
                    double t = (double)f / rate, v = 0;
                    foreach (int n in notes) { double hz = Hz(n); for (int h = 1; h <= 6; ++h) v += Math.Sin(6.283185307179586 * hz * h * t) / h; }
                    double env = 1.0;
                    if (f < fade) env = (double)f / fade;
                    else if (f >= chordFrames - fade) env = (double)(chordFrames - f) / fade;
                    double s = v * env * 0.08;
                    pcm[pos++] = (short)Math.Round(Math.Max(-1.0, Math.Min(1.0, s)) * 32767);
                }
            }
        using (var w = new BinaryWriter(File.Create(path))) {
            int data = total * 2;
            w.Write(new[]{(byte)'R',(byte)'I',(byte)'F',(byte)'F'}); w.Write(36 + data);
            w.Write(new[]{(byte)'W',(byte)'A',(byte)'V',(byte)'E',(byte)'f',(byte)'m',(byte)'t',(byte)' '});
            w.Write(16); w.Write((short)1); w.Write((short)1); w.Write(rate); w.Write(rate * 2); w.Write((short)2); w.Write((short)16);
            w.Write(new[]{(byte)'d',(byte)'a',(byte)'t',(byte)'a'}); w.Write(data);
            foreach (short s in pcm) w.Write(s);
        }
    }
}
'@

# File name -> tonic pitch class, minor, expected tag in Standard (flats).
$Cases = @(
    @{ File = 'c-major.wav';        Tonic = 0; Minor = $false; Expected = 'C' }
    @{ File = 'a-minor.wav';        Tonic = 9; Minor = $true;  Expected = 'Am' }
    @{ File = 'e-flat-major.wav';   Tonic = 3; Minor = $false; Expected = 'Eb' }
    @{ File = 'f-sharp-minor.wav';  Tonic = 6; Minor = $true;  Expected = 'Gbm' }
)

function ConvertTo-Hex([string]$text) {
    return -join ([Text.Encoding]::UTF8.GetBytes($text) | ForEach-Object { $_.ToString('x2') })
}

function New-TestAudio {
    $dir = Join-Path $Root 'musical-key\detect-audio'
    # Fresh every run, so no stale file can carry a tag from earlier runs.
    if (Test-Path $dir) { Remove-Item $dir -Recurse -Force }
    New-Item -ItemType Directory -Path $dir | Out-Null
    foreach ($c in $Cases) { [FmkCadence]::WriteWav((Join-Path $dir $c.File), $c.Tonic, $c.Minor) }
    & $log "generated $($Cases.Count) test files in $dir"
    return $dir
}

function Test-Detection([string]$name, [string]$audio) {
    $dll = Get-BuiltComponent $repoRoot $name
    Assert-NoFoobarRunning $name
    Initialize-Fb2kInstall $Root $name $log | Out-Null
    Reset-Fb2kProfile $Root $name
    Install-Fb2kComponent $Root $name $dll
    & $log "$name`: running Detect key in foobar2000 $($Fb2kTargets[$name].Version) (minimised) ..."
    $report = Invoke-Fb2kSelfTest -Root $Root -Name $name -Environment @{ FMK_SELFTEST_DETECT_DIR = $audio } -TimeoutSeconds $TimeoutSeconds -Log $log
    if ($report['detect_error']) { throw "$name`: $($report['detect_error'])" }

    # "detect=<file>|<hex>" lines: the report hashtable keeps only the last
    # one per key, so read them from the file again.
    $results = @{}
    foreach ($line in Get-Content (Join-Path (Get-Fb2kInstall $Root $name) 'fmk-selftest.txt') -Encoding UTF8) {
        if ($line -match '^detect=([^|]*)\|(.*)$') { $results[$Matches[1]] = $Matches[2] }
    }
    $wrong = @()
    foreach ($c in $Cases) {
        $got = $results[$c.File]
        if ($got -ne (ConvertTo-Hex $c.Expected)) {
            $text = if ($got) { [Text.Encoding]::UTF8.GetString([Convert]::FromHexString($got)) } else { '(no tag)' }
            $wrong += "$($c.File) has '$text', expected '$($c.Expected)'"
        }
    }
    if ($report['detect_complete'] -ne '1' -or $wrong.Count -gt 0) {
        throw "$name`: detect_complete=$($report['detect_complete']); " + ($wrong -join '; ')
    }
    & $log "$name`: all $($Cases.Count) files got the expected key ($(@($Cases | ForEach-Object { $_.Expected }) -join ', '))."
}

try { $audio = New-TestAudio }
catch { Finish $false "FAILED: could not generate test audio: $($_.Exception.Message)" }
foreach ($name in $Target) {
    try { Test-Detection $name $audio }
    catch { Finish $false "FAILED: $($_.Exception.Message)" }
}
Finish $true "PASSED: Detect key works inside foobar2000 ($($Target -join ', '))."
