$ErrorActionPreference = 'Stop'

$projectRoot = Split-Path -Parent $PSScriptRoot
$buildDirectory = Join-Path $projectRoot 'build-host'
New-Item -ItemType Directory -Force -Path $buildDirectory | Out-Null

$gcc = (Get-Command gcc -ErrorAction Stop).Source
& $gcc -std=c11 -Wall -Wextra -Werror `
    -I (Join-Path $projectRoot 'main/core') `
    (Join-Path $PSScriptRoot 'test_logic.c') `
    (Join-Path $projectRoot 'main/core/light_locator.c') `
    (Join-Path $projectRoot 'main/core/xy_logic.c') `
    -o (Join-Path $buildDirectory 'logic_tests.exe')

if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

& (Join-Path $buildDirectory 'logic_tests.exe')
exit $LASTEXITCODE
