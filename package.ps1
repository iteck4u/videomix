# Đóng gói Hải Tú Event thành 1 file cài đặt (.exe).
#  1. build Release
#  2. windeployqt gom DLL Qt (kèm WebEngine: QtWebEngineProcess, resources, locales)
#  3. thêm libvlc.dll + libvlccore.dll + plugins/ + plugins.dat
#  4. thêm MSVC runtime (MSVCP140/VCRUNTIME140*) cạnh .exe -> chạy được máy sạch
#  5. thêm ffmpeg.exe (lưới an toàn transcode)
#  6. Inno Setup -> dist\HaiTuEventSetup.exe
param([switch]$SkipBuild)

$ErrorActionPreference = "Stop"
$root = $PSScriptRoot

# Chạy 1 lệnh ngoài, KHÔNG để dòng stderr (cảnh báo) bị coi là lỗi kết thúc.
function Invoke-Tool {
    param([string]$Exe, [string[]]$ArgList, [string]$What)
    $old = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    & $Exe @ArgList 2>&1 | ForEach-Object { Write-Host $_ }
    $rc = $LASTEXITCODE
    $ErrorActionPreference = $old
    if ($rc -ne 0) { throw "$What that bai (rc=$rc)" }
}
$qtBin = "C:\Qt\6.8.3\msvc2022_64\bin"
$cmake = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
$iscc  = "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe"
$vlc   = "$root\third_party\libvlc"
$dist  = "$root\dist\HaiTuEvent"

if (-not $SkipBuild) {
    Invoke-Tool $cmake @("--preset", "msvc") "CMake configure"
    Invoke-Tool $cmake @("--build", "--preset", "release") "Build Release"
}
if (-not (Test-Path "$root\build\Release\hai_tu_event.exe")) { throw "Chưa có build\Release\hai_tu_event.exe" }

Write-Host "== Dựng thư mục dist ==" -ForegroundColor Cyan
Remove-Item "$root\dist" -Recurse -Force -EA SilentlyContinue
New-Item -ItemType Directory -Force $dist | Out-Null
Copy-Item "$root\build\Release\hai_tu_event.exe" "$dist\"

Write-Host "== windeployqt ==" -ForegroundColor Cyan
Invoke-Tool "$qtBin\windeployqt.exe" `
    @("--release", "--no-compiler-runtime", "--no-system-d3d-compiler", "--skip-plugin-types", "position,generic", "$dist\hai_tu_event.exe") `
    "windeployqt"

Write-Host "== libVLC ==" -ForegroundColor Cyan
Copy-Item "$vlc\bin\libvlc.dll","$vlc\bin\libvlccore.dll" "$dist\"
Copy-Item "$vlc\plugins" "$dist\plugins" -Recurse
# plugins.dat: vlc-cache-gen khong mo duoc path Unicode -> short path 8.3
$fso = New-Object -ComObject Scripting.FileSystemObject
Invoke-Tool "$vlc\bin\vlc-cache-gen.exe" @($fso.GetFolder("$dist\plugins").ShortPath) "vlc-cache-gen"
if (-not (Test-Path "$dist\plugins\plugins.dat")) {
    Write-Warning "Thieu plugins.dat - app se khoi dong cham lan dau."
}

Write-Host "== MSVC runtime (app-local, cho máy sạch không có VC++ Redist) ==" -ForegroundColor Cyan
# hai_tu_event.exe + Qt6Core/Qt6WebEngineCore cần MSVCP140/VCRUNTIME140(_1).dll.
# windeployqt chạy với --no-compiler-runtime nên KHÔNG kèm -> tự chép cạnh .exe.
$crtDir = Get-ChildItem "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Redist\MSVC" -Directory -EA SilentlyContinue |
    ForEach-Object { Join-Path $_.FullName "x64\Microsoft.VC143.CRT" } | Where-Object { Test-Path $_ } | Select-Object -Last 1
if ($crtDir) {
    Copy-Item "$crtDir\*.dll" "$dist\" -Force
    Write-Host "  từ $crtDir"
} else {
    Write-Warning "Khong thay thu muc Microsoft.VC143.CRT -> chep tu System32"
    Copy-Item "$env:WINDIR\System32\vcruntime140.dll","$env:WINDIR\System32\vcruntime140_1.dll",`
              "$env:WINDIR\System32\msvcp140.dll","$env:WINDIR\System32\concrt140.dll" "$dist\" -Force
}
foreach ($rt in "vcruntime140.dll","vcruntime140_1.dll","msvcp140.dll") {
    if (-not (Test-Path "$dist\$rt")) { throw "Thieu $rt trong dist -> app se KHONG chay tren may sach" }
}

Write-Host "== ffmpeg (lưới an toàn) ==" -ForegroundColor Cyan
Copy-Item "$root\third_party\ffmpeg\ffmpeg.exe" "$dist\"

Write-Host "== Inno Setup ==" -ForegroundColor Cyan
if (-not (Test-Path $iscc)) { throw "Khong thay ISCC.exe o $iscc" }
Invoke-Tool $iscc @("$root\installer.iss") "ISCC"

$setup = Get-ChildItem "$root\dist\HaiTuEventSetup.exe" -EA SilentlyContinue
if ($setup) {
    $mb = [math]::Round($setup.Length / 1048576, 1)
    Write-Host ""
    Write-Host "XONG: $($setup.FullName)  ($mb MB)" -ForegroundColor Green
} else {
    Write-Warning "Khong thay HaiTuEventSetup.exe sau khi chay ISCC."
}
