# Runs every check CI runs that needs no build, all of them even when one
# fails, and lists the failures at the end. Run it before each push: most
# red CI runs were a check nobody ran locally (2026-12-09 review).
# The checks that need a build (Check-Package, Check-LoaderImports, the
# generated settings list and mockup data) stay with CI and the build steps.
$ErrorActionPreference = 'Continue'
$checks = 'GameInventory', 'Capabilities', 'Backlog', 'Docs', 'UiTokens', 'Includes',
    'Lifecycle', 'GameReads', 'StartPages', 'Demos', 'TestCalls'
$failed = @()
foreach ($name in $checks) {
    $script = Join-Path $PSScriptRoot "Check-$name.ps1"
    $output = & pwsh -NoProfile -File $script 2>&1
    if ($LASTEXITCODE -eq 0) {
        Write-Host "ok    Check-$name"
    } else {
        Write-Host "FAIL  Check-$name"
        $output | ForEach-Object { Write-Host "      $_" }
        $failed += $name
    }
}
if ($failed.Count) {
    Write-Host "$($failed.Count) of $($checks.Count) checks failed: $($failed -join ', ')"
    exit 1
}
Write-Host "All $($checks.Count) checks passed."
