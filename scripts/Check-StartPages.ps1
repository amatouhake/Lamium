# Keeps the start pages in Japanese and Chinese current with the English
# README (L-451): every version number and every `code` span in the README's
# Status and Install sections and its ERR_LAUNCH_GAME entry appears in each
# page, no page names a version the README does not, and the README links
# each page. A change to those README parts updates the pages in the same
# commit; their prose is checked by people, not by this script.
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$pages = 'README.ja.md', 'README.zh-CN.md', 'README.zh-TW.md'
$readme = Get-Content -LiteralPath (Join-Path $root 'README.md') -Raw -Encoding utf8
$readme = $readme -replace "`r`n", "`n"

$parts = @()
$install = [regex]::Match($readme, '(?ms)^## Status\n.*?(?=^## Features)')
if (-not $install.Success) { throw 'Start pages check: README.md has no "## Status" ... "## Features" span.' }
$parts += $install.Value
$launch = [regex]::Match($readme, '(?ms)^- \*\*The game does not start.*?(?=^- |^\s*$)')
if (-not $launch.Success) { throw 'Start pages check: README.md has no "The game does not start" entry.' }
$parts += $launch.Value
$source = $parts -join "`n"

$versionPattern = '(?<![\w.])\d+\.\d+(?:\.\d+)*(?![\w])'
$versions = @([regex]::Matches($source, $versionPattern) | ForEach-Object { $_.Value.TrimEnd('.') } | Sort-Object -Unique)
$codes = @([regex]::Matches(($source -replace '\s*\n\s*', ' '), '`([^`]+)`') | ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique)

$problems = @()
foreach ($page in $pages) {
    if (-not ($readme.Contains("($page)") -or $readme.Contains("href=`"$page`""))) { $problems += "README.md does not link $page" }
    $path = Join-Path $root $page
    if (-not (Test-Path -LiteralPath $path)) { $problems += "$page is missing"; continue }
    $text = (Get-Content -LiteralPath $path -Raw -Encoding utf8) -replace "`r`n", "`n"
    $pageVersions = @([regex]::Matches($text, $versionPattern) | ForEach-Object { $_.Value.TrimEnd('.') } | Sort-Object -Unique)
    foreach ($v in $versions) { if ($pageVersions -notcontains $v) { $problems += "$page lacks version $v from README.md" } }
    foreach ($v in $pageVersions) { if ($versions -notcontains $v) { $problems += "$page names version $v, which README.md's install text does not" } }
    foreach ($c in $codes) { if (-not $text.Contains("``$c``")) { $problems += "$page lacks ``$c`` from README.md" } }
}
if ($problems) {
    $problems | ForEach-Object { Write-Host "  $_" }
    throw "Start pages check: $($problems.Count) problem(s); update the pages with README.md's install text."
}
Write-Host "Start pages match README.md: $($pages.Count) pages, $($versions.Count) versions, $($codes.Count) code spans."
