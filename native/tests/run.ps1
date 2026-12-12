# Offline host test. Requires a C++17 g++ on PATH. No headset, SDK or ADB required.
$ErrorActionPreference = 'Stop'
$build = Join-Path $PSScriptRoot '.build'
$null = New-Item -ItemType Directory -Force -Path $build
$program = Join-Path $build 'interactions-test.exe'
$src = Join-Path $PSScriptRoot '../src'
& g++ -std=c++17 -Wall -Wextra -Werror "-I$PSScriptRoot" "-I$src" `
    "$src/interactions.cpp" "$PSScriptRoot/interactions_test.cpp" -o $program
if ($LASTEXITCODE -ne 0) { throw "Compilation failed ($LASTEXITCODE)" }
& $program
if ($LASTEXITCODE -ne 0) { throw "Interaction tests failed ($LASTEXITCODE)" }
