# Builds the mod with the compiler LARecomp installed. Result: build\dist
param([string]$LARecomp = 'C:\LARecomp')
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$llvm = (Get-ChildItem "$LARecomp\tools\llvm-mingw-*" -Directory | Select-Object -Last 1).FullName
$cmake = (Get-ChildItem "$LARecomp\tools\cmake-*" -Directory -Recurse -Depth 1 | ForEach-Object { Get-ChildItem $_.FullName -Filter cmake.exe -Recurse } | Select-Object -First 1).FullName
$ninja = (Get-ChildItem "$LARecomp\tools" -Filter ninja.exe -Recurse | Select-Object -First 1).FullName
$env:PATH = "$llvm\bin;$env:PATH"
& $cmake -S $root -B "$root\build" -G Ninja "-DCMAKE_MAKE_PROGRAM=$ninja" -DCMAKE_BUILD_TYPE=Release "-DCMAKE_CXX_COMPILER=$llvm\bin\clang++.exe" "-DLARECOMP_SDK=$LARecomp/sdk"
if ($LASTEXITCODE) { throw 'configure failed' }
& $cmake --build "$root\build"
if ($LASTEXITCODE) { throw 'build failed' }
