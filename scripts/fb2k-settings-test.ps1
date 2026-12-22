# Windows PowerShell 5.1 turns a native program's stderr into terminating
# errors under $ErrorActionPreference = 'Stop'; PowerShell 7 does not.
#Requires -Version 7.0
<#
.SYNOPSIS
    Checks that the component's settings survive a foobar2000 restart, and
    optionally a change of component build, in a throwaway foobar2000.

.DESCRIPTION
    Never touches the user's real foobar2000 (see fb2k-common.ps1).
    Uses the component's self-test (src/self_test.cpp). For each target:
      1. Resets the test install's profile and installs -SeedDll.
      2. Starts foobar2000 minimised with FMK_SELFTEST_SET_SETTINGS=1: the
         component stores fixed non-default settings, reports them and quits
         foobar2000 normally, so they are saved.
      3. Installs -CheckDll and starts foobar2000 again on the same profile
         with only the report requested.
      4. Both reports must show exactly the seeded values.

    With the defaults, seed and check are the current build (settings
    survive a restart). With -SeedDll set to a build that stored settings the
    v1.2.0 way (cfg_var_modern / configStore), the check proves that a newer
    build still reads them (HANDOFF.md 6.5, bead fmk-f4c).

    Refuses to run while any foobar2000 is open. foobar2000 windows appear
    minimised for a few seconds per run: tell the user before every run.
    Output is plain line-by-line text; ends with a tone (-NoTone: none).

.EXAMPLE
    pwsh -NoProfile -File scripts\fb2k-settings-test.ps1
    pwsh -NoProfile -File scripts\fb2k-settings-test.ps1 -Target x64 -SeedDll C:\old\x64\foo_musical_key.dll
#>
param(
    [ValidateSet('x64', 'x86', 'x86-1.6')]
    [string[]]$Target = @('x64', 'x86', 'x86-1.6'),
    [string]$SeedDll = '',
    [string]$CheckDll = '',
    [string]$Root = '',
    [int]$TimeoutSeconds = 45,
    [switch]$NoTone
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'fb2k-common.ps1')
$repoRoot = Split-Path -Parent $PSScriptRoot
$Root = Get-Fb2kTestRoot $Root $repoRoot

$log = { param([string]$text) Write-Host "fb2k-settings: $text" }

function Finish([bool]$ok, [string]$text) {
    & $log $text
    if (-not $NoTone) {
        try { if ($ok) { [console]::Beep(880, 250) } else { [console]::Beep(220, 600) } }
        catch { & $log "(tone unavailable: $($_.Exception.Message))" }
    }
    if ($ok) { exit 0 } else { exit 1 }
}

function ConvertTo-Hex([string]$text) {
    return -join ([Text.Encoding]::UTF8.GetBytes($text) | ForEach-Object { $_.ToString('x2') })
}

# Must match the seed values in src/self_test.cpp.
$codes = @(0..24 | ForEach-Object { "k$_" })
$codes[3] = ''
$codes[24] = [string][char]0x2014   # em dash
$Expected = [ordered]@{
    tag_name_hex     = ConvertTo-Hex ("Selftest Key " + [char]0x00E9)
    notation         = '4'
    skip_existing    = '1'
    auto_write       = '1'
    custom_codes_hex = ConvertTo-Hex ($codes -join "`t")
}
# Builds before the thread-count option came back (v1.2.1 and older) neither
# seed nor report it, so it is checked only when both runs use this build.
if (-not $SeedDll -and -not $CheckDll) { $Expected['analysis_threads'] = '3' }

function Assert-Settings([hashtable]$report, [string]$what) {
    $wrong = @($Expected.Keys | Where-Object { $report[$_] -ne $Expected[$_] } |
        ForEach-Object { "$_ is '$($report[$_])', expected '$($Expected[$_])'" })
    if ($wrong.Count -gt 0) { throw "$what`: " + ($wrong -join '; ') }
}

function Test-SettingsSurvive([string]$name) {
    $seed = if ($SeedDll) { $SeedDll } else { Get-BuiltComponent $repoRoot $name }
    $check = if ($CheckDll) { $CheckDll } else { Get-BuiltComponent $repoRoot $name }
    foreach ($dll in @($seed, $check)) { if (-not (Test-Path $dll)) { throw "$name`: $dll not found" } }

    Assert-NoFoobarRunning $name
    Initialize-Fb2kInstall $Root $name $log | Out-Null
    Reset-Fb2kProfile $Root $name

    Install-Fb2kComponent $Root $name $seed
    & $log "$name`: seeding settings with $seed (foobar2000 $($Fb2kTargets[$name].Version) starts minimised) ..."
    $first = Invoke-Fb2kSelfTest -Root $Root -Name $name -Environment @{ FMK_SELFTEST_SET_SETTINGS = '1' } -TimeoutSeconds $TimeoutSeconds -Log $log
    Assert-Settings $first "$name seed run"
    & $log "$name`: seeded ($($first['fb2k_version']), $($first['arch']))."

    Assert-NoFoobarRunning $name
    Install-Fb2kComponent $Root $name $check
    & $log "$name`: reading settings back with $check ..."
    $second = Invoke-Fb2kSelfTest -Root $Root -Name $name -TimeoutSeconds $TimeoutSeconds -Log $log
    Assert-Settings $second "$name check run"
    & $log "$name`: all settings read back unchanged."
}

foreach ($name in $Target) {
    try { Test-SettingsSurvive $name }
    catch { Finish $false "FAILED: $($_.Exception.Message)" }
}
Finish $true "PASSED: settings survive ($($Target -join ', '))."
