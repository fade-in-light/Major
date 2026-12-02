# Compile ScenoMarketDemo hors de Plugins/, puis restitue le binaire dans le paquet de demonstration.
$ErrorActionPreference = "Stop"

$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$source = Join-Path $PSScriptRoot "ScenoMarketDemo"
$target = Join-Path $root "Plugins/ScenoMarketDemo"
$build = "C:\Program Files\Epic Games\UE_5.5\Engine\Build\BatchFiles\Build.bat"
$project = Join-Path $root "ScenoSuite.uproject"

if (-not (Test-Path $build)) { throw "Build.bat introuvable : $build" }
if (-not (Test-Path $project)) { throw "Projet introuvable : $project" }

if (Test-Path $target) { Remove-Item -Recurse -Force $target }
Copy-Item -Recurse $source $target

try {
    & $build ScenoSuiteEditor Win64 Development "-Project=$project" -WaitMutex -NoHotReloadFromIDE
    if ($LASTEXITCODE -ne 0) { throw "compilation refusee (code $LASTEXITCODE)" }

    $binaries = Join-Path $target "Binaries"
    if (-not (Test-Path (Join-Path $binaries "Win64/UnrealEditor-ScenoMarketDemo.dll"))) {
        throw "binaire attendu absent : $binaries/Win64/UnrealEditor-ScenoMarketDemo.dll"
    }

    $destination = Join-Path $source "Binaries"
    if (Test-Path $destination) { Remove-Item -Recurse -Force $destination }
    Copy-Item -Recurse $binaries $destination
    Write-Host "Binaire copie dans $destination"
}
finally {
    if (Test-Path $target) { Remove-Item -Recurse -Force $target }
}
