<#
.SYNOPSIS
  Compile le moteur et le jeu AfriLife avec la chaîne d'outils portable (sans droits administrateur).
.EXAMPLE
  ./scripts/build.ps1                 # debug
  ./scripts/build.ps1 -Config release -Run
#>
param(
    [ValidateSet("debug", "release", "asan")] [string] $Config = "debug",   # asan : chasse aux erreurs mémoire
    [switch] $Run
)
$ErrorActionPreference = "Stop"
$toolchain = if ($env:AFL_TOOLCHAIN) { $env:AFL_TOOLCHAIN } else { Join-Path $env:USERPROFILE "dev\toolchain" }
$llvm = (Get-ChildItem (Join-Path $toolchain "llvm-mingw") -Directory | Select-Object -First 1).FullName
$cmake = (Get-ChildItem (Join-Path $toolchain "cmake") -Directory | Select-Object -First 1).FullName
$env:PATH = "$llvm\bin;$cmake\bin;$(Join-Path $toolchain 'ninja');$env:PATH"

Push-Location (Split-Path $PSScriptRoot -Parent)
try {
    cmake --preset $Config
    if ($LASTEXITCODE) { throw "configuration CMake échouée" }
    cmake --build --preset $Config
    if ($LASTEXITCODE) { throw "compilation échouée" }
    if ($Run) { & ".\build\$Config\bin\AfriLife.exe" }
} finally {
    Pop-Location
}
