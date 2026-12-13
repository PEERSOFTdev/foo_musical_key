# Windows PowerShell 5.1 turns a native program's stderr into terminating
# errors under $ErrorActionPreference = 'Stop'; PowerShell 7 does not.
#Requires -Version 7.0
<#
.SYNOPSIS
    Checks that the built component loads in a throwaway portable foobar2000.

.DESCRIPTION
    Never touches the user's real foobar2000. Works only in
    <fb2k-test>\musical-key\<arch>, separate from the installs that the
    foo_codepage_fixer project's tests use in <fb2k-test>\<arch>.

    For each architecture:
      1. Creates the portable install on first use: unpacks the pinned
         foobar2000 installer from <fb2k-test>\installers with 7-Zip (the
         installer is never run), after checking its SHA-256 and Authenticode
         signature, removes the UPnP output component (it makes Windows
         Firewall prompt) and marks the folder portable.
      2. Restores the profile from <fb2k-test>\<arch>-profile-baseline, which
         has foobar2000's first-run setup already done; without it a
         first-run dialog would block the test.
      3. Copies the built foo_musical_key.dll into the install's components.
      4. Starts foobar2000 MINIMISED, waits until Windows lists
         foo_musical_key.dll among the process's modules, then asks foobar2000
         to quit with "foobar2000.exe /exit" and waits for a clean exit.

    A foobar2000 window appears minimised for a few seconds per architecture,
    and a screen reader may announce it: tell the user before every run.

    Output is plain line-by-line text; ends with a high tone on success and a
    low tone on failure (-NoTone turns it off).

.EXAMPLE
    pwsh -NoProfile -File scripts\fb2k-smoke.ps1
    pwsh -NoProfile -File scripts\fb2k-smoke.ps1 -Arch x64
#>
param(
    [ValidateSet('x64', 'x86')]
    [string[]]$Arch = @('x64', 'x86'),
    [string]$Root = '',
    [int]$TimeoutSeconds = 45,
    [switch]$NoTone
)

$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)

# Pinned like foo_codepage_fixer/scripts/setup-test-fb2k.ps1, so both projects
# test against the same foobar2000; a new release is an explicit change here.
$Fb2kVersion = '2.26.3'
$Installers = @{
    x64 = @{ File = "foobar2000-x64_v$Fb2kVersion.exe"; Sha256 = 'B8A92891013D3AF81EE7B51393E85E963DC099E7E4958F8CF392BFA252425183' }
    x86 = @{ File = "foobar2000_v$Fb2kVersion.exe";     Sha256 = '11FE2335AB56967DE9C95C15AFD4C0879A8D4728C5C233DC1C4A58A2AF0FEC70' }
}
$ExpectedSigner = 'CN=Illustrate Ltd, O=Illustrate Ltd, L=Bury, C=GB'

$repoRoot = Split-Path -Parent $PSScriptRoot
if ([string]::IsNullOrWhiteSpace($Root)) { $Root = Join-Path (Split-Path -Parent $repoRoot) 'fb2k-test' }

function Write-Step([string]$text) { Write-Host "fb2k-smoke: $text" }

function Finish([bool]$ok, [string]$text) {
    Write-Step $text
    if (-not $NoTone) {
        # Best effort: Beep throws where there is no console or sound device.
        try { if ($ok) { [console]::Beep(880, 250) } else { [console]::Beep(220, 600) } }
        catch { Write-Step "(tone unavailable: $($_.Exception.Message))" }
    }
    if ($ok) { exit 0 } else { exit 1 }
}

function New-TestInstall([string]$arch, [string]$install) {
    $installer = $Installers[$arch]
    $path = Join-Path $Root "installers\$($installer.File)"
    if (-not (Test-Path $path)) {
        throw "$arch`: installer $path not found; foo_codepage_fixer's scripts\setup-test-fb2k.ps1 downloads it"
    }
    $hash = (Get-FileHash $path -Algorithm SHA256).Hash
    if ($hash -ne $installer.Sha256) { throw "$arch`: $($installer.File) SHA-256 $hash does not match the pinned value" }
    $signature = Get-AuthenticodeSignature $path
    if ($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Subject -ne $ExpectedSigner) {
        throw "$arch`: $($installer.File) signature is $($signature.Status), expected valid by '$ExpectedSigner'"
    }
    $sevenZip = Join-Path $env:ProgramFiles '7-Zip\7z.exe'
    if (-not (Test-Path $sevenZip)) { throw "7-Zip not found at $sevenZip" }
    Write-Step "$arch`: creating portable foobar2000 $Fb2kVersion in $install ..."
    # Unpack beside the target and rename only when complete: an interrupted
    # or failed unpack must not leave a half install that later runs reuse.
    $staging = "$install.partial"
    if (Test-Path $staging) { Remove-Item $staging -Recurse -Force }
    if (Test-Path $install) { Remove-Item $install -Recurse -Force }
    & $sevenZip x -y "-o$staging" $path | Out-Null
    if ($LASTEXITCODE -ne 0) {
        Remove-Item $staging -Recurse -Force -ErrorAction SilentlyContinue
        throw "$arch`: 7-Zip failed with exit code $LASTEXITCODE"
    }
    Remove-Item (Join-Path $staging '$PLUGINSDIR') -Recurse -Force -ErrorAction SilentlyContinue
    Remove-Item (Join-Path $staging '$R0') -Force -ErrorAction SilentlyContinue
    Remove-Item (Join-Path $staging 'components\foo_out_upnp.dll') -Force -ErrorAction SilentlyContinue
    New-Item -ItemType File -Path (Join-Path $staging 'portable_mode_enabled') -Force | Out-Null
    if (-not (Test-Path (Join-Path $staging 'foobar2000.exe'))) { throw "$arch`: foobar2000.exe missing after unpacking" }
    Move-Item $staging $install
}

function Test-ComponentLoads([string]$arch) {
    $install = Join-Path $Root "musical-key\$arch"
    $exe = Join-Path $install 'foobar2000.exe'
    if (-not (Test-Path $exe)) { New-TestInstall $arch $install }

    $platformDir = if ($arch -eq 'x86') { 'Win32' } else { 'x64' }
    $dll = Join-Path $repoRoot "$platformDir\Release\foo_musical_key.dll"
    if (-not (Test-Path $dll)) { throw "$arch`: $dll is not built; run scripts\run-tests.ps1 -Platform $arch first" }

    # Refuse while ANY foobar2000 runs, the user's real player included: it is
    # not established that foobar2000 keeps separate installs apart when it
    # forwards a second launch or /exit to a running instance.
    $others = @(Get-Process foobar2000 -ErrorAction SilentlyContinue)
    if ($others.Count -gt 0) {
        $paths = ($others | ForEach-Object { "$($_.Id) $($_.Path)" }) -join '; '
        throw "$arch`: foobar2000 is already running ($paths); close it first, so the test cannot reach it"
    }

    $baseline = Join-Path $Root "$arch-profile-baseline"
    if (-not (Test-Path $baseline)) { throw "$arch`: no baseline profile at $baseline; foobar2000 would show its first-run dialog" }
    $profileDir = Join-Path $install 'profile'
    if (Test-Path $profileDir) { Remove-Item $profileDir -Recurse -Force }
    # Copy-Item into an existing folder would nest the baseline inside it.
    if (Test-Path $profileDir) { throw "$arch`: could not remove the old profile $profileDir" }
    Copy-Item $baseline $profileDir -Recurse
    Copy-Item $dll (Join-Path $install 'components\foo_musical_key.dll') -Force

    Write-Step "$arch`: starting foobar2000 minimised ..."
    $process = Start-Process -FilePath $exe -WorkingDirectory $install -WindowStyle Minimized -PassThru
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
        if ($process.HasExited) { throw "$arch`: foobar2000 exited by itself with code $($process.ExitCode) before the component was seen" }
        if ($moduleError) { throw "$arch`: could not list foobar2000's modules within $TimeoutSeconds s: $moduleError" }
        if (-not $loaded) { throw "$arch`: foo_musical_key.dll was not loaded within $TimeoutSeconds s (load failure or a dialog blocking start-up)" }
        Write-Step "$arch`: foo_musical_key.dll is loaded in foobar2000 (process $($process.Id))."

        Write-Step "$arch`: asking foobar2000 to exit ..."
        # foobar2000 forwards /exit to the running instance; a clean exit also
        # removes the profile's "running" marker. Both waits are bounded, so a
        # dialog or a hung helper cannot stall the script.
        $exitHelper = Start-Process -FilePath $exe -ArgumentList '/exit' -WorkingDirectory $install -WindowStyle Minimized -PassThru
        if (-not $exitHelper.WaitForExit($TimeoutSeconds * 1000)) { throw "$arch`: the '/exit' helper did not return within $TimeoutSeconds s" }
        if (-not $process.WaitForExit($TimeoutSeconds * 1000)) { throw "$arch`: foobar2000 did not exit within $TimeoutSeconds s after /exit" }
        if (Test-Path (Join-Path $profileDir 'running')) { throw "$arch`: foobar2000 exited, but its profile is still marked as running (not a clean exit)" }
        Write-Step "$arch`: foobar2000 exited cleanly."
    }
    finally {
        # Only ever the processes this run started.
        foreach ($p in @($process, $exitHelper)) {
            if ($p -and -not $p.HasExited) {
                Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
                Write-Step "$arch`: killed test process $($p.Id) after the failure."
            }
        }
    }
}

foreach ($a in $Arch) {
    try { Test-ComponentLoads $a }
    catch { Finish $false "FAILED: $($_.Exception.Message)" }
}
Finish $true "PASSED: the component loads and foobar2000 exits cleanly ($($Arch -join ', '))."
