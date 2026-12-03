# Baut die Veroeffentlichung des Holiday Island Port:
#   bin\holiday_port.exe (CMake, statische Laufzeit), HolidayLauncher.exe (C#, .NET Framework 4),
#   out\HolidayPort_Setup.exe (eine Datei, alles eingebettet) und out\release\ (Paket zum Hochladen).
# Aufruf: powershell -ExecutionPolicy Bypass -File setup\build.ps1 [-SkipPort]
param([switch]$SkipPort)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$out = Join-Path $root 'out'
$obj = Join-Path $out 'obj'
New-Item -ItemType Directory -Force $obj | Out-Null

function Invoke-Checked([string]$what, [scriptblock]$cmd) {
    & $cmd
    if ($LASTEXITCODE -ne 0) { throw "$what fehlgeschlagen (Exit $LASTEXITCODE)" }
}

# --- Port (C++) ---------------------------------------------------------------------------------
$vcvars = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat'
if (-not $SkipPort) {
    if (-not (Test-Path $vcvars)) { throw 'vcvars64.bat nicht gefunden (Visual Studio Build Tools 2022)' }
    Write-Host '== holiday_port.exe'
    Invoke-Checked 'Port' { cmd /c "call `"$vcvars`" >nul && cd /d `"$root`" && cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release >nul && cmake --build build --target holiday_port" }
}
foreach ($f in 'holiday_port.exe', 'SDL3.dll') { if (-not (Test-Path "$root\bin\$f")) { throw "bin\$f fehlt" } }

# --- C# -----------------------------------------------------------------------------------------
$csc = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\Roslyn\csc.exe'
if (-not (Test-Path $csc)) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere) {
        $vs = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -property installationPath
        if ($vs) { $csc = Join-Path $vs 'MSBuild\Current\Bin\Roslyn\csc.exe' }
    }
}
if (-not (Test-Path $csc)) { throw 'csc.exe (Roslyn) nicht gefunden' }
$fw = 'C:\Windows\Microsoft.NET\Framework\v4.0.30319'

# Symbol (erzeugt, das Paket enthaelt keine Spielgrafik): Sonne ueber dem Meer, eine Palme
$ico = Join-Path $obj 'holidayport.ico'
Add-Type -AssemblyName System.Drawing
$frames = foreach ($size in 256, 48, 32, 16) {
    $bmp = New-Object System.Drawing.Bitmap $size, $size
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'
    $sky = New-Object System.Drawing.Drawing2D.LinearGradientBrush (New-Object System.Drawing.RectangleF 0, 0, $size, $size),
        ([System.Drawing.Color]::FromArgb(255, 40, 96, 160)), ([System.Drawing.Color]::FromArgb(255, 250, 170, 70)), 90
    $g.FillRectangle($sky, 0, 0, $size, $size)
    $s = $size / 32.0
    $g.FillEllipse((New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(255, 255, 230, 120))), 15 * $s, 9 * $s, 12 * $s, 12 * $s)
    $g.FillRectangle((New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(255, 16, 70, 120))), 0, 21 * $s, $size, 11 * $s)
    $g.FillEllipse((New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(255, 238, 206, 128))), -4 * $s, 22 * $s, 22 * $s, 10 * $s)
    $pen = New-Object System.Drawing.Pen ([System.Drawing.Color]::FromArgb(255, 70, 46, 20)), ([Math]::Max(1, 2 * $s))
    $g.DrawBezier($pen, 8 * $s, 25 * $s, 9 * $s, 18 * $s, 9 * $s, 13 * $s, 11 * $s, 8 * $s)
    $leaf = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(255, 30, 120, 50))
    foreach ($a in 0, 70, 140, 200, 260) {
        $st = $g.Save(); $g.TranslateTransform(11 * $s, 8 * $s); $g.RotateTransform($a)
        $g.FillEllipse($leaf, 0, -1.5 * $s, 8 * $s, 3 * $s); $g.Restore($st)
    }
    $g.Dispose()
    $ms = New-Object IO.MemoryStream
    $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    , @($size, $ms.ToArray())
}
$fs = [IO.File]::Create($ico)
$w = New-Object IO.BinaryWriter $fs
$w.Write([uint16]0); $w.Write([uint16]1); $w.Write([uint16]$frames.Count)
$offset = 6 + 16 * $frames.Count
foreach ($f in $frames) {
    $sz = if ($f[0] -ge 256) { 0 } else { $f[0] }
    $w.Write([byte]$sz); $w.Write([byte]$sz); $w.Write([byte]0); $w.Write([byte]0)
    $w.Write([uint16]1); $w.Write([uint16]32); $w.Write([uint32]$f[1].Length); $w.Write([uint32]$offset)
    $offset += $f[1].Length
}
foreach ($f in $frames) { $w.Write($f[1]) }
$w.Close()

$refs = @('System.dll', 'System.Core.dll', 'System.Drawing.dll', 'System.Windows.Forms.dll', 'Microsoft.CSharp.dll', 'System.Web.Extensions.dll') | ForEach-Object { "/reference:$fw\$_" }
$common = Get-ChildItem "$root\launcher\common\*.cs" | ForEach-Object { $_.FullName }
$cscBase = @('/nologo', '/target:winexe', '/optimize+', '/warnaserror+', '/platform:anycpu', '/langversion:7.3', '/codepage:65001',
             "/win32manifest:$root\launcher\app.manifest", "/win32icon:$ico", '/utf8output') + $refs

Write-Host '== HolidayLauncher.exe'
$launcher = Join-Path $root 'bin\HolidayLauncher.exe'
Invoke-Checked 'Starter' { & $csc @cscBase "/out:$launcher" @common (Get-ChildItem "$root\launcher\*.cs" | ForEach-Object { $_.FullName }) }

Write-Host '== HolidayPort_Setup.exe'
$res = @("/resource:$root\bin\holiday_port.exe,payload/holiday_port.exe", "/resource:$root\bin\SDL3.dll,payload/SDL3.dll",
         "/resource:$launcher,payload/HolidayLauncher.exe",
         "/resource:$root\setup\README.txt,payload/Liesmich - Readme.txt", "/resource:$root\setup\THIRD-PARTY.txt,payload/Lizenzen - Licenses/THIRD-PARTY.txt",
         "/resource:$root\LICENSE,payload/Lizenzen - Licenses/HolidayIslandPort-License.txt")
foreach ($f in Get-ChildItem "$root\setup\licenses" -File) { $res += "/resource:$($f.FullName),payload/Lizenzen - Licenses/$($f.Name)" }
$setup = Join-Path $out 'HolidayPort_Setup.exe'
Invoke-Checked 'Setup' { & $csc @cscBase "/out:$setup" @common (Get-ChildItem "$root\setup\*.cs" | ForEach-Object { $_.FullName }) @res }
$hash = (Get-FileHash $setup -Algorithm SHA256).Hash
Write-Host ("== fertig: {0} ({1:N1} MB) SHA256 {2}" -f $setup, ((Get-Item $setup).Length / 1MB), $hash)

# --- Paket ----------------------------------------------------------------------------------------
$version = ([regex]::Match((Get-Content "$root\launcher\common\Text.cs" -Raw), 'Text = "([^"]+)"')).Groups[1].Value
$name = "HolidayIslandPort_$version"
$rel = Join-Path $out "release\$name"
if (Test-Path $rel) { Remove-Item $rel -Recurse -Force }
New-Item -ItemType Directory -Force "$rel\Lizenzen - Licenses" | Out-Null
Copy-Item $setup "$rel\HolidayPort_Setup.exe"
Copy-Item "$root\setup\README.txt" "$rel\Liesmich - Readme.txt"
Copy-Item "$root\setup\THIRD-PARTY.txt" "$rel\Lizenzen - Licenses\THIRD-PARTY.txt"
Copy-Item "$root\LICENSE" "$rel\Lizenzen - Licenses\HolidayIslandPort-License.txt"
Copy-Item "$root\setup\licenses\*" "$rel\Lizenzen - Licenses\"
"$hash *HolidayPort_Setup.exe" | Set-Content "$rel\HolidayPort_Setup.exe.sha256" -Encoding ASCII
$zip = Join-Path $out "release\$name.zip"
if (Test-Path $zip) { Remove-Item $zip }
Compress-Archive -Path $rel -DestinationPath $zip
Write-Host ("== Paket: {0} ({1:N1} MB)" -f $zip, ((Get-Item $zip).Length / 1MB))
