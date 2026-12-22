# Windows PowerShell 5.1 turns a native program's stderr into terminating
# errors under $ErrorActionPreference = 'Stop'; PowerShell 7 does not.
#Requires -Version 7.0
<#
.SYNOPSIS
    Compares whole-track with chunked key detection on audio files, inside a
    throwaway foobar2000 (HANDOFF.md 6.2).
.DESCRIPTION
    Never touches the user's real foobar2000 (see fb2k-common.ps1), and only
    reads the audio files: no tags are written.
    Starts foobar2000 minimised with FMK_SELFTEST_COMPARE_DIR set. The
    component's self-test (src/self_test.cpp) decodes each file foobar2000 can
    play once, analyses it both whole-track (the detector up to v1.2.1) and
    in 10 s chunks (the detector now), and reports both keys, each key's
    margin over the runner-up, and how far apart the two chroma vectors are.
    Without -MusicDir: eight generated 30 s cadences, which must all give the
    same key both ways. With -MusicDir: the files below that folder; keys
    that differ are findings, not failures, and are listed with their
    margins, so near-ties can be told apart from real disagreements.
    The whole-track side holds a track in memory as v1.2.1 did (2.3 GB at
    10 minutes of 44.1 kHz stereo on x64), so tracks over the cap get only
    the chunked side, and x64 is the default. The cap counts samples:
    -MaxWholeMinutes is in minutes of 44.1 kHz stereo (default 10 on x64,
    5 on x86), so hi-res and multichannel tracks reach it sooner.
    Files whose data is only in the cloud (OneDrive) are left out, so
    nothing is downloaded; symbolic links and junctions are not followed.
    Full results go to <fb2k-test>\musical-key\compare-results.tsv.
    Refuses to run while any foobar2000 is open. A foobar2000 window and a
    progress window appear minimised for the whole run: tell the user before
    every run.
    Output is plain line-by-line text; ends with a tone (-NoTone: none).
.EXAMPLE
    pwsh -NoProfile -File scripts\fb2k-compare-test.ps1
    pwsh -NoProfile -File scripts\fb2k-compare-test.ps1 -MusicDir D:\Music -Limit 300
#>
param(
    [string]$MusicDir = '',
    [ValidateSet('x64', 'x86')]
    [string]$Target = 'x64',
    # Stop after this many files (0: all).
    [int]$Limit = 0,
    # 0: the component's default for the target.
    [double]$MaxWholeMinutes = 0,
    [int]$TimeoutMinutes = 120,
    [string]$Root = '',
    [switch]$NoTone
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'fb2k-common.ps1')
$repoRoot = Split-Path -Parent $PSScriptRoot
$Root = Get-Fb2kTestRoot $Root $repoRoot

$log = { param([string]$text) Write-Host "fb2k-compare: $text" }

function Finish([bool]$ok, [string]$text) {
    & $log $text
    if (-not $NoTone) {
        try { if ($ok) { [console]::Beep(880, 250) } else { [console]::Beep(220, 600) } }
        catch { & $log "(tone unavailable: $($_.Exception.Message))" }
    }
    if ($ok) { exit 0 } else { exit 1 }
}

# KeyFinder::key_t order: A, Bb, B, C, ... each major then minor; 24 = silence.
$Tonics = @('A', 'Bb', 'B', 'C', 'Db', 'D', 'Eb', 'E', 'F', 'Gb', 'G', 'Ab')
function Get-KeyName([int]$key) {
    if ($key -eq -1) { return '(over the memory cap)' }
    if ($key -eq -2) { return '(channel count changed)' }
    if ($key -lt 0) { return '(not analysed)' }
    if ($key -ge 24) { return 'silence' }
    return $Tonics[[math]::Floor($key / 2)] + $(if ($key % 2) { 'm' } else { '' })
}

function ConvertFrom-Hex([string]$hex) {
    if (-not $hex) { return '' }
    return [Text.Encoding]::UTF8.GetString([Convert]::FromHexString($hex))
}

# The component writes numbers with "%.6g"; tolerate a decimal comma.
function ConvertTo-Number([string]$text) {
    return [double]::Parse($text.Replace(',', '.'), [Globalization.CultureInfo]::InvariantCulture)
}

$generated = [string]::IsNullOrWhiteSpace($MusicDir)
if ($generated) {
    $MusicDir = Join-Path $Root 'musical-key\compare-audio'
    if (Test-Path $MusicDir) { Remove-Item $MusicDir -Recurse -Force }
    New-Item -ItemType Directory -Path $MusicDir | Out-Null
    # The keys of the unit tests' whole-track baseline; 5 repeats = 30 s,
    # three analysis chunks.
    foreach ($k in @(@(0, $false), @(7, $false), @(3, $false), @(11, $false), @(9, $true), @(6, $true), @(0, $true), @(5, $true))) {
        $name = (Get-KeyName ((($k[0] + 3) % 12) * 2 + [int]$k[1])) + '.wav'
        [FmkCadence]::WriteWav((Join-Path $MusicDir $name), $k[0], $k[1], 5)
    }
    & $log "generated 8 test files of 30 s in $MusicDir"
} elseif (-not (Test-Path -LiteralPath $MusicDir -PathType Container)) {
    Finish $false "FAILED: folder $MusicDir not found."
}

$name = $Target
$install = $null
$failure = $null
try {
    $dll = Get-BuiltComponent $repoRoot $name
    Assert-NoFoobarRunning $name
    $install = Initialize-Fb2kInstall $Root $name $log
    Reset-Fb2kProfile $Root $name
    Install-Fb2kComponent $Root $name $dll
    $environment = @{ FMK_SELFTEST_COMPARE_DIR = (Resolve-Path -LiteralPath $MusicDir).Path }
    if ($MaxWholeMinutes -gt 0) {
        $environment['FMK_SELFTEST_COMPARE_MAX_MINUTES'] = $MaxWholeMinutes.ToString([Globalization.CultureInfo]::InvariantCulture)
    }
    if ($Limit -gt 0) { $environment['FMK_SELFTEST_COMPARE_LIMIT'] = "$Limit" }
    & $log "$name`: comparing in foobar2000 $($Fb2kTargets[$name].Version) (minimised); this can take a while ..."
    $null = Invoke-Fb2kSelfTest -Root $Root -Name $name -Environment $environment -TimeoutSeconds ($TimeoutMinutes * 60) -Log $log
}
catch { $failure = $_.Exception.Message }

# Read the report even after a failure: it is appended per file, so the
# results up to a crash or timeout are still there.
$report = if ($install) { Join-Path $install 'fmk-selftest.txt' } else { $null }
if (-not $report -or -not (Test-Path $report)) { Finish $false "FAILED: $(if ($failure) { $failure } else { 'no report written' })" }

$rows = [Collections.Generic.List[object]]::new()
$errors = [Collections.Generic.List[string]]::new()
$unreadable = [Collections.Generic.List[string]]::new()
$counts = @{}
foreach ($line in Get-Content $report -Encoding UTF8) {
    if ($line -match '^compare=(.*)$') {
        $f = $Matches[1] -split '\|'
        $rows.Add([pscustomobject]@{
            Path = ConvertFrom-Hex $f[0]; Whole = [int]$f[1]; Chunked = [int]$f[2]
            WholeMargin = ConvertTo-Number $f[3]; ChunkedMargin = ConvertTo-Number $f[4]
            Distance = ConvertTo-Number $f[5]; Seconds = ConvertTo-Number $f[6]
        })
    } elseif ($line -match '^compare_unreadable=([^|]*)\|(.*)$') {
        $unreadable.Add("$(ConvertFrom-Hex $Matches[1]) (Windows error $($Matches[2]))")
    } elseif ($line -match '^compare_error=([^|]*)\|(.*)$') {
        $errors.Add("$(ConvertFrom-Hex $Matches[1]): $(ConvertFrom-Hex $Matches[2])")
    } elseif ($line -match '^(compare_\w+)=(.*)$') {
        $counts[$Matches[1]] = $Matches[2]
    }
}

$tsv = Join-Path $Root 'musical-key\compare-results.tsv'
# Invariant numbers in the file, whatever the system's decimal separator.
$rows | ForEach-Object {
    [string]::Format([Globalization.CultureInfo]::InvariantCulture, "{0}`t{1}`t{2}`t{3}`t{4}`t{5}`t{6}", $_.Path, (Get-KeyName $_.Whole), (Get-KeyName $_.Chunked), $_.WholeMargin, $_.ChunkedMargin, $_.Distance, $_.Seconds)
} | Set-Content -LiteralPath $tsv -Encoding UTF8

$compared = @($rows | Where-Object { $_.Whole -ge 0 })
$differ   = @($compared | Where-Object { $_.Whole -ne $_.Chunked })
$tooLong  = @($rows | Where-Object { $_.Whole -eq -1 }).Count
$changed  = @($rows | Where-Object { $_.Whole -eq -2 }).Count
& $log "$($rows.Count) files analysed, $($errors.Count) failed to decode or analyse, $($counts['compare_unsupported']) files are not audio."
if ([int]$counts['compare_cloud_only'] -gt 0) { & $log "$($counts['compare_cloud_only']) files left out because they are only in the cloud (reading them would download them)." }
if ([int]$counts['compare_links'] -gt 0) { & $log "$($counts['compare_links']) symbolic links or junctions not followed." }
& $log "$($compared.Count) compared both ways: $($compared.Count - $differ.Count) same key, $($differ.Count) different key."
if ($tooLong -gt 0) { & $log "$tooLong too long for the whole-track memory cap got only the chunked analysis." }
if ($changed -gt 0) { & $log "$changed changed channel count mid-track and got only the chunked analysis (the whole-track path would misread them)." }
if ($unreadable.Count -gt 0) {
    & $log "WARNING: $($unreadable.Count) folders could not be read, so their files were left out:"
    $unreadable | ForEach-Object { & $log "  $_" }
}
if ($compared.Count -gt 0) {
    $d = @($compared | ForEach-Object { $_.Distance } | Sort-Object)
    $m = @($compared | ForEach-Object { $_.WholeMargin } | Sort-Object)
    & $log ("chroma distance: median {0:0.#####}, largest {1:0.#####}." -f $d[[math]::Floor($d.Count / 2)], $d[-1])
    & $log ("whole-track margin over the runner-up key: median {0:0.#####}, smallest {1:0.#####}." -f $m[[math]::Floor($m.Count / 2)], $m[0])
}
foreach ($r in $differ) {
    & $log ("differs: {0}: whole {1} (margin {2:0.#####}), chunked {3} (margin {4:0.#####}), distance {5:0.#####}." -f $r.Path, (Get-KeyName $r.Whole), $r.WholeMargin, (Get-KeyName $r.Chunked), $r.ChunkedMargin, $r.Distance)
}
foreach ($e in $errors) { & $log "error: $e" }
& $log "full results: $tsv"

if ($failure) { Finish $false "FAILED: $failure" }
if ($counts['compare_complete'] -ne '1') { Finish $false "FAILED: the comparison did not complete ($(ConvertFrom-Hex $counts['compare_failure']))." }
if ($generated) {
    if ($differ.Count -gt 0 -or $errors.Count -gt 0 -or $compared.Count -ne 8) { Finish $false 'FAILED: the generated cadences must give 8 equal keys without errors.' }
    $wrong = @($compared | Where-Object { ((Get-KeyName $_.Whole) + '.wav') -ne $_.Path })
    if ($wrong.Count -gt 0) { Finish $false "FAILED: wrong key for $(($wrong | ForEach-Object { $_.Path }) -join ', ')." }
    Finish $true 'PASSED: all 8 generated cadences give their key both whole-track and chunked.'
}
# Nothing analysed means the folder held no audio this tool could reach;
# reporting that as done would hide it.
if ($rows.Count -eq 0) { Finish $false 'FAILED: no file in the folder was analysed.' }
if ($unreadable.Count -gt 0) { Finish $true "COMPLETED WITH WARNINGS: $($unreadable.Count) folders could not be read (listed above); see the lines above for any differences." }
Finish $true 'COMPLETED: comparison finished; see the lines above for any differences.'
