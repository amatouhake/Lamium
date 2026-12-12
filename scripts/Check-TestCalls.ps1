# Every test function defined in tests/ runs (L-480): the suites are called
# by hand from main in tests/CameraTests.cpp or from another suite, so a new
# one that nobody calls would compile and never run. A parameterless void or
# int function defined at the start of a line must be called somewhere in
# tests/ (a declaration is not a call).
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$files = Get-ChildItem -LiteralPath (Join-Path $root 'tests') -Filter '*.cpp'
$texts = @{}
foreach ($file in $files) { $texts[$file.Name] = Get-Content -LiteralPath $file.FullName -Raw -Encoding utf8 }
$all = $texts.Values -join "`n"
$problems = @()
$count = 0
foreach ($name in $texts.Keys | Sort-Object) {
    foreach ($match in [regex]::Matches($texts[$name], '(?m)^(?:static\s+)?(?:void|int)\s+(\w+)\s*\(\s*\)\s*(?:try\s*)?\{')) {
        $function = $match.Groups[1].Value
        if ($function -eq 'main') { continue }
        $count++
        $call = "(?<!void )(?<!int )(?<![\w.])$function\s*\(\s*\)(?!\s*(?:try\s*)?\{)"
        if (-not [regex]::IsMatch($all, $call)) { $problems += "tests/$name defines $function(), which nothing calls: call it from main in tests/CameraTests.cpp" }
    }
}
if ($problems.Count) {
    $problems | ForEach-Object { Write-Host $_ }
    exit 1
}
Write-Host "Test calls match: $count test functions, each called."
