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
       <fb2k-test>\musical-key\detect-audio, and adds the same four cadences as
       MP3 from tests\fixtures\detect (eight files in all).
    2. For each target: resets the test install's profile (default settings:
       tag "Initial Key", Standard (flats) notation, no automatic file
       writing), installs the built component and starts foobar2000 minimised
       with FMK_SELFTEST_DETECT_DIR set. The component's self-test
       (src/self_test.cpp) loads the files, runs the context menu command
       "Detect key" on them by its GUID, waits for the tags and quits.
    3. Each file must carry the expected key in Standard (flats) notation:
       C, Am, Eb, Gbm.
    4. Again with fresh copies of the files and FMK_SELFTEST_DETECT_AUTO_WRITE=1,
       which turns on "Automatically write key tag to file after detection":
       the same keys must then be in the files themselves, read back from
       disk by the self-test, not from the database. With the default
       "Tracks analysed at once" the files are analysed in parallel on a
       multi-core machine and a drive not slow to read in parallel.

    In step 2, with the default settings, the key goes into foobar2000's
    database only, and the script checks that the files stay untagged.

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
    # Well above the self-test's two 120 s watchdogs (detection, then writing
    # the files) plus start-up and loading, so the watchdog's report is
    # written before this script gives up.
    [int]$TimeoutSeconds = 360,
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

# The test files come from FmkCadence in fb2k-common.ps1 (the cadence of
# tests/synth.h); 2 repeats make 12 s, one full analysis chunk plus 2 s.
$CadenceRepeats = 2

# Name -> tonic pitch class, minor, expected tag in Standard (flats).
$Cases = @(
    @{ Name = 'c-major';        Tonic = 0; Minor = $false; Expected = 'C' }
    @{ Name = 'a-minor';        Tonic = 9; Minor = $true;  Expected = 'Am' }
    @{ Name = 'e-flat-major';   Tonic = 3; Minor = $false; Expected = 'Eb' }
    @{ Name = 'f-sharp-minor';  Tonic = 6; Minor = $true;  Expected = 'Gbm' }
)

# Every case as WAV and as MP3: each format has its own tag writer. The WAVs
# are generated on each run; the MP3s are the same cadences, encoded once and
# kept in the repository so that no encoder is needed here:
#   ffmpeg -i <case>.wav -map_metadata -1 -fflags +bitexact -flags:a +bitexact
#     -c:a libmp3lame -b:a 64k -id3v2_version 0 -write_id3v1 0 <case>.mp3
$Mp3Fixtures = Join-Path $repoRoot 'tests\fixtures\detect'
$Files = @(foreach ($c in $Cases) {
    foreach ($ext in 'wav', 'mp3') { @{ File = "$($c.Name).$ext"; Expected = $c.Expected } }
})

function ConvertTo-Hex([string]$text) {
    return -join ([Text.Encoding]::UTF8.GetBytes($text) | ForEach-Object { $_.ToString('x2') })
}

function New-TestAudio([string]$folder = 'detect-audio') {
    $dir = Join-Path $Root "musical-key\$folder"
    # Fresh every run, so no stale file can carry a tag from earlier runs.
    if (Test-Path $dir) { Remove-Item $dir -Recurse -Force }
    New-Item -ItemType Directory -Path $dir | Out-Null
    foreach ($c in $Cases) {
        [FmkCadence]::WriteWav((Join-Path $dir "$($c.Name).wav"), $c.Tonic, $c.Minor, $CadenceRepeats)
        Copy-Item (Join-Path $Mp3Fixtures "$($c.Name).mp3") $dir
    }
    & $log "prepared $($Files.Count) test files in $dir"
    return $dir
}

# "<prefix>=<file>|<hex>" lines of the report: the report hashtable keeps
# only the last one per key, so read them from the file again.
function Read-ReportLines([string]$name, [string]$prefix) {
    $results = @{}
    foreach ($line in Get-Content (Join-Path (Get-Fb2kInstall $Root $name) 'fmk-selftest.txt') -Encoding UTF8) {
        if ($line -match "^$prefix=([^|]*)\|(.*)$") { $results[$Matches[1]] = $Matches[2] }
    }
    return $results
}

# Every case's file must have the expected key in $results (file -> hex).
function Get-WrongKeys([hashtable]$results) {
    $wrong = @()
    foreach ($c in $Files) {
        $got = $results[$c.File]
        if ($got -ne (ConvertTo-Hex $c.Expected)) {
            $text = if ($got) { [Text.Encoding]::UTF8.GetString([Convert]::FromHexString($got)) } else { '(no tag)' }
            $wrong += "$($c.File) has '$text', expected '$($c.Expected)'"
        }
    }
    return $wrong
}

function Test-Detection([string]$name, [string]$audio, [bool]$autoWrite) {
    $dll = Get-BuiltComponent $repoRoot $name
    Assert-NoFoobarRunning $name
    Initialize-Fb2kInstall $Root $name $log | Out-Null
    Reset-Fb2kProfile $Root $name
    Install-Fb2kComponent $Root $name $dll
    $environment = @{ FMK_SELFTEST_DETECT_DIR = $audio }
    $mode = 'database only'
    if ($autoWrite) { $environment['FMK_SELFTEST_DETECT_AUTO_WRITE'] = '1'; $mode = 'automatic writing to files' }
    & $log "$name`: running Detect key ($mode) in foobar2000 $($Fb2kTargets[$name].Version) (minimised) ..."
    $report = Invoke-Fb2kSelfTest -Root $Root -Name $name -Environment $environment -TimeoutSeconds $TimeoutSeconds -Log $log
    if ($report['detect_error']) { throw "$name`: $($report['detect_error'])" }

    $wrong = @(Get-WrongKeys (Read-ReportLines $name 'detect'))
    if ($report['detect_complete'] -ne '1' -or $wrong.Count -gt 0) {
        throw "$name ($mode): detect_complete=$($report['detect_complete']); " + ($wrong -join '; ')
    }
    $keys = @($Cases | ForEach-Object { $_.Expected }) -join ', '
    if (-not $autoWrite) {
        if ($report['auto_write'] -ne '0') { throw "$name`: auto_write=$($report['auto_write']), expected the default 0" }
        & $log "$name`: all $($Files.Count) files got the expected key in the database ($keys)."
        return
    }
    if ($report['auto_write'] -ne '1') { throw "$name`: auto_write=$($report['auto_write']), expected 1" }
    $wrong = @(Get-WrongKeys (Read-ReportLines $name 'detect_file'))
    if ($report['detect_file_complete'] -ne '1' -or $wrong.Count -gt 0) {
        $errors = @(Get-Content (Join-Path (Get-Fb2kInstall $Root $name) 'fmk-selftest.txt') -Encoding UTF8 | Where-Object { $_ -like 'detect_file_error=*' })
        throw "$name ($mode): detect_file_complete=$($report['detect_file_complete']); in the files: " + (@($wrong) + $errors -join '; ')
    }
    & $log "$name`: all $($Files.Count) files carry the expected key in the file itself ($keys)."
}

# Size and modification time of each test file, to show that a
# database-only run left the files alone.
function Get-FileStamps([string]$audio) {
    $stamps = @{}
    foreach ($c in $Files) {
        $item = Get-Item (Join-Path $audio $c.File)
        $stamps[$c.File] = "$($item.Length) bytes, modified $($item.LastWriteTimeUtc.ToString('o'))"
    }
    return $stamps
}

function Assert-Untouched([string]$name, [string]$audio, [hashtable]$before) {
    $after = Get-FileStamps $audio
    foreach ($c in $Files) {
        if ($after[$c.File] -ne $before[$c.File]) {
            throw "$name`: $($c.File) was changed without automatic writing ($($before[$c.File]) -> $($after[$c.File]))"
        }
    }
}

try {
    $audio = New-TestAudio
    $stamps = Get-FileStamps $audio
}
catch { Finish $false "FAILED: could not generate test audio: $($_.Exception.Message)" }
foreach ($name in $Target) {
    try {
        Test-Detection $name $audio $false
        Assert-Untouched $name $audio $stamps
        # Fresh files per target: tags written by one foobar2000 must not
        # carry over to the next.
        Test-Detection $name (New-TestAudio 'detect-audio-write') $true
    }
    catch { Finish $false "FAILED: $($_.Exception.Message)" }
}
Finish $true "PASSED: Detect key works inside foobar2000, with and without automatic writing to files ($($Target -join ', '))."
