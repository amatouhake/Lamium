param(
    [string]$PackageDirectory = (Join-Path $PSScriptRoot '../bin/Lamium'),
    [string]$OutputDirectory = (Join-Path $PSScriptRoot '../bin/release')
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression
. (Join-Path $PSScriptRoot 'PdbIdentity.ps1')
$projectDirectory = Split-Path $PSScriptRoot -Parent
$package = (Resolve-Path -LiteralPath $PackageDirectory).Path

# The version lives in xmake.lua, lip.toml and the built manifest; the mod
# index reads lip.toml at the tag, so any drift ships a broken listing.
$xmake = Get-Content -LiteralPath (Join-Path $projectDirectory 'xmake.lua') -Raw
$match = [regex]::Match($xmake, 'local\s+lamiumVersion\s*=\s*"([^"]+)"')
if (-not $match.Success) { throw 'lamiumVersion not found in xmake.lua.' }
$version = $match.Groups[1].Value
$lip = (Get-Content -LiteralPath (Join-Path $projectDirectory 'lip.toml') -Raw) -replace "`r`n", "`n"
$manifest = Get-Content -LiteralPath (Join-Path $package 'manifest.json') -Raw | ConvertFrom-Json
$lipVersion = [regex]::Match($lip, '(?m)^version = "([^"]+)"$').Groups[1].Value
if ($lipVersion -ne $version) { throw "lip.toml version $lipVersion differs from xmake.lua $version." }
$serverVersion = [regex]::Match((Get-Content -LiteralPath (Join-Path $projectDirectory 'server/xmake.lua') -Raw), 'local\s+lamiumVersion\s*=\s*"([^"]+)"').Groups[1].Value
if ($serverVersion -ne $version) { throw "server/xmake.lua version $serverVersion differs from xmake.lua $version." }
if ($manifest.version -ne $version) { throw "Built manifest version $($manifest.version) differs from xmake.lua $version." }
if ($env:GITHUB_REF_TYPE -eq 'tag' -and $env:GITHUB_REF_NAME -ne "v$version") {
    throw "Tag $env:GITHUB_REF_NAME does not match version v$version."
}

# The game the gated paths were checked on must be the one the SDK targets
# and the README names (docs/GAME-UPDATES.md playbook): a release with a
# stale verified version would ship with every gated capability turned off.
# The SDK gives only 1.26.51; the README's full version (1.26.51.01) catches
# a different build number. Warned on every build, refused for a tag, since
# mid-update builds legitimately differ.
$sdk = [regex]::Match($xmake, 'add_requires\("levilamina-client-sdk\s+(\d+)\.(\d+)\.\d+"')
$versions = Get-Content -LiteralPath (Join-Path $projectDirectory 'src/client/app/Versions.cpp') -Raw
$verified = [regex]::Match($versions, 'verifiedGame\[4\]\s*=\s*\{\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+)\s*\}')
if (-not $sdk.Success -or -not $verified.Success) { throw 'SDK version or verifiedGame not found.' }
$readme = Get-Content -LiteralPath (Join-Path $projectDirectory 'README.md') -Raw
$supported = [regex]::Match($readme, 'Supported: Minecraft Bedrock (\d+)\.(\d+)\.(\d+)\.(\d+)')
if (-not $supported.Success) { throw 'The supported game version was not found in README.md.' }
$sdkGame = "1.$($sdk.Groups[1].Value).$($sdk.Groups[2].Value)"
$verifiedParts = 1..4 | ForEach-Object { [int]$verified.Groups[$_].Value }
$supportedParts = 1..4 | ForEach-Object { [int]$supported.Groups[$_].Value }
$verifiedGame = $verifiedParts -join '.'
$problems = @()
if ($sdkGame -ne ($verifiedParts[0..2] -join '.')) { $problems += "the SDK targets Minecraft $sdkGame" }
if (($supportedParts -join '.') -ne $verifiedGame) { $problems += "README.md supports $($supported.Value.Split(' ')[-1])" }
if ($problems) {
    $message = "The verified game is $verifiedGame (src/client/app/Versions.cpp) but $($problems -join ' and '); gated capabilities stay vanilla until the GAME-UPDATES.md playbook is done."
    if ($env:GITHUB_REF_TYPE -eq 'tag') { throw $message }
    Write-Warning $message
}

$assetName = "Lamium-$version-client-windows-x64.zip"
# The same files for LeviLauncher's mod import, which lists .mcmod files
# first. lip.toml keeps pointing at the ZIP.
$modName = "Lamium-$version-client-windows-x64.mcmod"
# The symbols are a separate release asset (L-135): installs go without
# them, and the PDB stays available for crash addresses.
$symbolsName = "Lamium-$version-client-windows-x64.pdb.zip"
# lip.toml (format 4) has the default variant and a "client" copy of it, so
# installs made as Lamium#client keep updating; both must stay identical.
if ($lip -notmatch '(?m)^format = 4$' -or $lip -notmatch '(?m)^id = "github\.com/amatouhake/Lamium"$') {
    throw 'lip.toml must be the format 4 manifest of github.com/amatouhake/Lamium.'
}
$sections = [regex]::Matches($lip, '(?m)^\[\[?variants\.([^.\]]+)')
$names = @($sections | ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique)
if (($names -join ',') -ne '"",client') { throw 'lip.toml must have exactly the variants "" and client.' }
function Get-VariantText([string]$name) {
    $quoted = [regex]::Escape($name)
    $blocks = [regex]::Matches($lip, "(?ms)^\[\[?variants\.$quoted(?:\.\w+)?\]\]?\n.*?(?=^\[|\z)")
    ($blocks | ForEach-Object { $_.Value.Trim() -replace "variants\.$quoted", 'variants.X' }) -join "`n"
}
$default = Get-VariantText '""'
if ($default -ne (Get-VariantText 'client')) { throw 'lip.toml variants "" and client must be identical.' }
$expectedUrl = 'https://{{id}}/releases/download/v{{version}}/Lamium-{{version}}-client-windows-x64.zip'
$expectedLines = @(
    '[[variants.X]]', 'side = "client"', 'platform = "win-x64"',
    '[variants.X.deps]', '"github.com/LiteLDev/LeviLamina" = *',
    '[[variants.X.assets]]', 'type = "zip"', "urls = [""$expectedUrl""]",
    'place = [{ src = "Lamium/", dest = "mods/Lamium/" }]')
$lines = @($default -split "`n" | Where-Object { $_ -and $_ -notmatch '^#' })
$shapeMatches = $lines.Count -eq $expectedLines.Count
for ($i = 0; $shapeMatches -and $i -lt $lines.Count; $i++) {
    $shapeMatches = $lines[$i] -like ($expectedLines[$i] -replace '\[', '`[' -replace '\]', '`]')
}
if (-not $shapeMatches) {
    throw "lip.toml variant must be the win-x64 client depending on LeviLamina, with one zip asset $expectedUrl placing Lamium/ into mods/Lamium/."
}

# Built by hand before, archives stored '\' separators; the ZIP format requires '/'.
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null
$output = (Resolve-Path -LiteralPath $OutputDirectory).Path
$archivePath = Join-Path $output $assetName
$modPath = Join-Path $output $modName
# Packs the package's files under $prefix.
function New-PackageArchive([string]$path, [string]$prefix) {
    if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path }
    $stream = [IO.File]::Open($path, [IO.FileMode]::CreateNew)
    try {
        $archive = [IO.Compression.ZipArchive]::new($stream, [IO.Compression.ZipArchiveMode]::Create)
        try {
            foreach ($file in Get-ChildItem -LiteralPath $package -File -Recurse | Sort-Object FullName) {
                if ($file.Extension -ieq '.pdb') { continue }
                $relative = [IO.Path]::GetRelativePath($package, $file.FullName).Replace('\', '/')
                $entry = $archive.CreateEntry("$prefix$relative", [IO.Compression.CompressionLevel]::Optimal)
                $entryStream = $entry.Open()
                try {
                    $source = [IO.File]::OpenRead($file.FullName)
                    try { $source.CopyTo($entryStream) } finally { $source.Dispose() }
                } finally { $entryStream.Dispose() }
            }
        } finally { $archive.Dispose() }
    } finally { $stream.Dispose() }
}
New-PackageArchive $archivePath 'Lamium/'
# A mod's .mcmod has its manifest.json at the root (lip-package(7), "Local paths").
New-PackageArchive $modPath ''

# Checks an archive's entries; returns "name size CRC" without the prefix.
function Get-CheckedEntries([string]$path, [string]$prefix) {
    $asset = Split-Path $path -Leaf
    $read = [IO.Compression.ZipFile]::OpenRead($path)
    try {
        $files = @{}
        foreach ($entry in $read.Entries) {
            $name = $entry.FullName
            if ($name.Contains('\')) { throw "$asset entry uses '\': $name" }
            if (-not $name.StartsWith($prefix)) { throw "$asset entry outside ${prefix}: $name" }
            $files[$name.Substring($prefix.Length)] = "$($entry.Length) $($entry.Crc32)"
        }
    } finally { $read.Dispose() }
    foreach ($name in $files.Keys) {
        if ($name -match '^(config|logs)/') { throw "Runtime state must not be archived in ${asset}: $name" }
        if ($name -match '\.pdb$') { throw "Symbols ship as their own asset, not in ${asset}: $name" }
        # Would make LeviLauncher read the archive as a LIP package, not a mod.
        if ($name -in 'lip.toml', 'tooth.json') { throw "$asset must not hold a package file: $name" }
    }
    foreach ($required in @('Lamium.dll', 'manifest.json', 'COPYING', 'COPYING.LESSER')) {
        if (-not $files.ContainsKey($required)) { throw "$asset is missing $prefix$required" }
    }
    $files.GetEnumerator() | ForEach-Object { "$($_.Key) $($_.Value)" } | Sort-Object
}
$entries = @(Get-CheckedEntries $archivePath 'Lamium/')
$modEntries = @(Get-CheckedEntries $modPath '')
if (($entries -join "`n") -cne ($modEntries -join "`n")) { throw "$modName must hold the same files as $assetName." }

$read = [IO.Compression.ZipFile]::OpenRead($archivePath)
try {
    # The DLL as shipped, to check the symbols against.
    $dllStream = $read.GetEntry('Lamium/Lamium.dll').Open()
    try {
        $buffer = [IO.MemoryStream]::new()
        $dllStream.CopyTo($buffer)
        $shippedDll = $buffer.ToArray()
    } finally { $dllStream.Dispose() }
} finally { $read.Dispose() }
Write-Output "Release archives $assetName and $modName verified ($($entries.Count) entries each, version $version)."

$pdb = Join-Path $package 'Lamium.pdb'
if (-not (Test-Path -LiteralPath $pdb)) { throw 'Lamium.pdb is missing from the package; it is released beside the archive.' }
Assert-PdbMatchesDll $shippedDll $pdb "Release symbols $symbolsName"
# Compressed: the PDB is about ten times the size of its ZIP.
$symbolsPath = Join-Path $output $symbolsName
if (Test-Path -LiteralPath $symbolsPath) { Remove-Item -LiteralPath $symbolsPath }
$stream = [IO.File]::Open($symbolsPath, [IO.FileMode]::CreateNew)
try {
    $archive = [IO.Compression.ZipArchive]::new($stream, [IO.Compression.ZipArchiveMode]::Create)
    try {
        $entryStream = $archive.CreateEntry('Lamium.pdb', [IO.Compression.CompressionLevel]::Optimal).Open()
        try {
            $source = [IO.File]::OpenRead($pdb)
            try { $source.CopyTo($entryStream) } finally { $source.Dispose() }
        } finally { $entryStream.Dispose() }
    } finally { $archive.Dispose() }
} finally { $stream.Dispose() }
Write-Output "Release symbols $symbolsName written."
