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
       MP3, FLAC and M4A from tests\fixtures\detect, and album.wav with
       album.cue, one track per cadence (20 tracks in all; the component never
       writes the 4 CUE tracks, which must keep their keys in the database,
       HANDOFF.md 3.19).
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

# Every case as WAV, MP3, FLAC and M4A (each format has its own tag writer),
# and once more as a track of a CUE sheet over one image (several tracks share
# one file). The WAVs, the image and the sheet are generated on each run; the
# others are the same cadences, encoded once and kept in the repository so
# that no encoder is needed here:
#   ffmpeg -i <case>.wav -map_metadata -1 -fflags +bitexact -flags:a +bitexact
# followed by
#   -c:a libmp3lame -b:a 64k -id3v2_version 0 -write_id3v1 0 <case>.mp3
#   -ar 22050 -c:a flac -compression_level 12 <case>.flac
#   -c:a aac -b:a 64k <case>.m4a
$Fixtures = Join-Path $repoRoot 'tests\fixtures\detect'
$Files = @(foreach ($c in $Cases) {
    foreach ($ext in 'wav', 'mp3', 'flac', 'm4a') { @{ File = "$($c.Name).$ext"; Expected = $c.Expected } }
})
# Track n of album.cue is the n-th case; the self-test names it "album.cue:n".
$n = 0
$Files += @(foreach ($c in $Cases) { $n++; @{ File = "album.cue:$n"; Expected = $c.Expected } })

function ConvertTo-Hex([string]$text) {
    return -join ([Text.Encoding]::UTF8.GetBytes($text) | ForEach-Object { $_.ToString('x2') })
}

# album.wav, the cases' WAVs one after another, and album.cue with one track
# per case. FmkCadence writes a plain 44-byte header and 16-bit mono.
function New-TestAlbum([string]$dir) {
    $image = [IO.MemoryStream]::new()
    $sheet = @('FILE "album.wav" WAVE')
    $header = $null
    $n = 0
    foreach ($c in $Cases) {
        $bytes = [IO.File]::ReadAllBytes((Join-Path $dir "$($c.Name).wav"))
        if (-not $header) { $header = [byte[]]$bytes[0..43]; $image.Write($header, 0, 44) }
        $n++
        $seconds = [int](($image.Length - 44) / (44100 * 2))
        $sheet += "  TRACK $($n.ToString('00')) AUDIO"
        $sheet += "    INDEX 01 $(([int][Math]::Floor($seconds / 60)).ToString('00')):$(($seconds % 60).ToString('00')):00"
        $image.Write($bytes, 44, $bytes.Length - 44)
    }
    $all = $image.ToArray()
    [BitConverter]::GetBytes([uint32]($all.Length - 8)).CopyTo($all, 4)
    [BitConverter]::GetBytes([uint32]($all.Length - 44)).CopyTo($all, 40)
    [IO.File]::WriteAllBytes((Join-Path $dir 'album.wav'), $all)
    Set-Content (Join-Path $dir 'album.cue') $sheet -Encoding ascii
}

function New-TestAudio([string]$folder = 'detect-audio') {
    $dir = Join-Path $Root "musical-key\$folder"
    # Fresh every run, so no stale file can carry a tag from earlier runs.
    if (Test-Path $dir) { Remove-Item $dir -Recurse -Force }
    New-Item -ItemType Directory -Path $dir | Out-Null
    foreach ($c in $Cases) {
        [FmkCadence]::WriteWav((Join-Path $dir "$($c.Name).wav"), $c.Tonic, $c.Minor, $CadenceRepeats)
        foreach ($ext in 'mp3', 'flac', 'm4a') { Copy-Item (Join-Path $Fixtures "$($c.Name).$ext") $dir }
    }
    New-TestAlbum $dir
    & $log "prepared $($Files.Count) test tracks in $dir"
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
function Get-WrongKeys([hashtable]$results, [object[]]$checked) {
    $wrong = @()
    foreach ($c in $checked) {
        $got = $results[$c.File]
        if ($got -ne (ConvertTo-Hex $c.Expected)) {
            $text = if ($got) { [Text.Encoding]::UTF8.GetString([Convert]::FromHexString($got)) } else { '(no tag)' }
            $wrong += "$($c.File) has '$text', expected '$($c.Expected)'"
        }
    }
    return $wrong
}

function Test-Detection([string]$name, [string]$audio, [bool]$autoWrite) {
    $before = Get-FileStamps $audio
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

    $wrong = @(Get-WrongKeys (Read-ReportLines $name 'detect') $Files)
    if ($report['detect_complete'] -ne '1' -or $wrong.Count -gt 0) {
        throw "$name ($mode): detect_complete=$($report['detect_complete']); " + ($wrong -join '; ')
    }
    $keys = @($Cases | ForEach-Object { $_.Expected }) -join ', '
    if (-not $autoWrite) {
        if ($report['auto_write'] -ne '0') { throw "$name`: auto_write=$($report['auto_write']), expected the default 0" }
        & $log "$name`: all $($Files.Count) tracks got the expected key in the database ($keys)."
        return
    }
    if ($report['auto_write'] -ne '1') { throw "$name`: auto_write=$($report['auto_write']), expected 1" }
    $written = @($Files | Where-Object { $_.File -notlike 'album.cue:*' })
    $wrong = @(Get-WrongKeys (Read-ReportLines $name 'detect_file') $written)
    if ($report['detect_file_complete'] -ne '1' -or $wrong.Count -gt 0) {
        $errors = @(Get-Content (Join-Path (Get-Fb2kInstall $Root $name) 'fmk-selftest.txt') -Encoding UTF8 | Where-Object { $_ -like 'detect_file_error=*' })
        throw "$name ($mode): detect_file_complete=$($report['detect_file_complete']); in the files: " + (@($wrong) + $errors -join '; ')
    }
    & $log "$name`: all $($written.Count) files carry the expected key in the file itself ($keys)."
    # No track may lose its key in the database by the writing, and the CUE
    # sheet, whose tracks are never written, must be as generated.
    $wrong = @(Get-WrongKeys (Read-ReportLines $name 'detect_after') $Files)
    if ($wrong.Count -gt 0) { throw "$name ($mode): in the database after writing: " + ($wrong -join '; ') }
    $now = Get-FileStamps $audio
    foreach ($file in 'album.cue', 'album.wav') {
        if ($now[$file] -ne $before[$file]) { throw "$name`: $file was written to ($($before[$file]) -> $($now[$file]))" }
    }
    & $log "$name`: all $($Files.Count) tracks still have their key in the database."
}

# Size and modification time of each test file, to show that a
# database-only run left the files alone.
function Get-FileStamps([string]$audio) {
    $stamps = @{}
    foreach ($item in Get-ChildItem $audio -File) {
        $stamps[$item.Name] = "$($item.Length) bytes, modified $($item.LastWriteTimeUtc.ToString('o'))"
    }
    return $stamps
}

function Assert-Untouched([string]$name, [string]$audio, [hashtable]$before) {
    $after = Get-FileStamps $audio
    foreach ($file in $before.Keys) {
        if ($after[$file] -ne $before[$file]) {
            throw "$name`: $file was changed without automatic writing ($($before[$file]) -> $($after[$file]))"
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
