#!/usr/bin/env bash
# Build + đóng gói Hải Tú Event cho macOS.
# Bản đầy đủ: dist-mac/HaiTuEvent-macOS-<arch>.dmg
# Bản chỉ âm thanh (AUDIO_ONLY=1): dist-mac/HaiTuEvent-Audio-macOS-<arch>.dmg
#
# Cần: Xcode Command Line Tools, CMake, Qt 6.8.x cho macOS (kèm WebEngine,
# WebChannel, Positioning, Multimedia). Chạy trên Mac hoặc GitHub Actions:
#   QT_DIR=~/Qt/6.8.3/macos scripts/build-mac.sh
#
# Tự tải VLC.app (lấy libvlc + plugins) và ffmpeg tĩnh nếu chưa có.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
QT_DIR="${QT_DIR:-${QT_ROOT_DIR:-}}"
[ -n "$QT_DIR" ] || { echo "Đặt QT_DIR=<thư mục Qt macOS, vd ~/Qt/6.8.3/macos>"; exit 1; }
ARCH="${ARCH:-$(uname -m)}"            # arm64 | x86_64
VLC_VER="${VLC_VER:-3.0.21}"
AUDIO_ONLY="${AUDIO_ONLY:-0}"
BUILD="$ROOT/build-mac"
if [ "$AUDIO_ONLY" = "1" ]; then
    BUILD="$ROOT/build-mac-audio"
fi
OUT="$ROOT/dist-mac"
VLCDIR="$ROOT/third_party/libvlc-mac"
FFDIR="$ROOT/third_party/ffmpeg-mac"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

echo "== Qt: $QT_DIR | arch: $ARCH | VLC $VLC_VER =="

# ---------- 1. libVLC (từ VLC.app chính thức) ----------
if [ ! -f "$VLCDIR/lib/libvlc.dylib" ]; then
    echo "== Tải VLC $VLC_VER =="
    curl -fL --retry 3 -o "$TMP/vlc.dmg" \
        "https://download.videolan.org/pub/videolan/vlc/$VLC_VER/macosx/vlc-$VLC_VER-universal.dmg"
    hdiutil attach -nobrowse -readonly -mountpoint "$TMP/vlcmnt" "$TMP/vlc.dmg" >/dev/null
    rm -rf "$VLCDIR"; mkdir -p "$VLCDIR"
    cp -R "$TMP/vlcmnt/VLC.app/Contents/MacOS/lib" "$TMP/vlcmnt/VLC.app/Contents/MacOS/plugins" "$VLCDIR/"
    hdiutil detach "$TMP/vlcmnt" >/dev/null
fi
echo "libvlc: $(otool -D "$VLCDIR/lib/libvlc.dylib" | tail -1)"

# ---------- 2. ffmpeg tĩnh (vẽ waveform) ----------
ffmpeg_has_arch() { case " $(lipo -archs "$FFDIR/ffmpeg" 2>/dev/null) " in *" $ARCH "*) return 0;; esac; return 1; }
# Cache CI cũ có thể chứa bản sai kiến trúc -> bỏ để tải lại.
if [ -x "$FFDIR/ffmpeg" ] && ! ffmpeg_has_arch; then
    echo "ffmpeg trong cache sai kiến trúc ($(lipo -archs "$FFDIR/ffmpeg" 2>/dev/null)) -> tải lại"
    rm -f "$FFDIR/ffmpeg"
fi
if [ ! -x "$FFDIR/ffmpeg" ]; then
    echo "== Tải ffmpeg ($ARCH) =="
    mkdir -p "$FFDIR"
    if [ "$ARCH" = "arm64" ]; then
        FF_URL="https://ffmpeg.martin-riedl.de/redirect/latest/macos/arm64/release/ffmpeg.zip"
    else
        FF_URL="https://ffmpeg.martin-riedl.de/redirect/latest/macos/amd64/release/ffmpeg.zip"
    fi
    FF_FALLBACK=""
    # evermeet.cx chỉ có bản Intel -> chỉ dùng làm dự phòng cho bản x86_64.
    if [ "$ARCH" = "x86_64" ]; then FF_FALLBACK="https://evermeet.cx/ffmpeg/getrelease/zip"; fi
    if curl -fL --retry 3 -o "$TMP/ff.zip" "$FF_URL" \
       || { [ -n "$FF_FALLBACK" ] && curl -fL --retry 3 -o "$TMP/ff.zip" "$FF_FALLBACK"; }; then
        unzip -o -q "$TMP/ff.zip" -d "$FFDIR"
        chmod +x "$FFDIR/ffmpeg"
    else
        echo "CẢNH BÁO: không tải được ffmpeg — waveform sẽ dùng ffmpeg của Homebrew nếu máy có."
    fi
fi

# Kiểm tra kiến trúc ffmpeg (cả khi lấy từ cache CI): nguồn dự phòng evermeet.cx
# CHỈ có x86_64 -> trên bản arm64 sẽ phải chạy qua Rosetta (máy chưa cài Rosetta
# = waveform không vẽ được). Sai kiến trúc thì xoá và dừng, KHÔNG đóng gói im lặng.
if [ -x "$FFDIR/ffmpeg" ]; then
    echo "ffmpeg archs: $(lipo -archs "$FFDIR/ffmpeg" 2>/dev/null)"
    if ! ffmpeg_has_arch; then
        rm -f "$FFDIR/ffmpeg"
        echo "LỖI: ffmpeg tải về không có kiến trúc $ARCH — dừng, không đóng gói bản phải chạy qua Rosetta."
        exit 1
    fi
fi

# ---------- 3. Icon .icns từ icon.ico ----------
mkdir -p "$BUILD"
if [ ! -f "$BUILD/app.icns" ]; then
    if sips -s format png "$ROOT/resources/icon.ico" --out "$TMP/icon.png" >/dev/null 2>&1; then
        SET="$TMP/app.iconset"; mkdir -p "$SET"
        for s in 16 32 128 256 512; do
            sips -z $s $s "$TMP/icon.png" --out "$SET/icon_${s}x${s}.png" >/dev/null
            d=$((s * 2))
            sips -z $d $d "$TMP/icon.png" --out "$SET/icon_${s}x${s}@2x.png" >/dev/null
        done
        iconutil -c icns "$SET" -o "$BUILD/app.icns" || echo "CẢNH BÁO: không tạo được app.icns"
    fi
fi

# ---------- 4. Build ----------
echo "== CMake =="
cmake -S "$ROOT" -B "$BUILD" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="$QT_DIR" \
    -DCMAKE_OSX_ARCHITECTURES="$ARCH" \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0 \
    -DHTE_AUDIO_ONLY=$([ "$AUDIO_ONLY" = "1" ] && echo ON || echo OFF) \
    -DLIBVLC_MAC_DIR="$VLCDIR"
cmake --build "$BUILD" --parallel "$(sysctl -n hw.ncpu)"

APP_NAME="HaiTuEvent"
[ "$AUDIO_ONLY" = "1" ] && APP_NAME="HTEAudio"   # CMake: HTE_AUDIO_ONLY -> OUTPUT_NAME HTEAudio
APP="$BUILD/$APP_NAME.app"
[ -d "$APP" ] || { echo "Không thấy $APP"; exit 1; }

# ---------- 5. Gom Qt (macdeployqt) TRƯỚC khi chép VLC ----------
# Để macdeployqt không kéo libvlc vào Frameworks/ (plugins VLC cần libvlccore ở ../lib).
echo "== macdeployqt =="
"$QT_DIR/bin/macdeployqt" "$APP" -verbose=1 || true

# ---------- 6. libVLC + plugins + ffmpeg vào Contents/MacOS ----------
echo "== Chép libVLC + ffmpeg =="
rm -rf "$APP/Contents/MacOS/lib" "$APP/Contents/MacOS/plugins"
cp -R "$VLCDIR/lib" "$VLCDIR/plugins" "$APP/Contents/MacOS/"
[ -x "$FFDIR/ffmpeg" ] && cp "$FFDIR/ffmpeg" "$APP/Contents/MacOS/"

# ---------- 7. Ký ad-hoc (bắt buộc để chạy trên Apple Silicon) ----------
echo "== codesign (ad-hoc) =="
find "$APP/Contents/MacOS" -type f \( -name "*.dylib" -o -name "ffmpeg" \) \
    -exec codesign --force --sign - {} \;
codesign --force --deep --sign - "$APP"
codesign --verify --deep --strict "$APP" && echo "codesign OK"

# ---------- 8. Chạy thử 15 giây (bắt lỗi thiếu thư viện) ----------
if [ "${SMOKE_TEST:-0}" = "1" ]; then
    echo "== Smoke test =="
    "$APP/Contents/MacOS/$APP_NAME" > "$TMP/run.log" 2>&1 &
    PID=$!
    sleep 15
    if kill -0 "$PID" 2>/dev/null; then
        echo "App vẫn chạy sau 15s -> OK"
        kill "$PID" || true
        wait "$PID" 2>/dev/null || true
    else
        echo "App THOÁT sớm. Log:"; cat "$TMP/run.log"; exit 1
    fi
fi

# ---------- 9. DMG ----------
echo "== Tạo DMG =="
mkdir -p "$OUT"
STAGE="$TMP/dmg"; mkdir -p "$STAGE"
cp -R "$APP" "$STAGE/"
ln -s /Applications "$STAGE/Applications"
if [ "$AUDIO_ONLY" = "1" ]; then
    DMG="$OUT/HaiTuEvent-Audio-macOS-$ARCH.dmg"
else
    DMG="$OUT/HaiTuEvent-macOS-$ARCH.dmg"
fi
rm -f "$DMG"
# hdiutil trên máy build của GitHub hay báo "Resource busy" ngẫu nhiên -> thử lại vài lần
for i in 1 2 3 4 5; do
    if hdiutil create -volname "Hai Tu Event" -srcfolder "$STAGE" -ov -format UDZO "$DMG" >/dev/null; then
        break
    fi
    [ "$i" = 5 ] && { echo "hdiutil thất bại 5 lần"; exit 1; }
    echo "hdiutil lỗi, thử lại ($i)..."; sleep 10
done
echo "XONG: $DMG ($(du -h "$DMG" | cut -f1))"
