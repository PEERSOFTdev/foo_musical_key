# Windows PowerShell 5.1 turns a native program's stderr into terminating
# errors under $ErrorActionPreference = 'Stop'; PowerShell 7 does not.
#Requires -Version 7.0
<#
.SYNOPSIS
    Measures where the focus lands when the user switches back to foobar2000
    while the manual (piano) dialog is open (bead fmk-vj0, HANDOFF.md 3.12).

.DESCRIPTION
    Never touches the user's real foobar2000 (see fb2k-common.ps1), but it
    DOES move the foreground window and types Alt+Tab on the user's desktop:
    run it only while the user is away, or after warning them, because it
    disturbs a screen reader and anything they type.

    1. Starts a throwaway foobar2000 with FMK_SELFTEST_OPEN_MANUAL_FILE: the
       component's self-test opens the manual dialog as the context menu does.
    2. Opens a small helper window of its own. Then, -Cycles times, for each
       of two ways of switching back:
         alt-tab   dialog in front, then the helper, then the keystrokes
                   Alt+Tab (SendInput),
                   as a user does;
         activate  helper in front, then SwitchToThisWindow on foobar2000's
                   main window, as a taskbar click does;
       it waits briefly and asks Windows which window is in the foreground
       and which window of foobar2000's UI thread has the keyboard focus.
       "ok" means the foreground is the dialog (or inside it); anything else,
       typically the disabled main window, is what NVDA calls "unavailable".
    3. Closes the dialog with WM_CLOSE (= Escape, nothing written) and waits
       for foobar2000 to quit through the self-test.

    Exit code 0 only if every switch reached the dialog. Output is plain
    line-by-line text; ends with a tone (-NoTone: none). Run with pwsh -STA,
    which the helper window needs.

.EXAMPLE
    pwsh -STA -NoProfile -File scripts\fb2k-focus-test.ps1
    pwsh -STA -NoProfile -File scripts\fb2k-focus-test.ps1 -Dll ..\fb2k-test\musical-key\focus-before\x64\foo_musical_key.dll
#>
param(
    [ValidateSet('x64', 'x86', 'x86-1.6')]
    [string]$Target = 'x64',
    [string]$Dll = '',
    [int]$Cycles = 5,
    [string]$Root = '',
    [int]$TimeoutSeconds = 60,
    [switch]$NoTone
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'fb2k-common.ps1')
$repoRoot = Split-Path -Parent $PSScriptRoot
$Root = Get-Fb2kTestRoot $Root $repoRoot

$log = { param([string]$text) Write-Host "fb2k-focus: $text" }

function Finish([bool]$ok, [string]$text) {
    & $log $text
    if (-not $NoTone) {
        try { if ($ok) { [console]::Beep(880, 250) } else { [console]::Beep(220, 600) } }
        catch { & $log "(tone unavailable: $($_.Exception.Message))" }
    }
    if ($ok) { exit 0 } else { exit 1 }
}

if ([Threading.Thread]::CurrentThread.GetApartmentState() -ne 'STA') {
    Finish $false 'FAILED: run this script with pwsh -STA (the helper window needs it).'
}

Add-Type -AssemblyName System.Windows.Forms
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class FmkFocus {
    delegate bool EnumProc(IntPtr hwnd, IntPtr lParam);
    [DllImport("user32.dll")] static extern bool EnumWindows(EnumProc cb, IntPtr lParam);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint pid);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowText(IntPtr hwnd, StringBuilder s, int n);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassName(IntPtr hwnd, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern bool IsWindowEnabled(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern IntPtr GetWindow(IntPtr hwnd, uint cmd);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern void SwitchToThisWindow(IntPtr hwnd, bool altTab);
    [DllImport("user32.dll")] public static extern bool IsChild(IntPtr parent, IntPtr child);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hwnd, uint msg, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
    [StructLayout(LayoutKind.Sequential)] struct RECT { public int l, t, r, b; }
    [StructLayout(LayoutKind.Sequential)] struct GUITHREADINFO {
        public int cbSize; public uint flags; public IntPtr hwndActive, hwndFocus, hwndCapture, hwndMenuOwner, hwndMoveSize, hwndCaret; public RECT rcCaret; }
    [DllImport("user32.dll")] static extern bool GetGUIThreadInfo(uint tid, ref GUITHREADINFO info);

    public static IntPtr FindTopLevel(uint pid, string title) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((h, l) => {
            uint p; GetWindowThreadProcessId(h, out p);
            if (p == pid && IsWindowVisible(h)) {
                var sb = new StringBuilder(256); GetWindowText(h, sb, 256);
                if (sb.ToString() == title) { found = h; return false; }
            }
            return true;
        }, IntPtr.Zero);
        return found;
    }
    public static string Describe(IntPtr h) {
        if (h == IntPtr.Zero) return "(none)";
        var t = new StringBuilder(256); GetWindowText(h, t, 256);
        var c = new StringBuilder(256); GetClassName(h, c, 256);
        return "'" + t + "' [" + c + "]" + (IsWindowEnabled(h) ? "" : " DISABLED");
    }
    public static IntPtr ThreadFocus(uint tid) {
        var i = new GUITHREADINFO(); i.cbSize = Marshal.SizeOf(i);
        return GetGUIThreadInfo(tid, ref i) ? i.hwndFocus : IntPtr.Zero;
    }
    [DllImport("kernel32.dll")] static extern uint GetCurrentThreadId();
    [DllImport("user32.dll")] static extern bool AttachThreadInput(uint attach, uint to, bool on);
    [DllImport("user32.dll")] static extern bool BringWindowToTop(IntPtr hwnd);
    const byte VK_MENU = 0x12, VK_TAB = 0x09; const uint KEYUP = 2;
    // Brings our own helper window to the front without any keystroke:
    // sharing input with the current foreground thread for a moment lifts
    // Windows' foreground lock. (A lone Alt press would do it too, but it
    // would reach the manual dialog and put it into system-menu mode, which
    // would disturb what is measured.)
    public static bool ForceForeground(IntPtr h) {
        uint dummy;
        uint fgThread = GetWindowThreadProcessId(GetForegroundWindow(), out dummy);
        uint me = GetCurrentThreadId();
        bool attached = fgThread != 0 && fgThread != me && AttachThreadInput(me, fgThread, true);
        try { BringWindowToTop(h); return SetForegroundWindow(h); }
        finally { if (attached) AttachThreadInput(me, fgThread, false); }
    }
    public static void AltTab() {
        keybd_event(VK_MENU, 0, 0, UIntPtr.Zero);
        keybd_event(VK_TAB, 0, 0, UIntPtr.Zero); keybd_event(VK_TAB, 0, KEYUP, UIntPtr.Zero);
        keybd_event(VK_MENU, 0, KEYUP, UIntPtr.Zero);
    }
}
'@

function Wait-Pumping([int]$ms) {
    $until = (Get-Date).AddMilliseconds($ms)
    while ((Get-Date) -lt $until) { [System.Windows.Forms.Application]::DoEvents(); Start-Sleep -Milliseconds 20 }
}

# A short silent WAV for the dialog's track; the dialog only writes it on OK,
# and the script always cancels.
function New-SilentWav([string]$path) {
    $rate = 44100; $data = $rate * 2
    $w = [IO.BinaryWriter]::new([IO.File]::Create($path))
    try {
        $w.Write([Text.Encoding]::ASCII.GetBytes('RIFF')); $w.Write([int](36 + $data)); $w.Write([Text.Encoding]::ASCII.GetBytes('WAVEfmt '))
        $w.Write([int]16); $w.Write([int16]1); $w.Write([int16]1); $w.Write([int]$rate); $w.Write([int]($rate * 2)); $w.Write([int16]2); $w.Write([int16]16)
        $w.Write([Text.Encoding]::ASCII.GetBytes('data')); $w.Write([int]$data); $w.Write([byte[]]::new($data))
    }
    finally { $w.Close() }
}

$dllPath = if ($Dll) { (Resolve-Path $Dll).Path } else { Get-BuiltComponent $repoRoot $Target }
Assert-NoFoobarRunning $Target
$install = Initialize-Fb2kInstall $Root $Target $log
Reset-Fb2kProfile $Root $Target
Install-Fb2kComponent $Root $Target $dllPath
$wav = Join-Path $Root 'musical-key\focus-silence.wav'
New-SilentWav $wav
$report = Join-Path $install 'fmk-selftest.txt'
Remove-Item $report -Force -ErrorAction SilentlyContinue

& $log "build under test: $dllPath"
& $log "starting foobar2000 $($Fb2kTargets[$Target].Version) with the manual dialog; this moves windows and types Alt+Tab ..."
$env:FMK_SELFTEST_REPORT = $report
$env:FMK_SELFTEST_OPEN_MANUAL_FILE = $wav
try { $process = Start-Process -FilePath (Join-Path $install 'foobar2000.exe') -WorkingDirectory $install -PassThru }
finally { Remove-Item Env:\FMK_SELFTEST_REPORT, Env:\FMK_SELFTEST_OPEN_MANUAL_FILE -ErrorAction SilentlyContinue }

$helper = $null
$results = @()
try {
    $dialog = [IntPtr]::Zero
    $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
    while ($dialog -eq [IntPtr]::Zero -and (Get-Date) -lt $deadline -and -not $process.HasExited) {
        Start-Sleep -Milliseconds 250
        $dialog = [FmkFocus]::FindTopLevel([uint32]$process.Id, 'Manual Key Detection')
    }
    if ($dialog -eq [IntPtr]::Zero) { throw "the manual dialog did not appear within $TimeoutSeconds s" }
    $main = [FmkFocus]::GetWindow($dialog, 4)   # GW_OWNER
    [uint32]$ownerPid = 0
    $uiThread = [FmkFocus]::GetWindowThreadProcessId($dialog, [ref]$ownerPid)
    & $log "dialog $([FmkFocus]::Describe($dialog)), owner $([FmkFocus]::Describe($main))"

    $helper = [System.Windows.Forms.Form]::new()
    $helper.Text = 'fmk focus test helper'
    $helper.Width = 300; $helper.Height = 120
    $helper.Show()
    Wait-Pumping 500

    foreach ($i in 1..$Cycles) {
        foreach ($method in 'alt-tab', 'activate') {
            # alt-tab: as in real use, the user was in the dialog, switched to
            # another window, and comes back; so the dialog must be the window
            # before the helper, or Alt+Tab would return to whatever was.
            # activate: the main window is activated directly (taskbar click),
            # the situation that used to lose the focus for good.
            if ($method -eq 'alt-tab') {
                [void][FmkFocus]::ForceForeground($dialog)
                Wait-Pumping 400
            }
            [void][FmkFocus]::ForceForeground($helper.Handle)
            Wait-Pumping 400
            $start = [FmkFocus]::GetForegroundWindow()
            if ($start -ne $helper.Handle) { $results += "cycle $i $method`: SKIPPED, helper not in front ($([FmkFocus]::Describe($start)))"; continue }
            if ($method -eq 'alt-tab') { [FmkFocus]::AltTab() } else { [FmkFocus]::SwitchToThisWindow($main, $true) }
            Wait-Pumping 800
            $fg = [FmkFocus]::GetForegroundWindow()
            $focus = [FmkFocus]::ThreadFocus([uint32]$uiThread)
            $ok = ($fg -eq $dialog -or [FmkFocus]::IsChild($dialog, $fg)) -and ($focus -eq $dialog -or [FmkFocus]::IsChild($dialog, $focus))
            $line = "cycle $i $method`: $(if ($ok) { 'ok' } else { 'FOCUS LOST' }); foreground $([FmkFocus]::Describe($fg)); focus $([FmkFocus]::Describe($focus))"
            $results += $line
            & $log $line
        }
    }

    & $log 'closing the dialog (WM_CLOSE, nothing written) ...'
    [void][FmkFocus]::PostMessage($dialog, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
    if (-not $process.WaitForExit($TimeoutSeconds * 1000)) { throw 'foobar2000 did not quit after the dialog was closed' }
    if (-not (Select-String -Path $report -Pattern '^manual_dialog_closed=1' -Quiet)) { throw 'the self-test report does not confirm the dialog closed' }
}
catch { Finish $false "FAILED: $($_.Exception.Message)" }
finally {
    if ($helper) { $helper.Close(); $helper.Dispose() }
    Stop-Fb2kTestProcesses $Root @($process) $Target $log
}

$lost = @($results | Where-Object { $_ -notmatch ': ok;' })
if ($lost.Count -gt 0) { Finish $false "FAILED: $($lost.Count) of $($results.Count) switches did not reach the dialog." }
Finish $true "PASSED: all $($results.Count) switches reached the dialog."
