# Build Hải Tú Event (C++/Qt) — dùng CMake bundled trong VS Build Tools 2022.
param([switch]$Release, [switch]$Clean)

$ErrorActionPreference = "Stop"
$root = $PSScriptRoot

$cmake = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if (-not (Test-Path $cmake)) { $cmake = "cmake" }

if ($Clean -and (Test-Path "$root\build")) { Remove-Item -Recurse -Force "$root\build" }

$config = if ($Release) { "Release" } else { "Debug" }

& $cmake --preset msvc
if ($LASTEXITCODE -ne 0) { throw "CMake configure that bai" }

& $cmake --build --preset $config.ToLower()
if ($LASTEXITCODE -ne 0) { throw "Build that bai" }

Write-Host ""
Write-Host "OK. Chay:  .\run.ps1 $(if($Release){'-Release'})" -ForegroundColor Green
