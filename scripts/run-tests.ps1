# Windows PowerShell 5.1 turns a native program's stderr into terminating
# errors under $ErrorActionPreference = 'Stop'; PowerShell 7 does not.
#Requires -Version 7.0
<#
.SYNOPSIS
    Builds the solution, runs the unit tests and checks the exact test-case count.

.DESCRIPTION
    Output is plain line-by-line text (no progress redraws), because it is read
    aloud by a screen reader. The script ends with a high tone on success and a
    low tone on failure.

    Fails when:
      - the build fails,
      - the component's or the tests' own sources (src\, tests\) produce any
        warning (SDK warnings are counted and reported, but not ours to fix);
        only files compiled in this run can warn, so an incremental build may
        miss warnings in unchanged files: CI always builds from scratch,
        locally use -Rebuild for a complete check,
      - any test fails,
      - the number of test cases differs from $ExpectedTestCases, so a test
        silently dropped from the build cannot go unnoticed.

.EXAMPLE
    pwsh -NoProfile -File scripts\run-tests.ps1
    pwsh -NoProfile -File scripts\run-tests.ps1 -Platform x86
#>
param(
    [ValidateSet('x64', 'x86')]
    [string]$Platform = 'x64',
    [ValidateSet('Release', 'Debug')]
    [string]$Configuration = 'Release',
    [switch]$SkipBuild,
    [switch]$Rebuild,
    [switch]$NoTone
)

# Update together with the tests; the script fails on any other count.
$ExpectedTestCases = 1

$ErrorActionPreference = 'Stop'
# Localised compiler messages (e.g. Czech) are garbled in the legacy console code
# page, and a screen reader would read the garbage aloud.
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
$repoRoot = Split-Path -Parent $PSScriptRoot
$outPlatform = if ($Platform -eq 'x86') { 'Win32' } else { 'x64' }

function Write-Step([string]$text) { Write-Host "run-tests: $text" }

function Finish([bool]$ok, [string]$text) {
    Write-Step $text
    if (-not $NoTone) {
        # Best effort: Beep throws where there is no console or sound device
        # (e.g. a CI runner), and the tone must never change the result.
        try {
            if ($ok) { [console]::Beep(880, 250) } else { [console]::Beep(220, 600) }
        } catch {
            Write-Step "(tone unavailable: $($_.Exception.Message))"
        }
    }
    if ($ok) { exit 0 } else { exit 1 }
}

if (-not $SkipBuild) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path $vswhere)) { Finish $false 'FAILED: vswhere.exe not found; is Visual Studio 2022 installed?' }
    # -products * so that Build Tools-only installations are found too.
    $msbuild = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
    if (-not $msbuild) { Finish $false 'FAILED: MSBuild not found.' }

    $logDir = Join-Path $repoRoot "$outPlatform\$Configuration"
    New-Item -ItemType Directory -Force -Path $logDir | Out-Null
    $warnLog = Join-Path $logDir 'run-tests-warnings.log'

    $target = if ($Rebuild) { 'Rebuild' } else { 'Build' }
    Write-Step "$($target.ToLower())ing $Configuration $Platform ..."
    # The terminal logger redraws lines, which a screen reader re-reads. The
    # environment variable turns it off on MSBuild 17.8+ and is ignored by older
    # versions, which do not know the -tl:off switch and would reject it.
    $env:MSBUILDTERMINALLOGGER = 'off'
    # Console shows errors only; warnings go to a file and are summarised below.
    & $msbuild (Join-Path $repoRoot 'foo_musical_key.sln') `
        "/p:Configuration=$Configuration" "/p:Platform=$Platform" `
        /p:PlatformToolset=v143 /p:VcpkgEnableManifest=true `
        "/t:$target" /m /nologo /v:q /clp:ErrorsOnly `
        "/flp:WarningsOnly;LogFile=$warnLog;Encoding=UTF-8"
    if ($LASTEXITCODE -ne 0) { Finish $false "FAILED: build exited with code $LASTEXITCODE." }
    Write-Step 'build succeeded.'

    # MSBuild repeats a warning per project that includes the header, so count unique lines.
    $warnings = @(Get-Content $warnLog | Where-Object { $_ -match ': warning ' } | Sort-Object -Unique)
    # A warning is ours when any of these holds:
    #  - its file sits directly in a folder named src or tests AND a file of that
    #    name exists in this repository's src\ or tests\ (both are flat);
    #  - its file is one of our own project or solution files, by name, in any
    #    folder (MSB warnings such as MSB4011, with or without a position);
    #  - it is a linker, librarian or compiler command-line warning (no source
    #    file) and MSBuild's trailing [project] is ours.
    # Only the path's tail is compared, never its prefix, so the result does not
    # depend on how MSBuild prints the repository path (subst drive, slashes,
    # 8.3 short names), while vcpkg's own ...\src\ build trees do not match.
    $fileWarning  = '^\s*(\d+>)?(?<path>.+?)(\(\d+(,\d+)?\))?\s*:\s*warning '
    $toolWarning  = '^\s*(\d+>)?(LINK|LIB|cl)\s*:\s*(command line )?warning '
    $ownProjFile  = '^foo_musical_key(_tests)?\.(vcxproj|sln)(\.metaproj)?$'
    $ownProject   = '[\\/](foo_musical_key|foo_musical_key_tests)\.vcxproj\]\s*$'
    $ours = @($warnings | Where-Object {
        $line = $_
        if (($line -match $toolWarning) -and ($line -match $ownProject)) { return $true }
        if ($line -notmatch $fileWarning) { return $false }
        $path = $Matches['path'].Trim() -replace '/', '\'
        $leaf = Split-Path -Leaf $path
        if ($leaf -match $ownProjFile) { return $true }
        # A bare tool name such as "LINK" has no parent, and Split-Path -Leaf
        # would throw on the empty string.
        $parent = Split-Path -Parent $path
        if (-not $parent) { return $false }
        $dir = Split-Path -Leaf $parent
        ($dir -in 'src', 'tests') -and (Test-Path -LiteralPath (Join-Path $repoRoot "$dir\$leaf"))
    })
    Write-Step "warnings: $($ours.Count) in our sources, $($warnings.Count - $ours.Count) in third-party code (full list: $warnLog)."
    if ($ours.Count -gt 0) {
        $ours | ForEach-Object { Write-Host $_ }
        Finish $false 'FAILED: our sources must build without warnings.'
    }
}

$exe = Join-Path $repoRoot "$outPlatform\$Configuration\foo_musical_key_tests.exe"
if (-not (Test-Path $exe)) { Finish $false "FAILED: test program not found at $exe." }

Write-Step 'running tests ...'
# doctest colours its output with escape codes by default; plain text reads better.
$output = & $exe --no-colors=true --no-version=true 2>&1 | ForEach-Object { "$_" }
$testExit = $LASTEXITCODE
$output | ForEach-Object { Write-Host $_ }

$summary = $output | Where-Object { $_ -match 'test cases:\s*(\d+)\s*\|\s*(\d+) passed\s*\|\s*(\d+) failed' } | Select-Object -Last 1
if (-not $summary) { Finish $false 'FAILED: no doctest summary line found in the output.' }
$null = $summary -match 'test cases:\s*(\d+)\s*\|\s*(\d+) passed\s*\|\s*(\d+) failed'
$total = [int]$Matches[1]; $passed = [int]$Matches[2]; $failed = [int]$Matches[3]

if ($testExit -ne 0 -or $failed -gt 0) { Finish $false "FAILED: $failed of $total test cases failed." }
if ($total -ne $ExpectedTestCases) {
    Finish $false "FAILED: expected $ExpectedTestCases test cases but $total ran; update `$ExpectedTestCases if this is intended."
}
Finish $true "PASSED: all $passed of $ExpectedTestCases test cases passed."
