# Makes the zip of a release from build\dist: to extract beside larecomp.exe
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
if (-not (Test-Path "$root\build\dist\RenewedEngine.asi")) { throw 'nothing built yet: run tools\build.ps1 first' }
$version = [regex]::Match((Get-Content "$root\CMakeLists.txt" -Raw), 'project\(\S+ VERSION ([\d.]+)').Groups[1].Value
$zip = "$root\build\RenewedEngine-LARecomp-$version.zip"
Compress-Archive -Path "$root\build\dist\*" -DestinationPath $zip -Force
$zip
