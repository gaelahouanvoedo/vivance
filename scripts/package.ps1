<#
.SYNOPSIS
  Fabrique la version de distribution de Vivance (dossier prêt à jouer + archive ZIP) pour itch.io et Steam.
.DESCRIPTION
  1. compile en release (sauf -SkipBuild) ;
  2. recopie dans build/dist/Vivance ce que le jeu lit au lancement :
       Vivance.exe (= AfriLife.exe) et shaders/ compilés, data/, assets/ (sans assets/source), CREDITS.md ;
  3. écrit version.txt et, sauf -NoZip, build/dist/Vivance-<version>-windows.zip.
  Le jeu trouve son contenu en remontant depuis l'exécutable jusqu'au dossier qui contient data/tuning
  (afl::paths::gameRoot) : l'exécutable est posé à la racine du dossier, à côté de data/ et assets/.
  Les parties et réglages du joueur vont dans Documents/Vivance : rien n'est écrit dans le dossier du jeu,
  sauf le journal afrilife.log.
  Envoi : itch.io -> le ZIP (site) ou le dossier (butler push build/dist/Vivance <compte>/vivance:windows) ;
  Steam -> le dossier build/dist/Vivance comme « content root » du dépôt SteamPipe.
.EXAMPLE
  ./scripts/package.ps1                       # compile, prépare le dossier, fait le ZIP
  ./scripts/package.ps1 -Version 0.1.0
  ./scripts/package.ps1 -SkipBuild -NoZip     # recopie seulement (compilation release déjà faite)
#>
param(
    [string] $Version = (Get-Date -Format "yyyy.MM.dd"),
    [switch] $SkipBuild,
    [switch] $NoZip
)
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
$bin = Join-Path $root "build\release\bin"
$distRoot = Join-Path $root "build\dist"
$dist = Join-Path $distRoot "Vivance"

function Copy-Tree([string] $from, [string] $to, [string[]] $excludeDirs = @()) {
    # robocopy : rapide sur des milliers de fichiers, sans droits administrateur ; /MIR retire ce qui n'existe plus.
    $rcArgs = @($from, $to, "/MIR", "/NFL", "/NDL", "/NJH", "/NJS", "/NP", "/MT:16", "/R:1", "/W:1")
    if ($excludeDirs.Count) { $rcArgs += "/XD"; $rcArgs += $excludeDirs }
    & robocopy @rcArgs | Out-Null
    if ($LASTEXITCODE -ge 8) { throw "copie échouée : $from -> $to (robocopy $LASTEXITCODE)" }
    $global:LASTEXITCODE = 0
}

# 1. Compilation release
if (-not $SkipBuild) {
    & (Join-Path $PSScriptRoot "build.ps1") -Config release
}

# 2. Vérifications : tout ce qu'il faut pour lancer le jeu
$exe = Join-Path $bin "AfriLife.exe"
$required = @(
    @{ Path = $exe;                                   What = "exécutable release (lancer sans -SkipBuild)" },
    @{ Path = (Join-Path $bin "shaders");             What = "shaders compilés" },
    @{ Path = (Join-Path $root "data\tuning");        What = "tuning" },
    @{ Path = (Join-Path $root "assets\cas");         What = "assets/cas (hors du dépôt git : recopier la sauvegarde)" },
    @{ Path = (Join-Path $root "assets\cas\skins");   What = "peaux des personnages" }
)
foreach ($r in $required) {
    if (-not (Test-Path $r.Path)) { throw "manquant : $($r.What) ($($r.Path))" }
}

# 3. Dossier de distribution
Write-Host "Préparation de $dist ..."
New-Item -ItemType Directory -Force $dist | Out-Null
Copy-Item $exe (Join-Path $dist "Vivance.exe") -Force
Copy-Tree (Join-Path $bin "shaders") (Join-Path $dist "shaders")
Copy-Tree (Join-Path $root "data") (Join-Path $dist "data")
Copy-Tree (Join-Path $root "assets") (Join-Path $dist "assets") @((Join-Path $root "assets\source"))
Copy-Item (Join-Path $root "CREDITS.md") (Join-Path $dist "CREDITS.md") -Force
# Restes d'une ancienne distribution (journal d'un essai lancé depuis le dossier)
Remove-Item (Join-Path $dist "afrilife.log") -ErrorAction SilentlyContinue
Set-Content (Join-Path $dist "version.txt") "Vivance $Version`r`n" -Encoding utf8

$size = (Get-ChildItem $dist -Recurse -File | Measure-Object Length -Sum).Sum
Write-Host ("Dossier prêt : {0:N1} Go" -f ($size / 1GB))

# 4. Archive ZIP (tar de Windows : ZIP64, pas de limite de 2 Go)
if (-not $NoZip) {
    $zip = Join-Path $distRoot "Vivance-$Version-windows.zip"
    Remove-Item $zip -ErrorAction SilentlyContinue
    Write-Host "Compression de $zip (plusieurs minutes) ..."
    & tar.exe -a -c -f $zip -C $distRoot "Vivance"
    if ($LASTEXITCODE) { throw "compression échouée" }
    Write-Host ("Archive prête : {0:N1} Go" -f ((Get-Item $zip).Length / 1GB))
}
