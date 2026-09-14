// Phân tích waveform bằng ffmpeg.exe (libav* qua CLI) — KHÔNG dùng pipeline phát
// nhạc. Chạy trên 1 QThread nền: decode -> s16 mono 8kHz qua pipe, tính peak
// min/max ngay theo từng khối, đẩy dần lên UI (progress) rồi phát finished.
// Không giữ toàn bộ PCM trong RAM. Không chặn UI.
#pragma once

#include <QAtomicInt>
#include <QObject>
#include <QVector>

class WaveformAnalyzer : public QObject
{
    Q_OBJECT
public:
    explicit WaveformAnalyzer(QObject *parent = nullptr);

    // Đường dẫn ffmpeg.exe: cạnh .exe (bản cài) -> HAITU_FFMPEG_PATH (cây dev) -> "ffmpeg".
    static QString ffmpegPath();

    // Gọi TRƯỚC khi invoke analyze() cho file mới — cắt job đang chạy (an toàn đa luồng).
    void requestCancel() { m_cancel.storeRelaxed(1); }

public slots:
    // Chạy trên thread của analyzer. buckets = số cột waveform. token để UI bỏ qua
    // kết quả cũ khi đã đổi bài.
    void analyze(const QString &filePath, int buckets, int token);

signals:
    void progress(int token, QVector<float> peaks, double frac, qint64 lengthMs); // bản dựng 1 phần
    void finished(int token, QVector<float> peaks, int sampleRate, qint64 lengthMs);
    void failed(int token, const QString &error);

private:
    // Đọc Duration + sample-rate GỐC của file từ stderr của `ffmpeg -i`.
    static void probeInfo(const QString &ffmpeg, const QString &file, qint64 *durMs, int *srcHz);

    QAtomicInt m_cancel{0};
};
