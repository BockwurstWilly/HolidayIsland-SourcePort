# Laedt die Bibliotheken nach third_party\ und prueft ihre SHA-256-Summe.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$deps = @(
    @{ Name = 'SDL3-3.4.20'
       Url  = 'https://github.com/libsdl-org/SDL/releases/download/release-3.4.20/SDL3-devel-3.4.20-VC.zip'
       Sha  = '1ec3009655ee37b1f73e52b3b120acc5afd8abaf9532f3303b1bf1dfe91b5969' }
)
$tp = Join-Path $root 'third_party'; $dl = Join-Path $tp '_dl'
New-Item -ItemType Directory -Force $dl | Out-Null
foreach ($d in $deps) {
    if (Test-Path (Join-Path $tp $d.Name)) { "$($d.Name): vorhanden"; continue }
    $zip = Join-Path $dl ([IO.Path]::GetFileName($d.Url))
    if (-not (Test-Path $zip)) { "Lade $($d.Url)"; Invoke-WebRequest -Uri $d.Url -OutFile $zip -UseBasicParsing }
    $sha = (Get-FileHash $zip -Algorithm SHA256).Hash.ToLower()
    if ($sha -ne $d.Sha) { throw "$($d.Name): SHA-256 stimmt nicht ($sha)" }
    Expand-Archive -Path $zip -DestinationPath $tp -Force
    "$($d.Name): entpackt"
}
