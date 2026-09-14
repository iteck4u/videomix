# Chạy bản đã build. windeployqt đã gom DLL Qt cạnh .exe nên chạy trực tiếp được;
# vẫn thêm Qt bin vào PATH cho chắc khi chạy từ cây build.
param([switch]$Release)

$root = $PSScriptRoot
$config = if ($Release) { "Release" } else { "Debug" }
$exe = Join-Path $root "build\$config\hai_tu_event.exe"

if (-not (Test-Path $exe)) { throw "Chưa có $exe — chạy .\build.ps1 trước." }

$env:PATH = "C:\Qt\6.8.3\msvc2022_64\bin;$env:PATH"
& $exe
