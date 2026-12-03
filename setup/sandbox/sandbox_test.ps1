# Runs INSIDE Windows Sandbox (fresh Windows, user WDAGUtilityAccount), started by the LogonCommand of the .wsb
# file that setup\sandbox\start_sandbox.ps1 writes. Tests the release package like a player would get it:
#   game copied to C:\HOLIDAY (the default folder of the 1996 setup), setup installed with defaults finds the game
#   on its own and copies its data into <program folder>\Spiel, launcher pages render, the port draws a map, uninstall leaves nothing, reinstall for playing.
# Results go to C:\Test\ergebnis (mapped to out\sandbox\ergebnis on the host): ergebnis.txt plus pictures and logs.
$ErrorActionPreference = 'Continue'
$res = 'C:\Test\ergebnis'
$pkg = 'C:\Test\paket'
$game = 'C:\Test\spiel'
$log = Join-Path $res 'ergebnis.txt'
$script:fail = 0
function Say([string]$t) { $line = (Get-Date -Format 'HH:mm:ss') + '  ' + $t; Write-Host $line; Add-Content $log $line -Encoding UTF8 }
function Check([bool]$ok, [string]$what) { if ($ok) { Say "OK     $what" } else { Say "FEHLER $what"; $script:fail++ } }
function Run([string]$exe, [string[]]$a, [string]$wd, [int]$timeoutSec = 120) {
    $p = Start-Process $exe -ArgumentList $a -WorkingDirectory $wd -PassThru
    if (-not $p.WaitForExit($timeoutSec * 1000)) { try { $p.Kill() } catch {} ; return -999 }
    return $p.ExitCode
}

Set-Content $log '' -Encoding UTF8
Say '== Holiday Island Port - Test auf frischem Windows (Windows-Sandbox)'
$os = Get-CimInstance Win32_OperatingSystem
Say ("Windows: {0} {1} (Build {2})" -f $os.Caption, $os.OSArchitecture, $os.BuildNumber)
$net = (Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\NET Framework Setup\NDP\v4\Full' -ErrorAction SilentlyContinue).Release
Say ".NET Framework 4 Release-Schluessel: $net"

Say '== Originalspiel nach C:\HOLIDAY kopieren (wie eine Installation von 1996)'
robocopy $game 'C:\HOLIDAY' /E /NFL /NDL /NJH /NJS /NP /XD otvdm launcher | Out-Null
Check (Test-Path 'C:\HOLIDAY\DATA\HAUSDATA.DAT') 'Spieldaten in C:\HOLIDAY'

$setup = Join-Path $pkg 'HolidayPort_Setup.exe'
$dir = Join-Path $env:LOCALAPPDATA 'Programs\Holiday Island Port'
$key = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\HolidayIslandPort'
$startMenu = Join-Path ([Environment]::GetFolderPath('Programs')) 'Holiday Island Port'
$desktop = [Environment]::GetFolderPath('Desktop')

Say '== Setup mit Voreinstellungen (Ziel, Startmenue, Desktop)'
$exp = (Get-Content (Join-Path $pkg 'HolidayPort_Setup.exe.sha256') -Raw).Split(' ')[0].Trim()
Check ((Get-FileHash $setup -Algorithm SHA256).Hash -eq $exp) 'SHA256 des Setups wie im Paket'
Check ((Run $setup @('/install', '/silent') $pkg) -eq 0) 'Setup /install /silent beendet mit 0'
Copy-Item (Join-Path $env:TEMP 'HolidayPort_Setup.log') (Join-Path $res 'setup_install.log') -ErrorAction SilentlyContinue
foreach ($f in 'holiday_port.exe', 'SDL3.dll', 'HolidayLauncher.exe', 'uninstall.exe', 'Liesmich - Readme.txt') {
    Check (Test-Path (Join-Path $dir $f)) "Datei $f"
}
Check (Test-Path $key) 'Eintrag in Apps & Features'
Check ((Get-ChildItem $startMenu -Filter *.lnk -ErrorAction SilentlyContinue).Count -ge 1) 'Startmenue-Verknuepfungen'
Check ((Get-ChildItem $desktop -Filter '*Holiday*.lnk' -ErrorAction SilentlyContinue).Count -ge 1) 'Desktop-Verknuepfung'

Say '== Setup hat das Spiel selbst gefunden und nach Spiel kopiert, Starter behaelt es (/apply)'
$data = Join-Path $dir 'Spiel'
$src = @(Get-ChildItem 'C:\HOLIDAY' -Recurse -File -Exclude 'HOLIDAY.EXE' | ? { $_.FullName -match '\\HOLIDAY\\(DATA|GRAFIK|TEXTE|MAPS|SZENARIO|FILMHI|FILMLO|MUSIK|SOUND|SOUNDLO|SPRADEU1|SPRADEU2|SPRADEU3|UPGRADE)\\' }).Count
$dst = @(Get-ChildItem $data -Recurse -File -ErrorAction SilentlyContinue).Count
Check ($dst -eq $src -and $src -gt 100) "Spieldaten in Spiel: $dst von $src Dateien"
Check ((Run (Join-Path $dir 'HolidayLauncher.exe') @('/apply') $dir) -eq 0) 'HolidayLauncher /apply beendet mit 0'
$ini = Get-Content (Join-Path $dir 'holiday_port.ini') -Raw -ErrorAction SilentlyContinue
Copy-Item (Join-Path $dir 'holiday_port.ini') (Join-Path $res 'holiday_port.ini') -ErrorAction SilentlyContinue
Check ($ini -match ('(?im)^data_dir=' + [regex]::Escape($data) + '\s*$')) 'holiday_port.ini: data_dir=<Programmordner>\Spiel'

Say '== Starter zeichnet seine Seiten (/snapshot)'
$snap = Join-Path $res 'starter'
Run (Join-Path $dir 'HolidayLauncher.exe') @("/snapshot=`"$snap`"") $dir | Out-Null
Check ((Get-ChildItem $snap -Filter *.png -ErrorAction SilentlyContinue).Count -eq 4) 'vier Seiten des Starters als Bild'

Say '== Port zeichnet eine Karte (Standard-Renderer, ohne Sonderschalter)'
$bmp = Join-Path $res 'port_tutorial.bmp'
$code = Run (Join-Path $dir 'holiday_port.exe') @('--screenshot', "`"$bmp`"", '--size', '1280', '720', '--scale', '1', '--map', 'maps\tutorial.map', '--no-sound') $dir 60
Check ($code -eq 0 -and (Test-Path $bmp) -and (Get-Item $bmp).Length -gt 1MB) "holiday_port.exe --screenshot (Exit $code)"
Copy-Item (Join-Path $dir 'holiday_port.log') (Join-Path $res 'holiday_port_1.log') -ErrorAction SilentlyContinue
if (-not (Test-Path $bmp)) {
    Say '   zweiter Versuch mit SDL_RENDER_DRIVER=software (nur zur Eingrenzung)'
    $env:SDL_RENDER_DRIVER = 'software'
    $code = Run (Join-Path $dir 'holiday_port.exe') @('--screenshot', "`"$bmp`"", '--size', '1280', '720', '--scale', '1', '--map', 'maps\tutorial.map', '--no-sound') $dir 60
    Say "   Software-Renderer: Exit $code, Bild $(Test-Path $bmp)"
    Remove-Item Env:SDL_RENDER_DRIVER
    Copy-Item (Join-Path $dir 'holiday_port.log') (Join-Path $res 'holiday_port_2.log') -ErrorAction SilentlyContinue
}

Say '== Deinstallieren (wie aus Apps & Features)'
$un = (Get-ItemProperty $key -ErrorAction SilentlyContinue).UninstallString
Say "   UninstallString: $un"
Check ((Run (Join-Path $dir 'uninstall.exe') @('/uninstall', '/silent') $env:TEMP) -eq 0) 'uninstall.exe /uninstall /silent beendet mit 0'
# uninstall.exe hands over to a copy in %TEMP% and ends at once; the copy deletes itself afterwards
for ($i = 0; $i -lt 80 -and ((Test-Path $dir) -or (Test-Path (Join-Path $env:TEMP 'HolidayPort_Uninstall.exe'))); $i++) { Start-Sleep -Milliseconds 250 }
Copy-Item (Join-Path $env:TEMP 'HolidayPort_Setup.log') (Join-Path $res 'setup_uninstall.log') -ErrorAction SilentlyContinue
Check (-not (Test-Path $dir)) 'Programmordner entfernt'
Check (-not (Test-Path $key)) 'Eintrag in Apps & Features entfernt'
Check (-not (Test-Path $startMenu)) 'Startmenue-Ordner entfernt'
Check ((Get-ChildItem $desktop -Filter '*Holiday*.lnk' -ErrorAction SilentlyContinue).Count -eq 0) 'Desktop-Verknuepfung entfernt'
Check (Test-Path 'C:\HOLIDAY\DATA\HAUSDATA.DAT') 'Originalspiel bleibt erhalten'

Say '== Neu installieren, damit man in der Sandbox spielen kann'
Check ((Run $setup @('/install', '/silent') $pkg) -eq 0) 'Setup erneut installiert'

Say '== Update aus dem Starter (nachgestellte Veroeffentlichung v9.9.9 mit dem Setup aus dem Paket)'
# a setting and a removed desktop shortcut must survive the update
$iniPath = Join-Path $dir 'holiday_port.ini'
Run (Join-Path $dir 'HolidayLauncher.exe') @('/apply') $dir | Out-Null
(Get-Content $iniPath) -replace '^windowed=.*', 'windowed=1' | Set-Content $iniPath -Encoding Default
Get-ChildItem $desktop -Filter '*Holiday*.lnk' -ErrorAction SilentlyContinue | Remove-Item
$json = '{"tag_name":"v9.9.9","html_url":"https://example.invalid/","draft":false,"prerelease":false,' +
        '"body":"SHA-256 of `HolidayPort_Setup.exe`: `' + $exp + '`",' +
        '"assets":[{"name":"HolidayPort_Setup.exe","browser_download_url":"file:///' + ($setup -replace '\\', '/') + '"}]}'
$jsonPath = Join-Path $env:TEMP 'release_test.json'
Set-Content $jsonPath $json -Encoding ASCII
$env:HOLIDAY_UPDATE_URL = 'file:///' + ($jsonPath -replace '\\', '/')
$code = Run (Join-Path $dir 'HolidayLauncher.exe') @('/update') $dir
Remove-Item Env:HOLIDAY_UPDATE_URL
Copy-Item (Join-Path $env:TEMP 'HolidayPort_Update\update.log') (Join-Path $res 'update.log') -ErrorAction SilentlyContinue
Check ($code -eq 0) "HolidayLauncher /update beendet mit 0 (Setup geladen, Pruefsumme stimmt)"
# the setup waits for the launcher, installs and opens the launcher again
$restarted = $false
for ($i = 0; $i -lt 240 -and -not $restarted; $i++) {
    Start-Sleep -Milliseconds 500
    $restarted = @(Get-Process HolidayLauncher -ErrorAction SilentlyContinue).Count -gt 0 -and
                 @(Get-Process HolidayPort_Setup -ErrorAction SilentlyContinue).Count -eq 0
}
Copy-Item (Join-Path $env:TEMP 'HolidayPort_Setup.log') (Join-Path $res 'setup_update.log') -ErrorAction SilentlyContinue
Check $restarted 'Setup hat aktualisiert und den Starter wieder geoeffnet'
Check ((Get-Content (Join-Path $env:TEMP 'HolidayPort_Setup.log') -Raw -ErrorAction SilentlyContinue) -match 'Starter oeffnen') 'Setup-Protokoll: Update ohne Fehler'
Get-Process HolidayLauncher -ErrorAction SilentlyContinue | Stop-Process -Force
Check ((Get-Content $iniPath -Raw) -match '(?m)^windowed=1') 'Einstellung (Fenster) bleibt nach dem Update'
Check ((Get-Content $iniPath -Raw) -match ('(?im)^data_dir=' + [regex]::Escape($data) + '\s*$')) 'Spielordner bleibt nach dem Update'
Check ((Get-ChildItem $desktop -Filter '*Holiday*.lnk' -ErrorAction SilentlyContinue).Count -eq 0) 'entfernte Desktop-Verknuepfung bleibt entfernt'
Check ((Get-ChildItem $startMenu -Filter *.lnk -ErrorAction SilentlyContinue).Count -ge 1) 'Startmenue-Verknuepfungen bleiben'
Check ((Get-FileHash (Join-Path $dir 'uninstall.exe')).Hash -eq $exp) 'uninstall.exe ist das neue Setup'

Say ("== FERTIG: {0} Fehler" -f $script:fail)
if ($script:fail -eq 0) { Say 'Zum Spielen: Desktop-Verknuepfung "Holiday Island Port" doppelklicken.' }
