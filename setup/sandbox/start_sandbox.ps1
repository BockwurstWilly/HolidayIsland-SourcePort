# Starts the release test on a fresh Windows: writes out\sandbox\HolidayPort_Test.wsb (mapped folders: release
# package and test script read-only, the original game read-only, a writable result folder) and opens it in
# Windows Sandbox. Inside, setup\sandbox\sandbox_test.ps1 runs on its own; results in out\sandbox\ergebnis.
# Needs the Windows feature "Windows-Sandbox" (Windows Pro/Enterprise, admin rights and a restart to enable).
# Aufruf: powershell -ExecutionPolicy Bypass -File setup\sandbox\start_sandbox.ps1 [-Spiel C:\HOLIDAY] [-Paket <Ordner>] [-NurDatei]
# -Paket: folder with HolidayPort_Setup.exe, e.g. out\release\HolidayIslandPort_<version> of another checkout
# (default: the one of this repo)
param([string]$Spiel = 'C:\HOLIDAY', [string]$Paket = '', [switch]$NurDatei)
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$version = ([regex]::Match((Get-Content "$root\launcher\common\Text.cs" -Raw), 'Text = "([^"]+)"')).Groups[1].Value
# PowerShell variables ignore case: $paket below is the parameter $Paket
if ($Paket) { $paket = (Resolve-Path $Paket).Path } else { $paket = Join-Path $root "out\release\HolidayIslandPort_$version" }
if (-not (Test-Path "$paket\HolidayPort_Setup.exe")) { throw "Paket fehlt: $paket (zuerst setup\build.ps1)" }
if (-not (Test-Path "$Spiel\DATA\HAUSDATA.DAT")) { throw "Originalspiel nicht gefunden: $Spiel" }
if (Get-Process WindowsSandboxRemoteSession, WindowsSandboxClient -ErrorAction SilentlyContinue) {
    throw 'Eine Windows-Sandbox laeuft schon - erst schliessen (ihr Ergebnisordner ist eingebunden und wuerde sonst geleert).'
}
$out = Join-Path $root 'out\sandbox'
$ergebnis = Join-Path $out 'ergebnis'
if (Test-Path $ergebnis) { Remove-Item $ergebnis -Recurse -Force }
New-Item -ItemType Directory -Force $ergebnis | Out-Null

function Map([string]$host_, [string]$box, [bool]$ro) {
    "    <MappedFolder><HostFolder>$host_</HostFolder><SandboxFolder>$box</SandboxFolder><ReadOnly>$($ro.ToString().ToLower())</ReadOnly></MappedFolder>"
}
$wsb = @"
<Configuration>
  <Networking>Disable</Networking>
  <AudioInput>Disable</AudioInput>
  <VideoInput>Disable</VideoInput>
  <ClipboardRedirection>Disable</ClipboardRedirection>
  <MappedFolders>
$(Map $paket 'C:\Test\paket' $true)
$(Map $PSScriptRoot 'C:\Test\skript' $true)
$(Map $Spiel 'C:\Test\spiel' $true)
$(Map $ergebnis 'C:\Test\ergebnis' $false)
  </MappedFolders>
  <LogonCommand>
    <Command>powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Normal -File C:\Test\skript\sandbox_test.ps1</Command>
  </LogonCommand>
</Configuration>
"@
$file = Join-Path $out 'HolidayPort_Test.wsb'
[IO.File]::WriteAllText($file, $wsb, (New-Object Text.UTF8Encoding $false))
"Konfiguration: $file"
"Ergebnis:      $ergebnis\ergebnis.txt"
if ($NurDatei) { return }
$exe = Join-Path $env:windir 'System32\WindowsSandbox.exe'
if (-not (Test-Path $exe)) { throw 'Windows-Sandbox ist nicht aktiviert (Windows-Features: "Windows-Sandbox", danach Neustart).' }
Start-Process $exe -ArgumentList "`"$file`""
