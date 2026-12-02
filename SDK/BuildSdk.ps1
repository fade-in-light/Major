# BuildSdk.ps1 - assemble le SDK ScenoSuite depuis les sources du depot.
#
# Usage :
#   powershell -NoProfile -ExecutionPolicy Bypass -File SDK/BuildSdk.ps1
#   powershell ... -File SDK/BuildSdk.ps1 -Version 1.0.1 -Archive
#
# Le script est idempotent : Include/ et Docs/ sont regeneres, Samples/ et
# Templates/ sont livres tels quels. Aucune cle privee n'est copiee.

param(
    [string]$Version = "",
    [switch]$Archive
)

$ErrorActionPreference = "Stop"
$Sdk = $PSScriptRoot
$Project = Split-Path $Sdk -Parent

if (-not $Version) {
    $Version = (Get-Content (Join-Path $Sdk "VERSION") -Raw).Trim()
}
if ($Version -notmatch '^\d+\.\d+\.\d+$') {
    throw "Version semantique MAJOR.MINOR.PATCH attendue, recu : $Version"
}

$plugins = @(
    @{ Name = "ScenoCore"; Path = "Plugins/ScenoCore/Source/ScenoCore/Public" },
    @{ Name = "ScenoRender"; Path = "Plugins/ScenoRender/Source/ScenoRender/Public" },
    @{ Name = "ScenoData"; Path = "Plugins/ScenoData/Source/ScenoData/Public" },
    @{ Name = "ScenoMarket"; Path = "Plugins/ScenoMarket/Source/ScenoMarket/Public" }
)

Write-Host "SDK ScenoSuite $Version"

$include = Join-Path $Sdk "Include"
if (Test-Path $include) { Remove-Item $include -Recurse -Force }
New-Item -ItemType Directory -Path $include | Out-Null

foreach ($plugin in $plugins) {
    $source = Join-Path $Project $plugin.Path
    if (-not (Test-Path $source)) {
        throw "En-tetes introuvables : $source"
    }
    $target = Join-Path $include $plugin.Name
    Copy-Item $source $target -Recurse -Force
    $count = (Get-ChildItem $target -Recurse -Filter *.h).Count
    Write-Host ("  Include/{0} : {1} en-tete(s)" -f $plugin.Name, $count)
}

# Reference generee depuis les en-tetes livres (Doxygen absent sur la machine).
$docsApi = Join-Path $Project "Docs/API"
$python = (Get-Command python -ErrorAction SilentlyContinue)
if ($null -eq $python) {
    throw "python introuvable : necessaire pour Tools/generate_reference.py"
}
& python (Join-Path $Project "Tools/generate_reference.py") `
    --include $include --output (Join-Path $docsApi "Reference.md") --version $Version
if ($LASTEXITCODE -ne 0) { throw "generation de Reference.md echouee" }

$docs = Join-Path $Sdk "Docs"
if (Test-Path $docs) { Remove-Item $docs -Recurse -Force }
New-Item -ItemType Directory -Path $docs | Out-Null
Copy-Item $docsApi (Join-Path $docs "API") -Recurse -Force
if (Test-Path (Join-Path $Project "Docs/Doxyfile")) {
    Copy-Item (Join-Path $Project "Docs/Doxyfile") $docs -Force
}

# Lib/ : les modules UE sont compiles depuis les sources ; aucun binaire opaque.
$lib = Join-Path $Sdk "Lib"
New-Item -ItemType Directory -Path $lib -Force | Out-Null
$libReadme = Join-Path $lib "README.md"
if (-not (Test-Path $libReadme)) {
    throw "SDK/Lib/README.md manquant"
}

$manifest = [ordered]@{
    name        = "ScenoSuite SDK"
    version     = $Version
    engine      = "UE 5.5"
    apiVersion  = 1
    builtAtUtc  = (Get-Date).ToUniversalTime().ToString("yyyy-MM-ddTHH:mm:ssZ")
    includeRoot = "Include"
    samples     = @("ScenoSamplePlugin", "ProtocolDriver", "ShaderEffect")
    templates   = @("BlankPlugin")
    headers     = (Get-ChildItem $include -Recurse -Filter *.h).Count
}
$manifest | ConvertTo-Json -Depth 4 | Set-Content (Join-Path $Sdk "sdk.json") -Encoding UTF8

if ($Archive) {
    $dist = Join-Path $Project "dist"
    New-Item -ItemType Directory -Path $dist -Force | Out-Null
    $zip = Join-Path $dist "ScenoSuite-SDK-$Version.zip"
    if (Test-Path $zip) { Remove-Item $zip -Force }
    Compress-Archive -Path (Join-Path $Sdk "*") -DestinationPath $zip -CompressionLevel Optimal
    Write-Host "Archive : $zip"
}

Write-Host ("SDK assemble : {0} en-tetes, docs dans {1}" -f $manifest.headers, $docs)
