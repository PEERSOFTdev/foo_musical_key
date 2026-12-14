#Requires -Version 7.0
<#
.SYNOPSIS
    Writes the release notes of one version from CHANGELOG.md.

.DESCRIPTION
    Takes the "## [<version>]" section of CHANGELOG.md (up to the next "## "
    heading), fails if it is missing or empty, and appends a "Full Changelog"
    link from the previous version's tag. Used by the release workflow (GitHub
    release body) and by scripts\release.ps1 (to show the notes before
    tagging).

.EXAMPLE
    pwsh -NoProfile -File scripts\release-notes.ps1 -Version 1.2.1 -OutFile release-notes.md
#>
param(
    [Parameter(Mandatory)] [string]$Version,
    [string]$OutFile = '',
    [string]$Repository = 'PEERSOFTdev/foo_musical_key'
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
$lines = @(Get-Content (Join-Path $repoRoot 'CHANGELOG.md') -Encoding UTF8)

$headings = @()
for ($i = 0; $i -lt $lines.Count; ++$i) {
    if ($lines[$i] -match '^## \[([^\]]+)\]') { $headings += [pscustomobject]@{ Line = $i; Version = $Matches[1] } }
}
$index = [array]::FindIndex([object[]]$headings, [Predicate[object]] { param($h) $h.Version -eq $Version })
if ($index -lt 0) { throw "CHANGELOG.md has no '## [$Version]' section" }

$start = $headings[$index].Line + 1
$end = if ($index + 1 -lt $headings.Count) { $headings[$index + 1].Line } else { $lines.Count }
# With no line between this heading and the next, $start..($end - 1) would
# count downwards and pick up the headings themselves.
$body = if ($end -gt $start) { ($lines[$start..($end - 1)] -join "`n").Trim() } else { '' }
if (-not $body) { throw "The '## [$Version]' section of CHANGELOG.md is empty" }

# The next heading down is the previous release, unless it is the end.
$previous = $headings | Select-Object -Skip ($index + 1) | Where-Object { $_.Version -ne 'Unreleased' } | Select-Object -First 1
if ($previous -and $Version -ne 'Unreleased') {
    $body += "`n`n**Full Changelog**: https://github.com/$Repository/compare/v$($previous.Version)...v$Version"
}

if ($OutFile) { Set-Content -Path $OutFile -Value $body -Encoding utf8NoBOM }
else { $body }
