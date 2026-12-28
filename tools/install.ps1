# Puts the built mod beside larecomp.exe, or takes it away (-Remove). Settings already there are kept.
param([string]$LARecomp = 'C:\LARecomp', [switch]$Remove)
$ErrorActionPreference = 'Stop'
$game = "$LARecomp\game"
if (-not (Test-Path "$game\larecomp.exe")) { throw "larecomp.exe is not in $game" }
$loader = "$game\MFReadWrite.dll"
# only our own loader is ever replaced or deleted
if ((Test-Path $loader) -and -not (Select-String -Path $loader -Pattern 'RenewedEngine|R\x00e\x00n\x00e\x00w\x00e\x00d\x00E' -Encoding default -Quiet)) {
  throw "$loader belongs to another mod"
}
if ($Remove) {
  foreach ($f in 'MFReadWrite.dll', 'RenewedEngine.asi', 'MFReadWrite.dll.old', 'RenewedEngine.asi.old', 'RenewedEngine.ini', 'RenewedEngine.log', 'Play with RenewedEngine.bat', 'RenewedEngine\Realistic', 'RenewedEngine\licenses') {
    if (Test-Path "$game\$f") { Remove-Item "$game\$f" -Recurse -Force }
  }
  if ((Test-Path "$game\RenewedEngine") -and -not (Get-ChildItem "$game\RenewedEngine")) { Remove-Item "$game\RenewedEngine" }
  'RenewedEngine removed'
  return
}
$dist = "$(Split-Path $PSScriptRoot)\build\dist"
foreach ($f in 'MFReadWrite.dll', 'RenewedEngine.asi') {
  # a running game keeps its files open: they can be renamed, not overwritten. It gets the new ones when it is started again
  if (Test-Path "$game\$f.old") { Remove-Item "$game\$f.old" -Force -ErrorAction SilentlyContinue }
  if (Test-Path "$game\$f") {
    if ((Get-FileHash "$game\$f").Hash -eq (Get-FileHash "$dist\$f").Hash) { continue }
    try { Copy-Item "$dist\$f" $game -Force; continue } catch { Move-Item "$game\$f" "$game\$f.old" }
  }
  Copy-Item "$dist\$f" $game
}
if (-not (Test-Path "$game\RenewedEngine.ini")) { Copy-Item "$dist\RenewedEngine.ini" $game }
Copy-Item "$dist\Play with RenewedEngine.bat" $game -Force
New-Item -ItemType Directory -Force "$game\RenewedEngine" | Out-Null
Copy-Item "$dist\RenewedEngine\*" "$game\RenewedEngine" -Recurse -Force
"RenewedEngine installed in $game. Start the game with 'Play with RenewedEngine.bat'"
