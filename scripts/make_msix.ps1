# Đóng gói bản Microsoft Store (Music Play Show, build -DHTE_STORE_EDITION=ON) thành
# .msix CHƯA KÝ để nộp lên Microsoft Store.
# Microsoft Store tự ký gói khi duyệt, nên không cần chứng chỉ.
#
# Ví dụ:
#   pwsh scripts/make_msix.ps1 -AppDir dist/MusicPlayShow -OutDir dist `
#       -IdentityName "12345XXXX.MusicPlayShow" `
#       -Publisher "CN=XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX" `
#       -PublisherDisplayName "<tên nhà phát hành trên Partner Center>"
#
# Ba giá trị Identity lấy ở Partner Center > ứng dụng > Product management >
# Product identity (Package/Identity/Name, Package/Identity/Publisher,
# Package/Properties/PublisherDisplayName). Xem docs/HANDOFF_AUDIO_ONLY.md.
param(
    [Parameter(Mandatory = $true)][string]$AppDir,
    [string]$OutDir = "dist",
    [string]$IdentityName = "MediaTools.MusicPlayShow",
    [string]$Publisher = "CN=369CC9A0-9032-4180-8FFE-74B085263081",
    [string]$PublisherDisplayName = "Media Tools",
    [string]$DisplayName = "Music Play Show",
    [string]$Exe = "MusicPlayShow.exe",
    [string]$Version = ""
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot

if (-not $Version) {
    $m = Select-String -Path (Join-Path $root "CMakeLists.txt") -Pattern 'set\(HTE_VERSION "([0-9.]+)"\)' | Select-Object -First 1
    if (-not $m) { throw "Không đọc được HTE_VERSION trong CMakeLists.txt" }
    $v = $m.Matches[0].Groups[1].Value.Split('.')
    while ($v.Count -lt 3) { $v += "0" }
    # Store bắt buộc số cuối (revision) = 0
    $Version = "$($v[0]).$($v[1]).$($v[2]).0"
}
Write-Host "MSIX: $DisplayName $Version  ($IdentityName / $Publisher)"

if (-not (Test-Path (Join-Path $AppDir $Exe))) { throw "Không thấy $Exe trong $AppDir" }
$appId = ([IO.Path]::GetFileNameWithoutExtension($Exe)) -replace '[^A-Za-z0-9]', ''

# Tìm makeappx / makepri trong Windows SDK (bản mới nhất)
$kits = "${env:ProgramFiles(x86)}\Windows Kits\10\bin"
$sdk = Get-ChildItem $kits -Directory | Where-Object { $_.Name -match '^10\.' -and (Test-Path "$($_.FullName)\x64\makeappx.exe") } |
       Sort-Object { [version]$_.Name } | Select-Object -Last 1
if (-not $sdk) { throw "Không thấy makeappx.exe (cần Windows 10/11 SDK)" }
$makeappx = "$($sdk.FullName)\x64\makeappx.exe"
$makepri  = "$($sdk.FullName)\x64\makepri.exe"
Write-Host "SDK: $($sdk.Name)"

# Thư mục dựng gói
$stage = Join-Path ([IO.Path]::GetTempPath()) ("hte_msix_" + [Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Force $stage | Out-Null
Copy-Item (Join-Path $AppDir "*") $stage -Recurse -Force
Copy-Item (Join-Path $root "resources/msix/Assets") (Join-Path $stage "Assets") -Recurse -Force

function XmlEsc([string]$s) { [Security.SecurityElement]::Escape($s) }
$manifest = Get-Content (Join-Path $root "resources/msix/AppxManifest.xml.in") -Raw -Encoding UTF8
$manifest = $manifest.Replace("@IDENTITY_NAME@", (XmlEsc $IdentityName))
$manifest = $manifest.Replace("@PUBLISHER@", (XmlEsc $Publisher))
$manifest = $manifest.Replace("@PUBLISHER_DISPLAY_NAME@", (XmlEsc $PublisherDisplayName))
$manifest = $manifest.Replace("@DISPLAY_NAME@", (XmlEsc $DisplayName))
$manifest = $manifest.Replace("@VERSION@", $Version)
$manifest = $manifest.Replace("@EXECUTABLE@", (XmlEsc $Exe))
$manifest = $manifest.Replace("@APP_ID@", $appId)
if ($manifest -match '@[A-Z_]+@') { throw "Manifest còn chỗ chưa điền: $($Matches[0])" }
[IO.File]::WriteAllText((Join-Path $stage "AppxManifest.xml"), $manifest, (New-Object Text.UTF8Encoding($false)))

# resources.pri: để Windows chọn đúng cỡ biểu tượng. Lỗi thì vẫn đóng gói được (chỉ cảnh báo).
try {
    $cfg = Join-Path ([IO.Path]::GetTempPath()) "hte_priconfig.xml"
    & $makepri createconfig /cf $cfg /dq vi-VN /pv 10.0.0 /o | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "makepri createconfig ($LASTEXITCODE)" }
    & $makepri new /pr $stage /cf $cfg /mn (Join-Path $stage "AppxManifest.xml") /of (Join-Path $stage "resources.pri") /o | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "makepri new ($LASTEXITCODE)" }
} catch {
    Write-Warning "Bỏ qua resources.pri: $_"
    Remove-Item (Join-Path $stage "resources.pri") -ErrorAction SilentlyContinue
}

New-Item -ItemType Directory -Force $OutDir | Out-Null
$safeVer = $Version
$safeName = ($DisplayName -replace '[^A-Za-z0-9]', '')
if (-not $safeName) { $safeName = $appId }
$out = Join-Path (Resolve-Path $OutDir) "${safeName}_${safeVer}_x64.msix"
& $makeappx pack /o /h SHA256 /d $stage /p $out | Out-Host
if ($LASTEXITCODE -ne 0) { throw "makeappx pack thất bại ($LASTEXITCODE)" }
Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue
Write-Host "Đã tạo (chưa ký): $out"
