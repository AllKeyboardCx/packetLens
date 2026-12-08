# PacketLens build script (MinGW-w64 g++ 16.1, no CMake required)
# Usage:  powershell -ExecutionPolicy Bypass -File build.ps1
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot

$gxx     = 'C:\msys64\mingw64\bin\g++.exe'
$windres = 'C:\msys64\mingw64\bin\windres.exe'
if (-not (Test-Path $gxx))     { throw "g++ not found at $gxx" }
if (-not (Test-Path $windres)) { throw "windres not found at $windres" }

New-Item -ItemType Directory -Force -Path 'build' | Out-Null

Write-Host '[1/2] compiling resources (manifest + version info)'
& $windres app.rc -o build/app_res.o
if ($LASTEXITCODE -ne 0) { throw 'windres failed' }

Write-Host '[2/2] compiling C++ sources'
$srcs = Get-ChildItem -Path src -Recurse -Filter *.cpp | ForEach-Object { $_.FullName }
$argv = @(
  '-std=c++20', '-O2', '-municode', '-mwindows',
  '-DUNICODE', '-D_UNICODE', '-DWIN32_LEAN_AND_MEAN', '-DNOMINMAX', '-DWINVER=0x0A00', '-D_WIN32_WINNT=0x0A00', '-DNTDDI_VERSION=0x0A000000',
  '-finput-charset=UTF-8', '-fexec-charset=UTF-8',
  '-Wall', '-Wextra', '-Wno-cast-function-type',
  '-static-libgcc', '-static-libstdc++', '-pthread'
) + $srcs + @(
  'build/app_res.o', '-o', 'PacketLens.exe',
  '-ld2d1', '-ldwrite', '-lole32', '-luuid',
  '-liphlpapi', '-lws2_32', '-lshell32', '-ladvapi32', '-lcomdlg32',
  '-luser32', '-lgdi32', '-lcomctl32'
)
& $gxx @argv
if ($LASTEXITCODE -ne 0) { throw 'g++ failed' }
Write-Host ''
Write-Host 'OK -> PacketLens.exe'
