# Game reads that do not mean what their name says go through one function,
# so a fix made once holds everywhere (L-446). Each rule names the call, the
# files that may make it and what to call instead.
#   getEyePos(): 0.1 off the player's pick ray on x and z. The player's eye is
#   lamium::playerEye (src/client/app/PlayerEye.h). Mobs read true (trace 2026-12-03),
#   so the Hitboxes eye marker keeps the game's call.
$ErrorActionPreference = 'Stop'
$projectDirectory = Split-Path $PSScriptRoot -Parent
$rules = @(
    @{ Name = 'getEyePos()'; Pattern = 'getEyePos\s*\('; Allowed = @('src/client/app/PlayerEye.h', 'src/client/overlay/WorldOverlay.cpp')
       Instead = 'lamium::playerEye (src/client/app/PlayerEye.h)' }
)
$problems = @()
$files = Get-ChildItem -LiteralPath (Join-Path $projectDirectory 'src') -Recurse -File -Include *.h, *.cpp
foreach ($file in $files) {
    $relative = [IO.Path]::GetRelativePath($projectDirectory, $file.FullName).Replace('\', '/')
    $number = 0
    foreach ($line in Get-Content -LiteralPath $file.FullName) {
        $number++
        $code = $line -replace '//.*$', ''
        foreach ($rule in $rules) {
            if ($code -match $rule.Pattern -and $rule.Allowed -notcontains $relative) {
                $problems += '{0}:{1} calls {2}: use {3}' -f $relative, $number, $rule.Name, $rule.Instead
            }
        }
    }
}
if ($problems) { $problems | ForEach-Object { Write-Host $_ }; throw "Game reads check failed ($($problems.Count))." }
Write-Host "Game reads go through their one function: $($rules.Count) rule(s), $($files.Count) files."
