#include "waveform_analyzer.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QProcess>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include <QRegularExpression>

#include <cstdlib>

#ifndef HAITU_FFMPEG_PATH
#define HAITU_FFMPEG_PATH ""
#endif

namespace {
constexpr int kRate = 4000; // Hz, mono s16 — đủ cho ĐƯỜNG BAO waveform (chỉ cần dáng), nhẹ máy
constexpr int kBytesPerSec = kRate * 2;
} // namespace

WaveformAnalyzer::WaveformAnalyzer(QObject *parent) : QObject(parent) {}

QString WaveformAnalyzer::ffmpegPath()
{
#ifdef Q_OS_WIN
    const QString beside = QCoreApplication::applicationDirPath() + "/ffmpeg.exe";
#else
    const QString beside = QCoreApplication::applicationDirPath() + "/ffmpeg";
#endif
    if (QFileInfo::exists(beside))
        return beside;
    const QString dev = QString::fromUtf8(HAITU_FFMPEG_PATH);
    if (!dev.isEmpty() && QFileInfo::exists(dev))
        return dev;
#ifdef Q_OS_MACOS
    // App mở từ Finder không thừa hưởng PATH của shell -> thử chỗ Homebrew cài.
    for (const char *p : {"/opt/homebrew/bin/ffmpeg", "/usr/local/bin/ffmpeg"})
        if (QFileInfo::exists(QString::fromLatin1(p)))
            return QString::fromLatin1(p);
#endif
    return QStringLiteral("ffmpeg");
}

// ffmpeg in ra stderr "Duration: 00:25:33.45, ..." và "Audio: mp3 ..., 44100 Hz, ...". Nhanh (~50ms).
void WaveformAnalyzer::probeInfo(const QString &ffmpeg, const QString &file, qint64 *durMs, int *srcHz)
{
    *durMs = -1;
    *srcHz = 0;
    QProcess p;
    p.start(ffmpeg, {"-hide_banner", "-i", file});
    if (!p.waitForStarted(4000))
        return;
    p.waitForFinished(8000);
    const QString err = QString::fromUtf8(p.readAllStandardError());

    static const QRegularExpression reDur(
        QStringLiteral("Duration:\\s*(\\d+):(\\d\\d):(\\d\\d)\\.(\\d+)"));
    if (const auto m = reDur.match(err); m.hasMatch()) {
        const qint64 h = m.captured(1).toLongLong();
        const qint64 mi = m.captured(2).toLongLong();
        const qint64 s = m.captured(3).toLongLong();
        QString frac = m.captured(4);
        while (frac.size() < 3)
            frac += '0';
        *durMs = ((h * 60 + mi) * 60 + s) * 1000 + frac.left(3).toLongLong();
    }
    static const QRegularExpression reHz(QStringLiteral("Audio:.*?,\\s*(\\d+)\\s*Hz"));
    if (const auto m = reHz.match(err); m.hasMatch())
        *srcHz = m.captured(1).toInt();
}

void WaveformAnalyzer::analyze(const QString &filePath, int buckets, int token)
{
    m_cancel.storeRelaxed(0);
    buckets = qMax(16, buckets);

    const QString ffmpeg = ffmpegPath();
    if (!QFileInfo::exists(filePath)) {
        emit failed(token, QCoreApplication::translate("WaveformAnalyzer", "Không tìm thấy file."));
        return;
    }

    qint64 durMs = -1;
    int srcHz = 0;
    probeInfo(ffmpeg, filePath, &durMs, &srcHz);
    if (m_cancel.loadRelaxed())
        return;
    // Không đọc được Duration -> vẫn phân tích, chỉ là không biết trước tổng
    // (bucket theo ước lượng, sửa lại ở cuối).
    const bool haveDur = durMs > 0;
    qint64 totalSamples = haveDur ? (durMs * kRate / 1000) : (qint64(30) * 60 * kRate);

    QProcess proc;
    proc.setProcessChannelMode(QProcess::SeparateChannels);
#ifdef Q_OS_WIN
    // Giải mã cả bài để vẽ dạng sóng chạy NHƯỜNG: ưu tiên thấp, 1 luồng -> không giành
    // CPU với phần đang phát (máy yếu, bài dài).
    proc.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) {
        args->flags |= BELOW_NORMAL_PRIORITY_CLASS;
    });
#endif
    proc.start(ffmpeg, {"-hide_banner", "-v", "error", "-nostdin", "-threads", "1", "-i", filePath, "-vn",
                        "-ac", "1", "-ar", QString::number(kRate), "-f", "s16le", "-"});
    if (!proc.waitForStarted(5000)) {
        emit failed(token, QCoreApplication::translate("WaveformAnalyzer", "Không chạy được ffmpeg.exe để phân tích waveform."));
        return;
    }

    QVector<float> peaks(buckets, 0.0f);
    qint64 sampleIdx = 0;
    QByteArray carry; // 1 byte lẻ giữa 2 khối
    QElapsedTimer emitClock;
    emitClock.start();

    auto pushChunk = [&](const QByteArray &chunk) {
        QByteArray buf = carry + chunk;
        const int nSamp = buf.size() / 2;
        carry = buf.right(buf.size() - nSamp * 2);
        const auto *s = reinterpret_cast<const qint16 *>(buf.constData());
        for (int i = 0; i < nSamp; ++i) {
            int b = int(sampleIdx * buckets / qMax<qint64>(1, totalSamples));
            if (b < 0)
                b = 0;
            else if (b >= buckets)
                b = buckets - 1;
            const float a = std::abs(s[i]) / 32768.0f;
            if (a > peaks[b])
                peaks[b] = a;
            ++sampleIdx;
        }
    };

    while (true) {
        if (m_cancel.loadRelaxed()) {
            proc.kill();
            proc.waitForFinished(1500);
            return; // job bị bỏ — không phát tín hiệu gì
        }
        if (!proc.waitForReadyRead(150)) {
            if (proc.state() == QProcess::NotRunning && proc.bytesAvailable() == 0)
                break;
            continue;
        }
        pushChunk(proc.readAllStandardOutput());

        if (emitClock.elapsed() >= 120) {
            emitClock.restart();
            const double frac = haveDur ? qBound(0.0, double(sampleIdx) / totalSamples, 0.999) : 0.5;
            emit progress(token, peaks, frac,
                          haveDur ? durMs : (sampleIdx * 1000 / kRate));
        }
    }
    pushChunk(proc.readAllStandardOutput());
    proc.waitForFinished(3000);

    if (m_cancel.loadRelaxed())
        return;

    if (proc.exitStatus() != QProcess::NormalExit || (proc.exitCode() != 0 && sampleIdx == 0)) {
        emit failed(token, QCoreApplication::translate("WaveformAnalyzer", "ffmpeg lỗi khi đọc file (codec không hỗ trợ / file hỏng)."));
        return;
    }

    const qint64 realLenMs = sampleIdx * 1000 / kRate;
    if (!haveDur && sampleIdx > 0 && sampleIdx < totalSamples) {
        // Không đọc được Duration lúc đầu (hiếm): peaks bị rải theo ước lượng 30' ->
        // phần thực chỉ chiếm bên trái. Kéo giãn phần đã dùng ra đủ bề rộng.
        const int used = qMax(1, int(sampleIdx * buckets / totalSamples));
        QVector<float> fixed(buckets, 0.0f);
        for (int i = 0; i < buckets; ++i)
            fixed[i] = peaks[qMin(used - 1, i * used / buckets)];
        peaks = fixed;
    }

    // Báo sample-rate GỐC của file cho nhãn (kRate 8k chỉ là rate phân tích nội bộ).
    emit finished(token, peaks, srcHz > 0 ? srcHz : kRate, haveDur ? durMs : realLenMs);
}
