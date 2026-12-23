[CmdletBinding()]
param(
    [string]$X64Dll = "",
    [string]$X86Dll = "",
    [string]$OutputDir = "",
    [string]$Version = "",
    [switch]$RequireBothArchitectures
)

$ErrorActionPreference = "Stop"

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path

if ([string]::IsNullOrWhiteSpace($X64Dll)) {
    $X64Dll = Join-Path $repoRoot "x64\\Release\\foo_musical_key.dll"
}
if ([string]::IsNullOrWhiteSpace($X86Dll)) {
    $X86Dll = Join-Path $repoRoot "Win32\\Release\\foo_musical_key.dll"
}
if ([string]::IsNullOrWhiteSpace($OutputDir)) {
    $OutputDir = Join-Path $repoRoot "dist"
}

if ([string]::IsNullOrWhiteSpace($Version)) {
    $versionSource = Get-Content (Join-Path $repoRoot "src\\foo_musical_key.cpp") -Raw
    $match = [regex]::Match($versionSource, 'DECLARE_COMPONENT_VERSION\(\s*"[^"]+"\s*,\s*"([^"]+)"')
    if ($match.Success) {
        $Version = $match.Groups[1].Value
    }
}

$hasX86 = Test-Path $X86Dll
$hasX64 = Test-Path $X64Dll

if (-not $hasX86 -and -not $hasX64) {
    throw "No build outputs found. Expected at least one of:`n  $X86Dll`n  $X64Dll"
}

if ($RequireBothArchitectures -and (-not $hasX86 -or -not $hasX64)) {
    throw "Both x86 and x64 binaries are required for this package."
}

New-Item -ItemType Directory -Path $OutputDir -Force | Out-Null

$stageDir = Join-Path $OutputDir "_stage"
if (Test-Path $stageDir) {
    Remove-Item $stageDir -Recurse -Force
}
New-Item -ItemType Directory -Path $stageDir -Force | Out-Null

if ($hasX86) {
    Copy-Item $X86Dll (Join-Path $stageDir "foo_musical_key.dll")
}

if ($hasX64) {
    $x64Dir = Join-Path $stageDir "x64"
    New-Item -ItemType Directory -Path $x64Dir -Force | Out-Null
    Copy-Item $X64Dll (Join-Path $x64Dir "foo_musical_key.dll")
}

# The GPL requires the licence text to travel with the binaries; LEGAL.md
# names the third-party licences compiled into them. LICENSE gets a .txt
# extension so that Windows opens it with a double-click.
Copy-Item (Join-Path $repoRoot "LICENSE") (Join-Path $stageDir "LICENSE.txt")
Copy-Item (Join-Path $repoRoot "LEGAL.md") (Join-Path $stageDir "LEGAL.md")

$baseName = "foo_musical_key"
if (-not [string]::IsNullOrWhiteSpace($Version)) {
    $baseName = "$baseName-$Version"
}

$zipPath = Join-Path $OutputDir "$baseName.zip"
$packagePath = Join-Path $OutputDir "$baseName.fb2k-component"

Remove-Item $zipPath -Force -ErrorAction SilentlyContinue
Remove-Item $packagePath -Force -ErrorAction SilentlyContinue

Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
$archive = [System.IO.Compression.ZipFile]::Open($zipPath, [System.IO.Compression.ZipArchiveMode]::Create)
try {
    Get-ChildItem $stageDir -Recurse -File | Sort-Object FullName | ForEach-Object {
        $relativePath = $_.FullName.Substring($stageDir.Length + 1).Replace('\', '/')
        [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
            $archive,
            $_.FullName,
            $relativePath,
            [System.IO.Compression.CompressionLevel]::Optimal
        ) | Out-Null
    }
}
finally {
    $archive.Dispose()
}
Move-Item $zipPath $packagePath

Remove-Item $stageDir -Recurse -Force

Write-Host "Created package: $packagePath"
if ($hasX86) { Write-Host "Included: x86" }
if ($hasX64) { Write-Host "Included: x64" }
Write-Host "Included: LICENSE.txt, LEGAL.md"
