# Shared helpers for the scripts that start throwaway portable foobar2000
# installs (the scripts\fb2k-*.ps1 tests). Dot-source it after
# setting $ErrorActionPreference = 'Stop'.
#
# Never touches the user's real foobar2000: everything happens in
# <fb2k-test>\musical-key\<target>, separate from the installs that the
# foo_codepage_fixer project's tests use in <fb2k-test>\<arch>.

[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)

# Pinned installers: a new foobar2000 release is an explicit change here. The
# 2.26.3 pair matches foo_codepage_fixer/scripts/setup-test-fb2k.ps1, which
# downloads it; the 1.6.20 installer was supplied by the user (official,
# signed, built 2026-10-02). Baseline: a profile with foobar2000's first-run
# setup already done, saved by foo_codepage_fixer's fb2k-save-baseline.ps1;
# without one, the profile is simply deleted and foobar2000 starts as new.
$Fb2kTargets = @{
    'x64'     = @{ Version = '2.26.3'; File = 'foobar2000-x64_v2.26.3.exe'; Platform = 'x64';   Baseline = 'x64-profile-baseline'
                   Sha256 = 'B8A92891013D3AF81EE7B51393E85E963DC099E7E4958F8CF392BFA252425183' }
    'x86'     = @{ Version = '2.26.3'; File = 'foobar2000_v2.26.3.exe';     Platform = 'Win32'; Baseline = 'x86-profile-baseline'
                   Sha256 = '11FE2335AB56967DE9C95C15AFD4C0879A8D4728C5C233DC1C4A58A2AF0FEC70' }
    'x86-1.6' = @{ Version = '1.6.20'; File = 'foobar2000_v1.6.20.exe';     Platform = 'Win32'; Baseline = $null
                   Sha256 = '50A852AB81B5CA2B5BFE961F3F5C67F09F3F7CBB40B822471079FFA80CF70E2E' }
}
$Fb2kExpectedSigner = 'CN=Illustrate Ltd, O=Illustrate Ltd, L=Bury, C=GB'

function Get-Fb2kTestRoot([string]$Root, [string]$RepoRoot) {
    if ([string]::IsNullOrWhiteSpace($Root)) { return Join-Path (Split-Path -Parent $RepoRoot) 'fb2k-test' }
    return $Root
}

function Get-Fb2kInstall([string]$Root, [string]$Name) { return Join-Path $Root "musical-key\$Name" }

function Get-BuiltComponent([string]$RepoRoot, [string]$Name) {
    $dll = Join-Path $RepoRoot "$($Fb2kTargets[$Name].Platform)\Release\foo_musical_key.dll"
    if (-not (Test-Path $dll)) { throw "$Name`: $dll is not built; run scripts\run-tests.ps1 first" }
    return $dll
}

# Refuse while ANY foobar2000 runs, the user's real player included: it is
# not established that foobar2000 keeps separate installs apart when it
# forwards a second launch or /exit to a running instance.
function Assert-NoFoobarRunning([string]$Name) {
    $others = @(Get-Process foobar2000 -ErrorAction SilentlyContinue)
    if ($others.Count -gt 0) {
        $paths = ($others | ForEach-Object { "$($_.Id) $($_.Path)" }) -join '; '
        throw "$Name`: foobar2000 is already running ($paths); close it first, so the test cannot reach it"
    }
}

# Creates the portable install if it is missing: unpacks the pinned installer
# with 7-Zip (never runs it) after checking its SHA-256 and signature.
function Initialize-Fb2kInstall([string]$Root, [string]$Name, [scriptblock]$Log) {
    $t = $Fb2kTargets[$Name]
    $install = Get-Fb2kInstall $Root $Name
    if (Test-Path (Join-Path $install 'foobar2000.exe')) { return $install }

    $path = Join-Path $Root "installers\$($t.File)"
    if (-not (Test-Path $path)) { throw "$Name`: installer $path not found" }
    $hash = (Get-FileHash $path -Algorithm SHA256).Hash
    if ($hash -ne $t.Sha256) { throw "$Name`: $($t.File) SHA-256 $hash does not match the pinned value" }
    $signature = Get-AuthenticodeSignature $path
    if ($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Subject -ne $Fb2kExpectedSigner) {
        throw "$Name`: $($t.File) signature is $($signature.Status), expected valid by '$Fb2kExpectedSigner'"
    }
    $sevenZip = Join-Path $env:ProgramFiles '7-Zip\7z.exe'
    if (-not (Test-Path $sevenZip)) { throw "7-Zip not found at $sevenZip" }
    & $Log "$Name`: creating portable foobar2000 $($t.Version) in $install ..."
    # Unpack beside the target and rename only when complete: an interrupted
    # or failed unpack must not leave a half install that later runs reuse.
    $staging = "$install.partial"
    if (Test-Path $staging) { Remove-Item $staging -Recurse -Force }
    if (Test-Path $install) { Remove-Item $install -Recurse -Force }
    if (Test-Path $install) { throw "$Name`: could not remove the old install $install" }
    & $sevenZip x -y "-o$staging" $path | Out-Null
    if ($LASTEXITCODE -ne 0) {
        Remove-Item $staging -Recurse -Force -ErrorAction SilentlyContinue
        throw "$Name`: 7-Zip failed with exit code $LASTEXITCODE"
    }
    Remove-Item (Join-Path $staging '$PLUGINSDIR') -Recurse -Force -ErrorAction SilentlyContinue
    Remove-Item (Join-Path $staging '$R0') -Force -ErrorAction SilentlyContinue
    # The UPnP output component makes Windows Firewall prompt; tests do not need it.
    Remove-Item (Join-Path $staging 'components\foo_out_upnp.dll') -Force -ErrorAction SilentlyContinue
    New-Item -ItemType File -Path (Join-Path $staging 'portable_mode_enabled') -Force | Out-Null
    if (-not (Test-Path (Join-Path $staging 'foobar2000.exe'))) { throw "$Name`: foobar2000.exe missing after unpacking" }
    Move-Item $staging $install
    return $install
}

# Puts the profile back to the baseline, or deletes it where there is none.
function Reset-Fb2kProfile([string]$Root, [string]$Name) {
    $profileDir = Join-Path (Get-Fb2kInstall $Root $Name) 'profile'
    if (Test-Path $profileDir) { Remove-Item $profileDir -Recurse -Force }
    if (Test-Path $profileDir) { throw "$Name`: could not remove the old profile $profileDir" }
    $baseline = $Fb2kTargets[$Name].Baseline
    if ($baseline) {
        $source = Join-Path $Root $baseline
        if (-not (Test-Path $source)) { throw "$Name`: no baseline profile at $source; foobar2000 would show its first-run dialog" }
        # $profileDir no longer exists, so Copy-Item creates it rather than nesting.
        Copy-Item $source $profileDir -Recurse
    }
}

function Install-Fb2kComponent([string]$Root, [string]$Name, [string]$Dll) {
    Copy-Item $Dll (Join-Path (Get-Fb2kInstall $Root $Name) 'components\foo_musical_key.dll') -Force
}

# Lists the newest crash report of a test install, if foobar2000 wrote one
# after $Since; returns its first lines for an error message.
function Get-Fb2kCrashSummary([string]$Root, [string]$Name, [datetime]$Since) {
    $dir = Join-Path (Get-Fb2kInstall $Root $Name) 'profile\crash reports'
    $report = Get-ChildItem $dir -Filter 'failure_*.txt' -ErrorAction SilentlyContinue |
        Where-Object { $_.LastWriteTime -ge $Since } | Sort-Object LastWriteTime | Select-Object -Last 1
    if (-not $report) { return $null }
    $lines = @(Get-Content $report.FullName -Encoding UTF8 | Where-Object { $_ -match '\S' })
    $symbols = @($lines | Where-Object { $_ -match 'foo_musical_key\+' } | Select-Object -First 3)
    return "crash report $($report.FullName): $($lines[0]) | " + ($symbols -join ' | ')
}

# Stops only the processes a test run started.
function Stop-Fb2kTestProcesses([string]$Root, [object[]]$Processes, [string]$Name, [scriptblock]$Log) {
    foreach ($p in $Processes) {
        if ($p -and -not $p.HasExited) {
            Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
            & $Log "$Name`: killed test process $($p.Id) after the failure."
        }
    }
    # A crash leaves foobar2000's crash dialog running from the same install;
    # it belongs to this test too.
    $install = Get-Fb2kInstall $Root $Name
    Get-Process foobar2000 -ErrorAction SilentlyContinue |
        Where-Object { $_.Path -and $_.Path.StartsWith($install, [StringComparison]::OrdinalIgnoreCase) } |
        ForEach-Object {
            Stop-Process -Id $_.Id -Force -ErrorAction SilentlyContinue
            & $Log "$Name`: closed leftover test foobar2000 $($_.Id) ('$($_.MainWindowTitle)')."
        }
}

# Peak memory of a process that has exited, from its still-open handle:
# GetProcessMemoryInfo keeps the peaks after exit, so they are exact rather
# than sampled while it ran.
if (-not ('FmkMemory' -as [type])) {
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class FmkMemory {
    [StructLayout(LayoutKind.Sequential)]
    struct Counters {
        public uint cb; public uint PageFaultCount;
        public UIntPtr PeakWorkingSetSize, WorkingSetSize, QuotaPeakPagedPoolUsage, QuotaPagedPoolUsage,
                       QuotaPeakNonPagedPoolUsage, QuotaNonPagedPoolUsage, PagefileUsage, PeakPagefileUsage;
    }
    [DllImport("psapi.dll", SetLastError = true)]
    static extern bool GetProcessMemoryInfo(IntPtr process, out Counters counters, uint size);
    // { peak working set, peak private (commit) bytes }
    public static ulong[] Peaks(IntPtr process) {
        Counters c; c.cb = (uint)Marshal.SizeOf(typeof(Counters));
        if (!GetProcessMemoryInfo(process, out c, c.cb)) throw new System.ComponentModel.Win32Exception();
        return new[] { (ulong)c.PeakWorkingSetSize, (ulong)c.PeakPagefileUsage };
    }
}
'@
}

# Runs the component's self-test (src/self_test.cpp): starts foobar2000
# minimised with FMK_SELFTEST_REPORT and $Environment set, waits for the
# component to quit foobar2000, and returns the report as a hashtable.
# -MeasureMemory adds peak_working_set_bytes and peak_private_bytes of the
# whole foobar2000 process.
function Invoke-Fb2kSelfTest {
    param(
        [Parameter(Mandatory)] [string]$Root,
        [Parameter(Mandatory)] [string]$Name,
        [hashtable]$Environment = @{},
        [int]$TimeoutSeconds = 45,
        [switch]$MeasureMemory,
        [Parameter(Mandatory)] [scriptblock]$Log
    )
    $install = Get-Fb2kInstall $Root $Name
    $exe = Join-Path $install 'foobar2000.exe'
    $report = Join-Path $install 'fmk-selftest.txt'
    Remove-Item $report -Force -ErrorAction SilentlyContinue
    $variables = @{ FMK_SELFTEST_REPORT = $report } + $Environment
    $started = Get-Date
    foreach ($key in $variables.Keys) { Set-Item "Env:\$key" $variables[$key] }
    try { $process = Start-Process -FilePath $exe -WorkingDirectory $install -WindowStyle Minimized -PassThru }
    finally { foreach ($key in $variables.Keys) { Remove-Item "Env:\$key" -ErrorAction SilentlyContinue } }
    # Opened now, while the process runs, so the handle outlives its exit.
    $handle = if ($MeasureMemory) { $process.Handle } else { $null }
    try {
        if (-not $process.WaitForExit($TimeoutSeconds * 1000)) {
            $crash = Get-Fb2kCrashSummary $Root $Name $started
            throw "$Name`: foobar2000 did not close within $TimeoutSeconds s" + $(if ($crash) { "; $crash" } else { ' (no crash report)' })
        }
        $crash = Get-Fb2kCrashSummary $Root $Name $started
        if ($crash) { throw "$Name`: foobar2000 crashed; $crash" }
        if (-not (Test-Path $report)) { throw "$Name`: foobar2000 closed (exit code $($process.ExitCode)) without writing $report" }
        $values = @{}
        foreach ($line in Get-Content $report -Encoding UTF8) {
            $key, $value = $line -split '=', 2
            $values[$key] = $value
        }
        if ($values['report_complete'] -ne '1') { throw "$Name`: the self-test report is incomplete" }
        if (Test-Path (Join-Path $install 'profile\running')) { throw "$Name`: foobar2000 closed, but its profile is still marked as running (not a clean exit)" }
        if ($MeasureMemory) {
            $peaks = [FmkMemory]::Peaks($handle)
            $values['peak_working_set_bytes'] = $peaks[0]
            $values['peak_private_bytes'] = $peaks[1]
        }
        return $values
    }
    finally { Stop-Fb2kTestProcesses $Root @($process) $Name $Log }
}

# Test audio: the cadence of tests/synth.h (kept in step by hand; the unit
# tests show that libkeyfinder detects these keys from exactly this signal),
# 16-bit WAV at 44.1 kHz (mono unless channels are given), 6 s per repeat.
# Compiled C#, because a PowerShell loop would take minutes for a few files.
if (-not ('FmkCadence' -as [type])) {
Add-Type -TypeDefinition @'
using System;
using System.IO;
public static class FmkCadence {
    static double Hz(int note) { return 440.0 * Math.Pow(2.0, (note - 69) / 12.0); }
    public static void WriteWav(string path, int tonic, bool minor, int repeats) {
        WriteWav(path, tonic, minor, repeats, 1);
    }
    // Every channel carries the same signal. One repeat is built and written
    // `repeats` times, so a long file (fb2k-memory-test.ps1) is not held in
    // memory.
    public static void WriteWav(string path, int tonic, bool minor, int repeats, int channels) {
        WriteWav(path, tonic, minor, repeats, channels, 44100);
    }
    // Any sample rate, for the memory per worker with hi-res audio
    // (HANDOFF.md 3.16).
    public static void WriteWav(string path, int tonic, bool minor, int repeats, int channels, int rate) {
        const double secondsPerChord = 1.5;
        int[][] chords = minor
            ? new[] { new[]{0,1}, new[]{5,1}, new[]{7,0}, new[]{0,1} }   // {root, minor triad}
            : new[] { new[]{0,0}, new[]{5,0}, new[]{7,0}, new[]{0,0} };
        int chordFrames = (int)(secondsPerChord * rate);
        int fade = rate / 100;
        var pcm = new short[chordFrames * 4];
        int pos = 0;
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
        var block = new byte[pcm.Length * 2 * channels];
        for (int i = 0, b = 0; i < pcm.Length; ++i)
            for (int ch = 0; ch < channels; ++ch) { block[b++] = (byte)pcm[i]; block[b++] = (byte)(pcm[i] >> 8); }
        using (var w = new BinaryWriter(File.Create(path))) {
            int data = checked(block.Length * repeats);
            w.Write(new[]{(byte)'R',(byte)'I',(byte)'F',(byte)'F'}); w.Write(36 + data);
            w.Write(new[]{(byte)'W',(byte)'A',(byte)'V',(byte)'E',(byte)'f',(byte)'m',(byte)'t',(byte)' '});
            w.Write(16); w.Write((short)1); w.Write((short)channels); w.Write(rate); w.Write(rate * 2 * channels); w.Write((short)(2 * channels)); w.Write((short)16);
            w.Write(new[]{(byte)'d',(byte)'a',(byte)'t',(byte)'a'}); w.Write(data);
            for (int r = 0; r < repeats; ++r) w.Write(block);
        }
    }
}
'@
}
