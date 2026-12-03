# Ende-zu-Ende-Test des Setups: Installieren in einen Testordner, Dateien/Registry/Verknuepfungen pruefen,
# Starter aus der Installation rendern, Update behaelt eine geaenderte Einstellung, Deinstallieren hinterlaesst
# nichts (Ordner, Registry, Startmenue). Desktop wird nicht angefasst (/nodesktop).
# Spieldaten: kopiert aus $env:HOLIDAY_DIR (sonst D:\HOLIDAY, wird nur gelesen) nach <Ordner>\Spiel; ein eigener
# Spielstand dort ueberlebt das Update und wird beim Deinstallieren nach /savesto gesichert, dann ist alles weg.
# Aufruf: powershell -ExecutionPolicy Bypass -File setup\e2e.ps1
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$setup = Join-Path $root 'out\HolidayPort_Setup.exe'
if (-not (Test-Path $setup)) { throw 'out\HolidayPort_Setup.exe fehlt: zuerst setup\build.ps1' }
$key = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\HolidayIslandPort'
if (Test-Path $key) { throw 'Holiday Island Port ist schon installiert - Test abgebrochen, um nichts zu ueberschreiben' }
$dir = Join-Path $env:TEMP ('HolidayPort_e2e_' + [guid]::NewGuid().ToString('N').Substring(0, 8))
$startMenu = Join-Path ([Environment]::GetFolderPath('Programs')) 'Holiday Island Port'
$fail = 0
$game = if ($env:HOLIDAY_DIR) { $env:HOLIDAY_DIR } else { 'D:\HOLIDAY' }
if (-not (Test-Path "$game\DATA\HAUSDATA.DAT")) { throw "kein Spiel in $game (HOLIDAY_DIR setzen)" }
$saves = Join-Path $env:TEMP ('HolidayPort_e2e_saves_' + [guid]::NewGuid().ToString('N').Substring(0, 8))
$gameDirs = 'DATA','GRAFIK','TEXTE','MAPS','SZENARIO','FILMHI','FILMLO','MUSIK','SOUND','SOUNDLO','SPRADEU1','SPRADEU2','SPRADEU3','UPGRADE'
function Check([bool]$ok, [string]$what) { if ($ok) { Write-Host "  OK    $what" } else { Write-Host "  FEHLER $what"; $script:fail++ } }
function RunSetup([string]$a) {
    $p = Start-Process $setup -ArgumentList $a -Wait -PassThru
    return $p.ExitCode
}
try {
    Write-Host "== Installieren nach $dir"
    Check ((RunSetup "/install /silent /nodesktop /dir=`"$dir`" /source=`"$game`"") -eq 0) 'Setup /install beendet mit 0'
    foreach ($f in 'holiday_port.exe', 'SDL3.dll', 'HolidayLauncher.exe', 'uninstall.exe', 'install.lst', 'Liesmich - Readme.txt',
                   'Lizenzen - Licenses\THIRD-PARTY.txt', 'Lizenzen - Licenses\SDL3-LICENSE.txt', 'Lizenzen - Licenses\HolidayIslandPort-License.txt') {
        Check (Test-Path (Join-Path $dir $f)) "Datei $f"
    }
    Check ((Get-FileHash "$dir\holiday_port.exe").Hash -eq (Get-FileHash "$root\bin\holiday_port.exe").Hash) 'holiday_port.exe gleich bin\'
    Check (Test-Path $key) 'Apps-&-Features-Eintrag'
    Check ((Get-ItemProperty $key).InstallLocation -eq $dir) 'InstallLocation'
    Check ((Get-ChildItem $startMenu -Filter *.lnk -ErrorAction SilentlyContinue).Count -eq 2) 'zwei Startmenue-Verknuepfungen'

    Write-Host '== Spieldaten'
    $src = $gameDirs | % { Join-Path $game $_ } | ? { Test-Path $_ } | % { Get-ChildItem $_ -Recurse -File }
    $dst = Get-ChildItem "$dir\Spiel" -Recurse -File
    Check ($dst.Count -eq $src.Count -and $src.Count -gt 100) "Spiel: $($dst.Count) von $($src.Count) Dateien"
    Check ((($dst | Measure-Object Length -Sum).Sum) -eq (($src | Measure-Object Length -Sum).Sum)) 'Spiel: gleiche Groesse'
    Check (@($dst | ? IsReadOnly).Count -eq 0) 'Spiel: nichts schreibgeschuetzt'
    Check ((Get-Content "$dir\holiday_port.ini" -Raw) -match [regex]::Escape("data_dir=$dir\Spiel")) 'data_dir zeigt auf Spiel'
    Check ((Get-Content "$dir\install.lst") -contains 'data:Spiel') 'install.lst nennt Spiel'
    Check ((Get-ItemProperty $key).EstimatedSize -gt 100000) 'Groesse in Apps & Features mit Spieldaten'
    $shot = Join-Path $env:TEMP 'HolidayPort_e2e_shot.bmp'
    $p = Start-Process "$dir\holiday_port.exe" -ArgumentList '--map','MAPS\TUTORIAL.MAP','--no-sound','--screenshot',"`"$shot`"" -WorkingDirectory $dir -Wait -PassThru
    Check ($p.ExitCode -eq 0 -and (Test-Path $shot)) 'Port spielt aus Spiel (Tutorial-Bild)'
    if (Test-Path $shot) { Remove-Item $shot }
    $mapsDir = (Get-ChildItem "$dir\Spiel" -Directory | ? { $_.Name -eq 'MAPS' }).FullName
    [IO.File]::WriteAllBytes("$mapsDir\E2E.map", [byte[]](1..100))
    $mapCount = @(Get-ChildItem $mapsDir -Filter *.map | ? { $_.Name -ne 'TUTORIAL.MAP' }).Count

    Write-Host '== Starter aus der Installation'
    $snap = Join-Path $dir 'snap'
    Start-Process "$dir\HolidayLauncher.exe" -ArgumentList "/snapshot=`"$snap`"" -Wait
    Check ((Get-ChildItem $snap -Filter *.png).Count -eq 4) 'vier Seiten gerendert'
    Remove-Item $snap -Recurse -Force

    Write-Host '== Update behaelt Einstellungen'
    "[port]`r`ndata_dir=C:\HOLIDAY`r`nscale=2`r`n" | Set-Content "$dir\holiday_port.ini" -Encoding ASCII
    # a save the player deleted must not come back with the update, and the update adds no saves of a found installation
    $gone = Get-ChildItem $mapsDir -Filter *.map | ? { $_.Name -notin 'TUTORIAL.MAP', 'E2E.map' } | Select-Object -First 1
    if ($gone) { Remove-Item $gone.FullName -Force; $mapCount-- }
    Check ((RunSetup "/install /silent /nodesktop /dir=`"$dir`"") -eq 0) 'Setup erneut /install'
    Check (@(Get-ChildItem $mapsDir -Filter *.map | ? { $_.Name -ne 'TUTORIAL.MAP' }).Count -eq $mapCount) "Update ergaenzt keine Spielstaende ($mapCount)"
    Check ((Get-Content "$dir\holiday_port.ini" -Raw) -match 'scale=2') 'holiday_port.ini: Einstellung behalten'
    Check ((Get-Content "$dir\holiday_port.ini" -Raw) -match [regex]::Escape("data_dir=$dir\Spiel")) 'holiday_port.ini: data_dir wieder Spiel'
    Check ((Get-Item "$mapsDir\E2E.map").Length -eq 100) 'eigener Spielstand nach Update unveraendert'

    Write-Host '== Deinstallieren (aus dem Programmordner, wie aus Apps & Features)'
    $code = (Start-Process "$dir\uninstall.exe" -ArgumentList "/uninstall /silent /savesto=`"$saves`"" -Wait -PassThru).ExitCode
    Check ($code -eq 0) 'uninstall.exe /uninstall beendet mit 0'
    # uninstall.exe uebergibt an eine Kopie in %TEMP% und endet sofort; die Kopie loescht sich danach selbst
    for ($i = 0; $i -lt 240 -and ((Test-Path $dir) -or (Test-Path (Join-Path $env:TEMP 'HolidayPort_Uninstall.exe'))); $i++) { Start-Sleep -Milliseconds 250 }
    Check ((Get-Content (Join-Path $env:TEMP 'HolidayPort_Setup.log') -Raw) -notmatch 'FEHLER') 'Protokoll ohne Fehler'
    Check (-not (Test-Path $dir)) 'Programmordner samt Spieldaten entfernt'
    Check (@(Get-ChildItem $saves -Filter *.map -ErrorAction SilentlyContinue).Count -eq $mapCount -and (Test-Path "$saves\E2E.map")) "Spielstaende gesichert ($mapCount)"
    Check (Test-Path "$game\DATA\HAUSDATA.DAT") 'Originalspiel unberuehrt'
    Check (-not (Test-Path $key)) 'Registry-Eintrag entfernt'
    Check (-not (Test-Path $startMenu)) 'Startmenue-Ordner entfernt'
    Check (-not (Test-Path (Join-Path $env:TEMP 'HolidayPort_Uninstall.exe'))) 'temporaere Deinstallationskopie entfernt'
}
finally {
    if (Test-Path $dir) { Remove-Item $dir -Recurse -Force -ErrorAction SilentlyContinue }
    if (Test-Path $key) { Remove-Item $key -Recurse -Force }
    if (Test-Path $startMenu) { Remove-Item $startMenu -Recurse -Force }
    if (Test-Path $saves) { Remove-Item $saves -Recurse -Force }
    Write-Host ("== Aufgeraeumt: Ordner {0}, Registry {1}, Startmenue {2}" -f (Test-Path $dir), (Test-Path $key), (Test-Path $startMenu))
}
Write-Host ("== {0} Fehler" -f $fail)
exit $fail
