cmake_minimum_required(VERSION 3.21)
project(hai_tu_event VERSION 0.1.0 LANGUAGES C CXX)

# --- Chỉ nhắm Windows (xem roadmap: Phạm vi nền tảng) ---
if(NOT WIN32)
    message(FATAL_ERROR "Hải Tú Event chỉ build cho Windows.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# UTF-8 cho source có tiếng Việt (tên cửa sổ, chuỗi UI...)
add_compile_options($<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

find_package(Qt6 REQUIRED COMPONENTS Widgets Multimedia WebEngineWidgets WebEngineCore WebChannel Network)
qt_standard_project_setup()

# --- KissFFT: nhúng thẳng, không qua trình quản lý gói ---
add_library(kissfft STATIC third_party/kissfft/kiss_fft.c)
target_include_directories(kissfft PUBLIC third_party/kissfft)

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

qt_add_executable(hai_tu_event WIN32
    resources/app.rc
    resources/app.qrc
    src/mode_select.cpp
    src/mode_select.h
    src/go_button.cpp
    src/go_button.h
    src/about_dialog.cpp
    src/about_dialog.h
    src/help_dialog.cpp
    src/help_dialog.h
    src/main.cpp
    src/media_engine.cpp
    src/media_engine.h
    src/stage_compositor.cpp
    src/stage_compositor.h
    src/video_stage.cpp
    src/video_stage.h
    src/output_window.cpp
    src/output_window.h
    src/control_window.cpp
    src/control_window.h
    src/cue.h
    src/app_state.h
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
    src/project_io.cpp
    src/project_io.h
    src/track.h
    src/audio_engine.cpp
    src/audio_engine.h
    src/spectrum_analyzer.cpp
    src/spectrum_analyzer.h
    src/waveform_widget.cpp
    src/waveform_widget.h
    src/waveform_analyzer.cpp
    src/waveform_analyzer.h
    src/seek_bar.cpp
    src/seek_bar.h
    src/spectrum_widget.cpp
    src/spectrum_widget.h
    src/playlist_panel.cpp
    src/playlist_panel.h
    src/track_grid_widget.cpp
    src/track_grid_widget.h
    src/track_settings_dialog.cpp
    src/track_settings_dialog.h
    src/audio_page.cpp
    src/audio_page.h
    src/yt_server.cpp
    src/yt_server.h
    src/yt_profile.cpp
    src/yt_profile.h
    src/yt_util.h
    src/youtube_panel.cpp
    src/youtube_panel.h
    src/yt_queue_panel.cpp
    src/yt_queue_panel.h
    src/clickable_slider.h
)

target_link_libraries(hai_tu_event PRIVATE
    Qt6::Widgets Qt6::Multimedia Qt6::WebEngineWidgets Qt6::WebEngineCore Qt6::WebChannel Qt6::Network
    libvlc kissfft)

# DirectShow: liệt kê thiết bị capture (CLSID_* nằm trong strmiids)
if(WIN32)
    target_link_libraries(hai_tu_event PRIVATE strmiids ole32 oleaut32)
endif()

# App chỉ dùng QWebEngineView (widget), không có QML import riêng -> bỏ qua
# qmlimportscanner (nó không mở được đường dẫn có dấu tiếng Việt / dấu cách).
set_target_properties(hai_tu_event PROPERTIES QT_QML_MODULE_NO_IMPORT_SCAN ON)
# HTE_APP_VERSION: nguồn DUY NHẤT cho số phiên bản hiển thị trong app (tiêu đề
# cửa sổ + hộp "Giới thiệu"). Đổi ở ĐÂY khi ra bản mới — nhớ đổi cùng lúc
# resources/app.rc (FileVersion/ProductVersion) và installer.iss (AppVersion).
target_compile_definitions(hai_tu_event PRIVATE
    HTE_APP_VERSION="0.7.0"
    HAITU_VLC_PLUGIN_PATH="${LIBVLC_DIR}/plugins"
    HAITU_FFMPEG_PATH="${CMAKE_SOURCE_DIR}/third_party/ffmpeg/ffmpeg.exe")

# libvlc.dll + libvlccore.dll + plugins/ phải nằm cạnh .exe lúc chạy.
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

# Dev tiện lợi: gom DLL Qt cạnh .exe sau mỗi lần build để chạy trực tiếp được.
# (Giai đoạn 7 sẽ làm bản đóng gói installer đầy đủ.)
if(WIN32)
    find_program(WINDEPLOYQT_EXE windeployqt HINTS "${QT6_INSTALL_PREFIX}/bin" "${Qt6_DIR}/../../../bin")
    if(WINDEPLOYQT_EXE)
        add_custom_command(TARGET hai_tu_event POST_BUILD
            COMMAND "${WINDEPLOYQT_EXE}"
                    --no-translations --no-system-d3d-compiler --no-opengl-sw
                    "$<TARGET_FILE:hai_tu_event>"
            VERBATIM
            COMMENT "windeployqt: gom DLL Qt cạnh .exe")
    endif()
endif()
