cmake_minimum_required(VERSION 3.21)
project(hai_tu_event VERSION 0.1.0 LANGUAGES C CXX)

# Số phiên bản app: đổi Ở ĐÂY là đủ cho tiêu đề app, hộp Giới thiệu, bản Mac (Info.plist).
# Windows: nhớ đổi cùng lúc resources/app.rc và installer.iss (AppVersion).
set(HTE_VERSION "0.8.2")

# --- Bản CHỈ ÂM THANH (cho Microsoft Store, sau này Mac App Store) ---
# cmake -DHTE_AUDIO_ONLY=ON ... -> chỉ có trang Âm thanh: bỏ hướng Video, màn
# chiếu, capture, xem trước, YouTube (QtWebEngine). Kiểm tra cập nhật dùng kênh
# riêng "hte-audio"; khi chạy trong gói MSIX (Store) thì tắt, Store tự cập nhật.
# Tên app + thư mục cài đặt RIÊNG nên chạy song song được với bản đầy đủ.
# Xem docs/HANDOFF_AUDIO_ONLY.md.
#
# BA BẢN TÁCH RIÊNG, không lẫn nhau:
#   1. Pro (mặc định)                -> HTE ProPlayer, có Video/YouTube.     HaiTuEvent.exe
#   2. -DHTE_AUDIO_ONLY=ON            -> HTE ProPlayer Audio, bản cài .exe,
#                                        tự kiểm tra cập nhật (kênh hte-audio). HTEAudio.exe
#   3. -DHTE_STORE_EDITION=ON         -> Music Play Show, CHỈ để đóng gói .msix lên
#                                        Microsoft Store: dùng thử 7 ngày, KHÔNG có
#                                        kiểm tra cập nhật, không tên/logo Hải Tú.   MusicPlayShow.exe
# Bản Store là bản chỉ âm thanh (tự bật HTE_AUDIO_ONLY), nhưng tên, icon, thư mục
# cài đặt và exe riêng nên cài cùng máy với 2 bản kia không đè nhau.
option(HTE_AUDIO_ONLY "Build bản chỉ âm thanh (không Video/YouTube)" OFF)
option(HTE_STORE_EDITION "Build bản Microsoft Store (Music Play Show)" OFF)
set(HTE_AUDIO_APP_NAME "HTE ProPlayer Audio" CACHE STRING "Tên hiển thị của bản chỉ âm thanh (.exe)")
set(HTE_STORE_APP_NAME "Music Play Show" CACHE STRING "Tên hiển thị của bản Microsoft Store")
if(HTE_STORE_EDITION)
    set(HTE_AUDIO_ONLY ON)
endif()
if(HTE_STORE_EDITION)
    set(HTE_DISPLAY_NAME "${HTE_STORE_APP_NAME}")
    set(HTE_PROJECT_BRAND "${HTE_STORE_APP_NAME}")
    set(HTE_EXE_NAME "MusicPlayShow")
    message(STATUS "Build bản MICROSOFT STORE: ${HTE_DISPLAY_NAME} ${HTE_VERSION}")
elseif(HTE_AUDIO_ONLY)
    set(HTE_DISPLAY_NAME "${HTE_AUDIO_APP_NAME}")
    set(HTE_PROJECT_BRAND "HTE ProPlayer")
    set(HTE_EXE_NAME "HTEAudio")
    message(STATUS "Build bản CHỈ ÂM THANH (.exe): ${HTE_DISPLAY_NAME} ${HTE_VERSION}")
else()
    set(HTE_DISPLAY_NAME "HTE ProPlayer")
    set(HTE_PROJECT_BRAND "HTE ProPlayer")
endif()

# --- Chỉ nhắm Windows (xem roadmap: Phạm vi nền tảng) ---
if(NOT WIN32 AND NOT APPLE)
    message(FATAL_ERROR "Hải Tú Event chỉ build cho Windows và macOS.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# UTF-8 cho source có tiếng Việt (tên cửa sổ, chuỗi UI...)
add_compile_options($<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

if(HTE_AUDIO_ONLY)
    # Không cần QtWebEngine (YouTube) -> gói nhỏ hơn nhiều, ít thứ để Store soi.
    find_package(Qt6 REQUIRED COMPONENTS Widgets Multimedia Svg Network)
else()
    find_package(Qt6 REQUIRED COMPONENTS Widgets Multimedia WebEngineWidgets WebEngineCore WebChannel Network Svg)
endif()
qt_standard_project_setup()

# --- KissFFT: nhúng thẳng, không qua trình quản lý gói ---
add_library(kissfft STATIC third_party/kissfft/kiss_fft.c)
target_include_directories(kissfft PUBLIC third_party/kissfft)

# --- libVLC ---
# Header libVLC 3.x giống nhau mọi nền tảng -> dùng chung third_party/libvlc/include.
set(LIBVLC_INCLUDE_DIR "${CMAKE_SOURCE_DIR}/third_party/libvlc/include")
if(APPLE)
    # macOS: lib/ + plugins/ chép từ VLC.app/Contents/MacOS (xem scripts/build-mac.sh).
    set(LIBVLC_MAC_DIR "${CMAKE_SOURCE_DIR}/third_party/libvlc-mac" CACHE PATH "Thư mục chứa lib/ và plugins/ của VLC.app")
    if(NOT EXISTS "${LIBVLC_MAC_DIR}/lib/libvlc.dylib")
        message(FATAL_ERROR "Thiếu ${LIBVLC_MAC_DIR}/lib/libvlc.dylib — chạy scripts/build-mac.sh để tải VLC.")
    endif()
    add_library(libvlc SHARED IMPORTED GLOBAL)
    set_target_properties(libvlc PROPERTIES
        IMPORTED_LOCATION "${LIBVLC_MAC_DIR}/lib/libvlc.dylib"
        IMPORTED_SONAME "@rpath/libvlc.dylib"
        INTERFACE_INCLUDE_DIRECTORIES "${LIBVLC_INCLUDE_DIR}")
    set(LIBVLC_DIR "${LIBVLC_MAC_DIR}")
else()
    # --- libVLC (lấy tay theo roadmap, không qua vcpkg) ---
    set(LIBVLC_DIR "${CMAKE_SOURCE_DIR}/third_party/libvlc")
    if(NOT EXISTS "${LIBVLC_DIR}/lib/libvlc.lib")
        message(FATAL_ERROR "Thiếu third_party/libvlc — xem README/roadmap để tải VLC SDK.")
    endif()
    add_library(libvlc SHARED IMPORTED GLOBAL)
    set_target_properties(libvlc PROPERTIES
        IMPORTED_IMPLIB "${LIBVLC_DIR}/lib/libvlc.lib"
        IMPORTED_LOCATION "${LIBVLC_DIR}/bin/libvlc.dll"
        INTERFACE_INCLUDE_DIRECTORIES "${LIBVLC_DIR}/include")

    # Sinh sẵn cache plugin (plugins.dat) 1 lần — nếu thiếu, libvlc_new() lần đầu phải
    # quét toàn bộ ~360 plugin và treo UI hàng chục giây.
    if(NOT EXISTS "${LIBVLC_DIR}/plugins/plugins.dat")
        message(STATUS "libVLC: sinh cache plugin (vlc-cache-gen)…")
        # vlc-cache-gen.exe không mở được thư mục có ký tự Unicode trong đường dẫn
        # (đây là "app viết bằng c") -> ép sang short path 8.3 thuần ASCII.
        execute_process(
            COMMAND powershell -NoProfile -Command
                "& '${LIBVLC_DIR}/bin/vlc-cache-gen.exe' ((New-Object -ComObject Scripting.FileSystemObject).GetFolder('${LIBVLC_DIR}/plugins').ShortPath)"
            RESULT_VARIABLE _vcg_rc)
        if(NOT _vcg_rc EQUAL 0 OR NOT EXISTS "${LIBVLC_DIR}/plugins/plugins.dat")
            message(WARNING "vlc-cache-gen thất bại (rc=${_vcg_rc}); lần mở app đầu sẽ chậm ~15s.")
        endif()
    endif()

endif()

# Phần dùng chung cho CẢ 2 bản (trang Âm thanh + lõi phát nhạc).
set(HTE_COMMON_SOURCES
    src/about_dialog.cpp
    src/about_dialog.h
    src/help_dialog.cpp
    src/help_dialog.h
    src/main.cpp
    src/media_engine.cpp
    src/media_engine.h
    src/cue.h
    src/app_state.h
    src/project_io.cpp
    src/project_io.h
    src/file_open_app.h
    src/track.h
    src/audio_engine.cpp
    src/audio_engine.h
    src/audio_output.cpp
    src/audio_selftest.cpp src/audio_selftest.h
    src/audio_output.h
    src/spectrum_analyzer.cpp
    src/spectrum_analyzer.h
    src/waveform_widget.cpp
    src/waveform_widget.h
    src/waveform_analyzer.cpp
    src/waveform_analyzer.h
    src/seek_bar.cpp
    src/seek_bar.h
    src/volume_slider.cpp
    src/volume_slider.h
    src/spectrum_widget.cpp
    src/spectrum_widget.h
    src/playlist_panel.cpp
    src/playlist_panel.h
    src/track_grid_widget.cpp
    src/track_grid_widget.h
    src/track_settings_dialog.cpp
    src/track_settings_dialog.h
    src/dialog_fit.h
    src/elide_label.h
    src/vi_input.h
    src/platform.h
    src/theme.cpp
    src/theme.h
    src/audio_page.cpp
    src/audio_page.h
    src/clickable_slider.h
    src/app_icons.h
)

# Chỉ bản đầy đủ: hướng Video, màn chiếu, capture, xem trước, YouTube.
set(HTE_FULL_SOURCES
    src/mode_select.cpp
    src/mode_select.h
    src/go_button.cpp
    src/go_button.h
    src/stage_compositor.cpp
    src/stage_compositor.h
    src/video_stage.cpp
    src/video_stage.h
    src/output_window.cpp
    src/output_window.h
    src/control_window.cpp
    src/control_window.h
    src/cue_list_widget.cpp
    src/cue_list_widget.h
    src/cue_settings_dialog.cpp
    src/cue_settings_dialog.h
    src/capture_device.cpp
    src/capture_device.h
    src/capture_device_dialog.cpp
    src/capture_device_dialog.h
    src/preview_overlay.cpp
    src/preview_overlay.h
    src/audio_meter.h
    src/thumbnailer.cpp
    src/thumbnailer.h
    src/crop_canvas.cpp
    src/crop_canvas.h
    src/update_checker.cpp
    src/update_checker.h
    src/yt_server.cpp
    src/yt_server.h
    src/yt_profile.cpp
    src/yt_profile.h
    src/yt_util.h
    src/youtube_panel.cpp
    src/youtube_panel.h
    src/yt_queue_panel.cpp
    src/yt_queue_panel.h
)

# Chỉ bản âm thanh: cửa sổ chính gọn (chỉ trang Âm thanh).
set(HTE_AUDIO_SOURCES
    src/app_language.h
    src/audio_main_window.cpp
    src/audio_main_window.h
)
# Bản Store: Store tự cập nhật -> không có mã kiểm tra cập nhật trong exe.
if(NOT HTE_STORE_EDITION)
    list(APPEND HTE_AUDIO_SOURCES src/update_checker.cpp src/update_checker.h)
endif()

if(HTE_AUDIO_ONLY)
    qt_add_executable(hai_tu_event WIN32 MACOSX_BUNDLE
        resources/app_audio.qrc
        ${HTE_COMMON_SOURCES}
        ${HTE_AUDIO_SOURCES})
else()
    qt_add_executable(hai_tu_event WIN32 MACOSX_BUNDLE
        resources/app.qrc
        ${HTE_COMMON_SOURCES}
        ${HTE_FULL_SOURCES})
endif()

if(HTE_AUDIO_ONLY)
    # Ngôn ngữ giao diện (Tệp > Ngôn ngữ). Chuỗi gốc trong mã là tiếng Việt;
    # bản dịch ở translations/*.ts -> lrelease ra .qm, nhúng vào :/i18n/.
    # Cập nhật chuỗi mới vào .ts: cmake --build <build> --target update_translations
    find_package(Qt6 REQUIRED COMPONENTS LinguistTools)
    set(HTE_AUDIO_LANGS en th zh_CN zh_TW id ja ko es pt_BR)
    set(HTE_AUDIO_TS_FILES)
    foreach(_l IN LISTS HTE_AUDIO_LANGS)
        list(APPEND HTE_AUDIO_TS_FILES "${CMAKE_SOURCE_DIR}/translations/hte_audio_${_l}.ts")
    endforeach()
    qt_add_translations(hai_tu_event
        TS_FILES ${HTE_AUDIO_TS_FILES}
        RESOURCE_PREFIX "/i18n"
        LUPDATE_OPTIONS -no-obsolete -locations none)

    # Microsoft Store: dùng thử 7 ngày rồi mua (Windows.Services.Store, C++/WinRT
    # có sẵn trong Windows SDK). CHỈ bản Store; bản .exe không có mã này.
    if(WIN32 AND HTE_STORE_EDITION)
        option(HTE_STORE_LICENSE "Kiểm tra giấy phép Microsoft Store (dùng thử / đã mua)" ON)
        if(HTE_STORE_LICENSE)
            target_sources(hai_tu_event PRIVATE src/store_license.h src/store_license_win.cpp)
            # C++/WinRT cần coroutine chuẩn (C++20) -> riêng file này build /std:c++20.
            set_source_files_properties(src/store_license_win.cpp PROPERTIES COMPILE_OPTIONS "/bigobj;/std:c++20;/permissive-")
            target_compile_definitions(hai_tu_event PRIVATE HTE_STORE_LICENSE=1)
            target_link_libraries(hai_tu_event PRIVATE WindowsApp)
        endif()
    endif()
endif()

# Icon + thông tin phiên bản (.rc) chỉ có nghĩa trên Windows.
if(WIN32)
    if(HTE_STORE_EDITION)
        # icon + tên riêng (resources/icon_store.ico), exe MusicPlayShow.exe
        target_sources(hai_tu_event PRIVATE resources/app_store.rc)
        set_target_properties(hai_tu_event PROPERTIES OUTPUT_NAME "${HTE_EXE_NAME}")
    elseif(HTE_AUDIO_ONLY)
        target_sources(hai_tu_event PRIVATE resources/app_audio.rc)
        # hai_tu_event.exe -> HTEAudio.exe (khác tên với bản đầy đủ)
        set_target_properties(hai_tu_event PROPERTIES OUTPUT_NAME "HTEAudio")
    else()
        target_sources(hai_tu_event PRIVATE resources/app.rc)
    endif()
endif()

# Khác biệt hệ điều hành (App Nap, giữ màn hình sáng, cửa sổ màn chiếu): xem src/platform.h
if(APPLE)
    enable_language(OBJCXX)
    target_sources(hai_tu_event PRIVATE src/platform_mac.mm)
    target_link_libraries(hai_tu_event PRIVATE "-framework AppKit" "-framework Foundation")
else()
    target_sources(hai_tu_event PRIVATE src/platform_win.cpp)
endif()

if(APPLE)
    # app.icns do scripts/build-mac.sh sinh từ resources/icon.ico vào thư mục build.
    set(_icns "${CMAKE_BINARY_DIR}/app.icns")
    if(EXISTS "${_icns}")
        target_sources(hai_tu_event PRIVATE "${_icns}")
        set_source_files_properties("${_icns}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
        set(MACOSX_BUNDLE_ICON_FILE app.icns)
    endif()
    set_target_properties(hai_tu_event PROPERTIES
        OUTPUT_NAME "HaiTuEvent"
        MACOSX_BUNDLE_BUNDLE_NAME "Hải Tú Event"
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.haituevent.proplayer"
        MACOSX_BUNDLE_BUNDLE_VERSION "${HTE_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${HTE_VERSION}"
        MACOSX_BUNDLE_ICON_FILE "app.icns"
        # Info.plist riêng: khai loại file .phatnhac để Finder mở bằng app
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/cmake/Info.plist.in"
        # libvlc*.dylib nằm trong Contents/MacOS/lib (plugins VLC tự tìm ../lib)
        BUILD_RPATH "@executable_path/lib;${LIBVLC_DIR}/lib"
        INSTALL_RPATH "@executable_path/lib")
    if(HTE_STORE_EDITION)
        # Chưa làm bản Mac App Store; đặt sẵn tên + bundle id riêng.
        set_target_properties(hai_tu_event PROPERTIES
            OUTPUT_NAME "${HTE_EXE_NAME}"
            MACOSX_BUNDLE_BUNDLE_NAME "${HTE_DISPLAY_NAME}"
            MACOSX_BUNDLE_GUI_IDENTIFIER "com.musicplayshow.player")
    elseif(HTE_AUDIO_ONLY)
        # Bản âm thanh trên Mac: tên + bundle id riêng (chưa làm bản Mac App Store).
        set_target_properties(hai_tu_event PROPERTIES
            OUTPUT_NAME "HTEAudio"
            MACOSX_BUNDLE_BUNDLE_NAME "${HTE_DISPLAY_NAME}"
            MACOSX_BUNDLE_GUI_IDENTIFIER "com.haituevent.proplayer.audio")
    endif()
endif()

if(HTE_AUDIO_ONLY)
    target_link_libraries(hai_tu_event PRIVATE
        Qt6::Widgets Qt6::Multimedia Qt6::Svg Qt6::Network
        libvlc kissfft)
else()
    target_link_libraries(hai_tu_event PRIVATE
        Qt6::Widgets Qt6::Multimedia Qt6::WebEngineWidgets Qt6::WebEngineCore Qt6::WebChannel Qt6::Network Qt6::Svg
        libvlc kissfft)

    # DirectShow: liệt kê thiết bị capture (CLSID_* nằm trong strmiids)
    if(WIN32)
        target_link_libraries(hai_tu_event PRIVATE strmiids ole32 oleaut32)
    endif()
endif()

# MMCSS (AvSetMmThreadCharacteristics) cho luồng ra loa
if(WIN32)
    target_link_libraries(hai_tu_event PRIVATE avrt)
endif()

# App chỉ dùng QWebEngineView (widget), không có QML import riêng -> bỏ qua
# qmlimportscanner (nó không mở được đường dẫn có dấu tiếng Việt / dấu cách).
set_target_properties(hai_tu_event PROPERTIES QT_QML_MODULE_NO_IMPORT_SCAN ON)
# HTE_APP_VERSION: nguồn DUY NHẤT cho số phiên bản hiển thị trong app (tiêu đề
# cửa sổ + hộp "Giới thiệu"). Đổi ở ĐÂY khi ra bản mới — nhớ đổi cùng lúc
# resources/app.rc (FileVersion/ProductVersion) và installer.iss (AppVersion).
if(APPLE)
    set(_ffmpeg_path "${CMAKE_SOURCE_DIR}/third_party/ffmpeg-mac/ffmpeg")
else()
    set(_ffmpeg_path "${CMAKE_SOURCE_DIR}/third_party/ffmpeg/ffmpeg.exe")
endif()
target_compile_definitions(hai_tu_event PRIVATE
    HTE_APP_VERSION="${HTE_VERSION}"
    HTE_APP_DISPLAY_NAME="${HTE_DISPLAY_NAME}"
    HTE_PROJECT_BRAND="${HTE_PROJECT_BRAND}"
    HAITU_VLC_PLUGIN_PATH="${LIBVLC_DIR}/plugins"
    HAITU_FFMPEG_PATH="${_ffmpeg_path}")
if(HTE_STORE_EDITION)
    # Thư mục cài đặt/tự lưu riêng: .../Music Play Show/Music Play Show
    target_compile_definitions(hai_tu_event PRIVATE
        HTE_AUDIO_ONLY=1
        HTE_STORE_EDITION=1
        HTE_NO_UPDATER=1
        HTE_APP_SETTINGS_NAME="${HTE_DISPLAY_NAME}"
        HTE_APP_ORG_NAME="${HTE_DISPLAY_NAME}")
elseif(HTE_AUDIO_ONLY)
    target_compile_definitions(hai_tu_event PRIVATE
        HTE_AUDIO_ONLY=1
        HTE_UPDATE_PRODUCT="hte-audio"
        HTE_APP_SETTINGS_NAME="${HTE_DISPLAY_NAME}")
endif()

# libvlc.dll + libvlccore.dll + plugins/ phải nằm cạnh .exe lúc chạy.
# (macOS: scripts/build-mac.sh tự chép lib/ + plugins/ vào .app khi đóng gói.)
if(WIN32)
add_custom_command(TARGET hai_tu_event POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${LIBVLC_DIR}/bin/libvlc.dll" "${LIBVLC_DIR}/bin/libvlccore.dll"
            "$<TARGET_FILE_DIR:hai_tu_event>"
    COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
            "${LIBVLC_DIR}/plugins" "$<TARGET_FILE_DIR:hai_tu_event>/plugins"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_SOURCE_DIR}/third_party/ffmpeg/ffmpeg.exe" "$<TARGET_FILE_DIR:hai_tu_event>"
    VERBATIM
    COMMENT "Copy libVLC (dll + plugins) + ffmpeg.exe cạnh .exe")
endif()

# Dev tiện lợi: gom DLL Qt cạnh .exe sau mỗi lần build để chạy trực tiếp được.
# (Giai đoạn 7 sẽ làm bản đóng gói installer đầy đủ.)
if(WIN32)
    # Bản âm thanh nhiều ngôn ngữ: chép cả bản dịch của Qt (nút OK/Cancel, hộp chọn file).
    if(HTE_AUDIO_ONLY)
        set(_hte_deploy_tr "")
    else()
        set(_hte_deploy_tr "--no-translations")
    endif()
    find_program(WINDEPLOYQT_EXE windeployqt HINTS "${QT6_INSTALL_PREFIX}/bin" "${Qt6_DIR}/../../../bin")
    if(WINDEPLOYQT_EXE)
        add_custom_command(TARGET hai_tu_event POST_BUILD
            COMMAND "${WINDEPLOYQT_EXE}"
                    ${_hte_deploy_tr} --no-system-d3d-compiler --no-opengl-sw
                    "$<TARGET_FILE:hai_tu_event>"
            VERBATIM
            COMMENT "windeployqt: gom DLL Qt cạnh .exe")
    endif()
endif()
