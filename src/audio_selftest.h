// Tự kiểm tra phần phát tiếng (bản 0.8), chạy được trên máy không có card âm thanh
// (máy build CI): hai_tu_event --selftest-audio <file-báo-cáo>. Mã thoát 0 = đạt.
#pragma once

#include <QString>

int runAudioSelfTest(const QString &reportPath);
