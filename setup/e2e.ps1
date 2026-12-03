# Ende-zu-Ende-Test des Setups: Installieren in einen Testordner, Dateien/Registry/Verknuepfungen pruefen,
# Starter aus der Installation rendern, Update behaelt eine geaenderte Einstellung, Deinstallieren hinterlaesst
# nichts (Ordner, Registry, Startmenue). Desktop wird nicht angefasst (/nodesktop).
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
function Check([bool]$ok, [string]$what) { if ($ok) { Write-Host "  OK    $what" } else { Write-Host "  FEHLER $what"; $script:fail++ } }
function RunSetup([string]$a) {
    $p = Start-Process $setup -ArgumentList $a -Wait -PassThru
    return $p.ExitCode
}
try {
    Write-Host "== Installieren nach $dir"
    Check ((RunSetup "/install /silent /nodesktop /dir=`"$dir`"") -eq 0) 'Setup /install beendet mit 0'
    foreach ($f in 'holiday_port.exe', 'SDL3.dll', 'HolidayLauncher.exe', 'uninstall.exe', 'install.lst', 'Liesmich - Readme.txt',
                   'Lizenzen - Licenses\THIRD-PARTY.txt', 'Lizenzen - Licenses\SDL3-LICENSE.txt', 'Lizenzen - Licenses\HolidayIslandPort-License.txt') {
        Check (Test-Path (Join-Path $dir $f)) "Datei $f"
    }
    Check ((Get-FileHash "$dir\holiday_port.exe").Hash -eq (Get-FileHash "$root\bin\holiday_port.exe").Hash) 'holiday_port.exe gleich bin\'
    Check (Test-Path $key) 'Apps-&-Features-Eintrag'
    Check ((Get-ItemProperty $key).InstallLocation -eq $dir) 'InstallLocation'
    Check ((Get-ChildItem $startMenu -Filter *.lnk -ErrorAction SilentlyContinue).Count -eq 2) 'zwei Startmenue-Verknuepfungen'

    Write-Host '== Starter aus der Installation'
    $snap = Join-Path $dir 'snap'
    Start-Process "$dir\HolidayLauncher.exe" -ArgumentList "/snapshot=`"$snap`"" -Wait
    Check ((Get-ChildItem $snap -Filter *.png).Count -eq 4) 'vier Seiten gerendert'
    Remove-Item $snap -Recurse -Force

    Write-Host '== Update behaelt Einstellungen'
    "[port]`r`ndata_dir=C:\HOLIDAY`r`nscale=2`r`n" | Set-Content "$dir\holiday_port.ini" -Encoding ASCII
    Check ((RunSetup "/install /silent /nodesktop /dir=`"$dir`"") -eq 0) 'Setup erneut /install'
    Check ((Get-Content "$dir\holiday_port.ini" -Raw) -match 'scale=2') 'holiday_port.ini unveraendert'

    Write-Host '== Deinstallieren (aus dem Programmordner, wie aus Apps & Features)'
    $code = (Start-Process "$dir\uninstall.exe" -ArgumentList '/uninstall /silent' -Wait -PassThru).ExitCode
    Check ($code -eq 0) 'uninstall.exe /uninstall beendet mit 0'
    # uninstall.exe uebergibt an eine Kopie in %TEMP% und endet sofort; die Kopie loescht sich danach selbst
    for ($i = 0; $i -lt 40 -and ((Test-Path $dir) -or (Test-Path (Join-Path $env:TEMP 'HolidayPort_Uninstall.exe'))); $i++) { Start-Sleep -Milliseconds 250 }
    Check ((Get-Content (Join-Path $env:TEMP 'HolidayPort_Setup.log') -Raw) -notmatch 'FEHLER') 'Protokoll ohne Fehler'
    Check (-not (Test-Path $dir)) 'Programmordner entfernt'
    Check (-not (Test-Path $key)) 'Registry-Eintrag entfernt'
    Check (-not (Test-Path $startMenu)) 'Startmenue-Ordner entfernt'
    Check (-not (Test-Path (Join-Path $env:TEMP 'HolidayPort_Uninstall.exe'))) 'temporaere Deinstallationskopie entfernt'
}
finally {
    if (Test-Path $dir) { Remove-Item $dir -Recurse -Force -ErrorAction SilentlyContinue }
    if (Test-Path $key) { Remove-Item $key -Recurse -Force }
    if (Test-Path $startMenu) { Remove-Item $startMenu -Recurse -Force }
    Write-Host ("== Aufgeraeumt: Ordner {0}, Registry {1}, Startmenue {2}" -f (Test-Path $dir), (Test-Path $key), (Test-Path $startMenu))
}
Write-Host ("== {0} Fehler" -f $fail)
exit $fail
