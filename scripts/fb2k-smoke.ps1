# Windows PowerShell 5.1 turns a native program's stderr into terminating
# errors under $ErrorActionPreference = 'Stop'; PowerShell 7 does not.
#Requires -Version 7.0
<#
.SYNOPSIS
    Checks that the built component loads in a throwaway portable foobar2000.

.DESCRIPTION
    Never touches the user's real foobar2000 (see fb2k-common.ps1).

    Targets:
      x64      foobar2000 2.26.3, 64-bit  (x64 build of the component)
      x86      foobar2000 2.26.3, 32-bit  (Win32 build)
      x86-1.6  foobar2000 1.6.20, 32-bit only (Win32 build; checks that
               FOOBAR2000_TARGET_VERSION 80 really keeps 1.6 support)

    For each target: creates the portable install if needed, resets its
    profile (baseline for 2.x; deleted for 1.6, which then starts as new and
    may show its first-run window), copies in the built foo_musical_key.dll,
    starts foobar2000 MINIMISED, waits until Windows lists foo_musical_key.dll
    among the process's modules, then quits it with "foobar2000.exe /exit" and
    waits for a clean exit. A crash report written meanwhile fails the run and
    is quoted.

    Refuses to run while any foobar2000 is open, the user's real one included.
    foobar2000 windows appear minimised for a few seconds per target, and a
    screen reader may announce them: tell the user before every run.

    Output is plain line-by-line text; ends with a high tone on success and a
    low tone on failure (-NoTone turns it off).

.EXAMPLE
    pwsh -NoProfile -File scripts\fb2k-smoke.ps1
    pwsh -NoProfile -File scripts\fb2k-smoke.ps1 -Target x86-1.6
#>
param(
    [ValidateSet('x64', 'x86', 'x86-1.6')]
    [string[]]$Target = @('x64', 'x86', 'x86-1.6'),
    [string]$Root = '',
    [int]$TimeoutSeconds = 45,
    [switch]$NoTone
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'fb2k-common.ps1')
$repoRoot = Split-Path -Parent $PSScriptRoot
$Root = Get-Fb2kTestRoot $Root $repoRoot

$log = { param([string]$text) Write-Host "fb2k-smoke: $text" }

function Finish([bool]$ok, [string]$text) {
    & $log $text
    if (-not $NoTone) {
        # Best effort: Beep throws where there is no console or sound device.
        try { if ($ok) { [console]::Beep(880, 250) } else { [console]::Beep(220, 600) } }
        catch { & $log "(tone unavailable: $($_.Exception.Message))" }
    }
    if ($ok) { exit 0 } else { exit 1 }
}

function Test-ComponentLoads([string]$name) {
    $dll = Get-BuiltComponent $repoRoot $name
    Assert-NoFoobarRunning $name
    $install = Initialize-Fb2kInstall $Root $name $log
    Reset-Fb2kProfile $Root $name
    Install-Fb2kComponent $Root $name $dll
    $exe = Join-Path $install 'foobar2000.exe'

    # Also checks the self-test's guard (src/self_test.cpp): a report path
    # outside the install folder must be ignored, so foobar2000 neither quits
    # by itself nor writes the file, even with settings seeding requested.
    $strayReport = Join-Path $Root "musical-key\stray-selftest-$name.txt"
    Remove-Item $strayReport -Force -ErrorAction SilentlyContinue
    & $log "$name`: starting foobar2000 $($Fb2kTargets[$name].Version) minimised ..."
    $started = Get-Date
    $env:FMK_SELFTEST_REPORT = $strayReport
    $env:FMK_SELFTEST_SET_SETTINGS = '1'
    try { $process = Start-Process -FilePath $exe -WorkingDirectory $install -WindowStyle Minimized -PassThru }
    finally { Remove-Item Env:\FMK_SELFTEST_REPORT, Env:\FMK_SELFTEST_SET_SETTINGS -ErrorAction SilentlyContinue }
    $loaded = $false
    $moduleError = $null
    $exitHelper = $null
    $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
    try {
        while ((Get-Date) -lt $deadline -and -not $process.HasExited) {
            # Modules of a 32-bit process are listed fine from 64-bit PowerShell;
            # early in start-up the list can fail transiently, so retry, but keep
            # the last error for the report instead of hiding it.
            $process.Refresh()
            try {
                $loaded = [bool]($process.Modules | Where-Object { $_.ModuleName -ieq 'foo_musical_key.dll' })
                $moduleError = $null
            }
            catch { $moduleError = $_.Exception.Message }
            if ($loaded) { break }
            Start-Sleep -Milliseconds 500
        }
        if ($process.HasExited) { throw "$name`: foobar2000 exited by itself with code $($process.ExitCode) before the component was seen" }
        if ($moduleError) { throw "$name`: could not list foobar2000's modules within $TimeoutSeconds s: $moduleError" }
        if (-not $loaded) { throw "$name`: foo_musical_key.dll was not loaded within $TimeoutSeconds s (load failure or a dialog blocking start-up)" }
        & $log "$name`: foo_musical_key.dll is loaded in foobar2000 (process $($process.Id))."

        & $log "$name`: asking foobar2000 to exit ..."
        # foobar2000 forwards /exit to the running instance. Both waits are
        # bounded, so a dialog or a hung helper cannot stall the script.
        $exitHelper = Start-Process -FilePath $exe -ArgumentList '/exit' -WorkingDirectory $install -WindowStyle Minimized -PassThru
        $helperDone = $exitHelper.WaitForExit($TimeoutSeconds * 1000)
        $mainDone = $helperDone -and $process.WaitForExit($TimeoutSeconds * 1000)
        $crash = Get-Fb2kCrashSummary $Root $name $started
        if ($crash) { throw "$name`: foobar2000 crashed; $crash" }
        if (-not $helperDone) { throw "$name`: the '/exit' helper did not return within $TimeoutSeconds s" }
        if (-not $mainDone) { throw "$name`: foobar2000 did not exit within $TimeoutSeconds s after /exit" }
        if (Test-Path (Join-Path $install 'profile\running')) { throw "$name`: foobar2000 exited, but its profile is still marked as running (not a clean exit)" }
        & $log "$name`: foobar2000 exited cleanly."
        if (Test-Path $strayReport) { throw "$name`: the self-test acted on a report path outside the install folder ($strayReport); its guard does not work" }
        & $log "$name`: the self-test ignored a report path outside the install folder."
    }
    finally { Stop-Fb2kTestProcesses $Root @($process, $exitHelper) $name $log }
}

foreach ($name in $Target) {
    try { Test-ComponentLoads $name }
    catch { Finish $false "FAILED: $($_.Exception.Message)" }
}
Finish $true "PASSED: the component loads and foobar2000 exits cleanly ($($Target -join ', '))."
