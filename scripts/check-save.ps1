<#
.SYNOPSIS
  Contrôle « sauvegarder puis recharger = identique » sur la dernière partie, dans plusieurs situations où quelque
  chose est en cours au moment de sauvegarder (action, départ au travail, course Cab, livraison, promenade, passager
  déjà monté). Chaque scénario lance AfriLife.exe --controle-sauvegarde (sur une copie de la partie : le fichier du
  joueur n'est jamais réécrit) et compare la sauvegarde ET l'état du jeu en cours avant et après rechargement.
  Rapports et instantanés : build/controles/<scénario>-controle-sauvegarde*.
.EXAMPLE
  ./scripts/check-save.ps1                 # tous les scénarios (environ 10 minutes)
  ./scripts/check-save.ps1 -Only cab       # un seul
#>
param(
    [string] $Config = "debug",
    [string] $Only = ""
)
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
Set-Location $root
$exe = Join-Path $root "build\$Config\bin\AfriLife.exe"
if (-not (Test-Path $exe)) { throw "Compilez d'abord le jeu : ./scripts/build.ps1 -Config $Config" }
# Minutes de jeu avant la sauvegarde (vitesse maximale) : assez peu pour que le trajet soit encore en cours.
$scenarios = [ordered]@{
    "action"        = @("--controle-sauvegarde", "25", "--besoins-bas")      # une action de l'autonomie en cours
    "travail"       = @("--controle-sauvegarde", "4", "--sortie")            # en route vers le taxi du travail
    "travail-monte" = @("--controle-sauvegarde", "75", "--sortie")           # monté dans le taxi du travail
    "cab"           = @("--controle-sauvegarde", "3", "--tukki", "parc")     # course Cab commandée
    "cab-monte"     = @("--controle-sauvegarde", "75", "--tukki", "parc")    # passager monté dans le Cab
    "voiture"       = @("--controle-sauvegarde", "3", "--conduite", "parc")  # en route vers la voiture du foyer
    "voiture-monte" = @("--controle-sauvegarde", "40", "--conduite", "parc") # au volant de la voiture du foyer
    "voiture-garee" = @("--controle-sauvegarde", "5", "--conduite", "parc", "--attendre-trajets") # arrivés : la voiture garée au parc
    "livraison"     = @("--controle-sauvegarde", "2", "--livraison")         # livreur en route
    "promenade"     = @("--controle-sauvegarde", "3", "--promenade", "parc") # à pied vers un lieu
}
$out = Join-Path $root "build\controles"
New-Item -ItemType Directory -Force $out | Out-Null
$failed = 0
foreach ($name in $scenarios.Keys) {
    if ($Only -and $name -ne $Only) { continue }
    Remove-Item (Join-Path $root "controle-sauvegarde*.*") -ErrorAction SilentlyContinue
    $p = Start-Process -FilePath $exe -ArgumentList $scenarios[$name] -WorkingDirectory $root -PassThru
    if (-not $p.WaitForExit(240000)) { $p.Kill(); Write-Host "== $name : délai dépassé"; $failed++; continue }
    $report = Join-Path $root "controle-sauvegarde.txt"
    if (-not (Test-Path $report)) {
        # Arrêt du jeu avant la fin : on garde son journal (sinon écrasé par le scénario suivant).
        $log = Join-Path $root "build\$Config\bin\afrilife.log"
        if (Test-Path $log) { Copy-Item $log (Join-Path $out "$name-echec.log") -Force }
        Write-Host "== $name : pas de rapport (code $($p.ExitCode)), journal : build\controles\$name-echec.log"
        $failed++
        continue
    }
    foreach ($f in Get-ChildItem (Join-Path $root "controle-sauvegarde*.*")) { Move-Item $f.FullName (Join-Path $out "$name-$($f.Name)") -Force }
    $text = Get-Content (Join-Path $out "$name-controle-sauvegarde.txt")
    $ok = ($text | Select-String -Pattern "différence").Count -eq 0
    if (-not $ok) { $failed++ }
    Write-Host ("== {0} : {1}" -f $name, ($(if ($ok) { "identique" } else { "DIFFÉRENCES" })))
    if (-not $ok) { $text | Select-Object -Skip 1 | ForEach-Object { Write-Host "   $_" } }
}
if ($failed -gt 0) { Write-Host "$failed scénario(s) en échec"; exit 1 }
Write-Host "Tous les scénarios reviennent identiques."
