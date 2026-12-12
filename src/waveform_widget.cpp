#include "waveform_widget.h"
#include "theme.h"

#include "waveform_analyzer.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDataStream>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMouseEvent>
#include <QPainter>
#include <QStandardPaths>
#include <QThread>
#include <cmath>

static constexpr quint32 kCacheMagic = 0x48545633; // "HTV3" (thêm trường lenMs)

// TẠM Bước 1 — đo thời gian phân tích waveform.
static void wfperf(const QString &line)
{
    QFile f(QDir::tempPath() + "/wfperf.txt");
    if (f.open(QIODevice::Append | QIODevice::Text))
        f.write((QDateTime::currentDateTime().toString("HH:mm:ss.zzz") + "  " + line + "\n").toUtf8());
}

WaveformWidget::WaveformWidget(QWidget *parent) : QWidget(parent)
{
    setMinimumHeight(60); // khu trên trang Âm thanh có thể thu nhỏ còn ~150 px
    setCursor(Qt::PointingHandCursor);
    QPalette pal = palette();
    pal.setColor(QPalette::Window, theme::color(theme::C::bg0));
    setPalette(pal);
    setAutoFillBackground(true);
    m_repaintClock.start();
}

WaveformWidget::~WaveformWidget()
{
    if (m_analyzer)
        m_analyzer->requestCancel();
    if (m_thread) {
        m_thread->quit();
        m_thread->wait(3000);
    }
}

void WaveformWidget::ensureAnalyzer()
{
    if (m_analyzer)
        return;
    m_thread = new QThread(this);
    m_analyzer = new WaveformAnalyzer; // KHÔNG có parent -> moveToThread hợp lệ
    m_analyzer->moveToThread(m_thread);
    connect(m_thread, &QThread::finished, m_analyzer, &QObject::deleteLater);
    m_thread->start();

    connect(m_analyzer, &WaveformAnalyzer::progress, this,
            [this](int token, QVector<float> peaks, double frac, qint64 lenMs) {
                if (token != m_token)
                    return;
                m_peaks = peaks;
                m_progress = frac;
                if (lenMs > 0 && m_lenMs <= 0)
                    m_lenMs = lenMs;
                m_ready = true;
                m_analyzing = true;
                m_decodeDone = false;
                update();
            });
    connect(m_analyzer, &WaveformAnalyzer::finished, this,
            [this](int token, QVector<float> peaks, int sr, qint64 lenMs) {
                if (token != m_token)
                    return;
                m_peaks = peaks;
                m_sampleRate = sr;
                if (lenMs > 0)
                    m_lenMs = lenMs;
                m_analyzing = false;
                normalizeAndCache();
                wfperf(QString("  DONE @ %1 ms  (len=%2s, sr=%3, ffmpeg)")
                           .arg(m_loadClock.elapsed())
                           .arg(m_lenMs / 1000)
                           .arg(m_sampleRate));
            });
    connect(m_analyzer, &WaveformAnalyzer::failed, this, [this](int token, const QString &err) {
        if (token != m_token)
            return;
        m_analyzing = false;
        m_err = err;
        update();
        wfperf("  FAILED: " + err);
    });
}

void WaveformWidget::setInteractive(bool on)
{
    m_interactive = on;
    setMouseTracking(on);
    update();
}

void WaveformWidget::clearWave()
{
    ++m_token; // -> analyzer bỏ qua kết quả cũ
    if (m_analyzer)
        m_analyzer->requestCancel();
    m_peaks.clear();
    m_ready = false;
    m_decodeDone = false;
    m_analyzing = false;
    m_progress = 0.0;
    m_err.clear();
    m_tMs = m_lenMs = 0;
    update();
}

void WaveformWidget::setPlayhead(qint64 timeMs, qint64 lengthMs)
{
    m_tMs = timeMs;
    if (lengthMs > 0)
        m_lenMs = lengthMs;
    update();
}

void WaveformWidget::setTrim(qint64 inMs, qint64 outMs)
{
    m_inMs = inMs;
    m_outMs = outMs;
    update();
}

qint64 WaveformWidget::xToMs(int x) const
{
    if (m_lenMs <= 0 || width() <= 0)
        return 0;
    return qBound<qint64>(0, qint64(double(x) / width() * m_lenMs), m_lenMs);
}

int WaveformWidget::msToX(qint64 ms) const
{
    if (m_lenMs <= 0)
        return 0;
    return int(double(ms) / m_lenMs * width());
}

// ---------------------------------------------------------------- cache -------

QString WaveformWidget::cacheFileFor(const QString &mediaPath)
{
    const QFileInfo fi(mediaPath);
    const QString key = fi.absoluteFilePath() + "|" + QString::number(fi.size()) + "|"
                        + QString::number(fi.lastModified().toMSecsSinceEpoch());
    const QString h = QString::fromLatin1(
        QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Md5).toHex());
    QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (dir.isEmpty())
        dir = QDir::tempPath();
    return dir + "/waveform/" + h + ".wf";
}

bool WaveformWidget::loadFromCache(const QString &mediaPath)
{
    QFile f(cacheFileFor(mediaPath));
    if (!f.open(QIODevice::ReadOnly))
        return false;
    QDataStream in(&f);
    in.setByteOrder(QDataStream::LittleEndian);
    in.setFloatingPointPrecision(QDataStream::SinglePrecision);
    quint32 magic = 0, buckets = 0;
    qint32 sr = 0;
    qint64 lenMs = 0;
    in >> magic >> buckets >> sr >> lenMs;
    if (magic != kCacheMagic || buckets != quint32(kBuckets))
        return false;
    QVector<float> peaks(kBuckets, 0.0f);
    for (int i = 0; i < kBuckets; ++i) {
        if (in.atEnd())
            return false;
        in >> peaks[i];
    }
    if (in.status() != QDataStream::Ok)
        return false;
    m_peaks = peaks;
    m_sampleRate = sr;
    if (lenMs > 0 && m_lenMs <= 0)
        m_lenMs = lenMs;
    if (sr > 0)
        emit sampleRateKnown(sr);
    return true;
}

void WaveformWidget::saveToCache(const QString &mediaPath) const
{
    if (m_peaks.size() != kBuckets)
        return;
    const QString path = cacheFileFor(mediaPath);
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    QDataStream out(&f);
    out.setByteOrder(QDataStream::LittleEndian);
    out.setFloatingPointPrecision(QDataStream::SinglePrecision);
    out << kCacheMagic << quint32(kBuckets) << qint32(m_sampleRate) << qint64(m_lenMs);
    for (int i = 0; i < kBuckets; ++i)
        out << m_peaks[i];
}

// ---------------------------------------------------------------- analyze ------

void WaveformWidget::normalizeAndCache()
{
    if (m_peaks.size() != kBuckets) {
        // analyzer trả sai kích thước -> pad/cắt cho an toàn
        m_peaks.resize(kBuckets);
    }
    // chuẩn hoá nhẹ để sóng nhạc nhỏ vẫn nhìn được
    float mx = 0.0f;
    for (float v : m_peaks)
        mx = qMax(mx, v);
    if (mx > 0.05f && mx < 0.9f) {
        const float g = 0.9f / mx;
        for (float &v : m_peaks)
            v = qMin(1.0f, v * g);
    }
    m_ready = true;
    m_decodeDone = true;
    m_progress = 1.0;
    m_err.clear();
    if (!m_curFile.isEmpty())
        saveToCache(m_curFile);
    if (m_sampleRate > 0)
        emit sampleRateKnown(m_sampleRate);
    update();
}

void WaveformWidget::load(const QString &filePath)
{
    clearWave();
    m_curFile = filePath;
    m_loadClock.start();
    wfperf("load: " + QFileInfo(filePath).fileName());

    // 1) cache -> hiện tức thì
    if (loadFromCache(filePath)) {
        m_ready = true;
        m_decodeDone = true;
        m_progress = 1.0;
        update();
        wfperf(QString("  from CACHE @ %1 ms").arg(m_loadClock.elapsed()));
        return;
    }

    // 2) phân tích bằng ffmpeg trên thread nền (UI không đơ, vẽ dần theo progress)
    ensureAnalyzer();
    m_analyzing = true;
    update();
    QMetaObject::invokeMethod(m_analyzer, "analyze", Qt::QueuedConnection,
                              Q_ARG(QString, filePath), Q_ARG(int, kBuckets),
                              Q_ARG(int, m_token));
}

// ---------------------------------------------------------------- mouse -------

void WaveformWidget::mousePressEvent(QMouseEvent *e)
{
    if (m_lenMs <= 0 || e->button() != Qt::LeftButton)
        return;
    const int x = int(e->position().x());
    m_drag = DragSeek;
    if (m_interactive) {
        const int xin = msToX(m_inMs);
        const int xout = m_outMs >= 0 ? msToX(m_outMs) : width();
        if (qAbs(x - xin) <= 7)
            m_drag = DragIn;
        else if (qAbs(x - xout) <= 7)
            m_drag = DragOut;
    }
    if (m_drag == DragSeek)
        emit seekPressed();
    mouseMoveEvent(e);
}

void WaveformWidget::mouseMoveEvent(QMouseEvent *e)
{
    if (m_drag == DragNone) {
        if (m_interactive && m_lenMs > 0) {
            const int x = int(e->position().x());
            const int xin = msToX(m_inMs);
            const int xout = m_outMs >= 0 ? msToX(m_outMs) : width();
            setCursor((qAbs(x - xin) <= 7 || qAbs(x - xout) <= 7) ? Qt::SizeHorCursor
                                                                 : Qt::PointingHandCursor);
        }
        return;
    }
    const qint64 ms = xToMs(int(e->position().x()));
    if (m_drag == DragIn) {
        const qint64 hi = (m_outMs >= 0 ? m_outMs : m_lenMs) - 200;
        m_inMs = qBound<qint64>(0, ms, qMax<qint64>(0, hi));
        emit inChanged(m_inMs);
    } else if (m_drag == DragOut) {
        m_outMs = qMax(ms, m_inMs + 200);
        emit outChanged(m_outMs);
    } else {
        m_tMs = ms;
        emit seekRequested(ms);
    }
    update();
}

void WaveformWidget::mouseReleaseEvent(QMouseEvent *e)
{
    const bool wasSeek = (m_drag == DragSeek);
    m_drag = DragNone;
    if (wasSeek) {
        emit seekRequested(xToMs(int(e->position().x()))); // chốt vị trí cuối
        emit seekReleased();
    }
}

// ---------------------------------------------------------------- paint -------

void WaveformWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), theme::color(theme::C::bg0));
    const int w = width(), h = height();
    const int mid = h / 2;

    if (!m_ready || m_peaks.isEmpty()) {
        if (!m_err.isEmpty()) {
            p.setPen(theme::color(theme::C::liveText));
            p.drawText(rect().adjusted(12, 0, -12, 0), Qt::AlignCenter | Qt::TextWordWrap,
                       "⚠  " + m_err);
        } else {
            p.setPen(theme::color(theme::C::textDim));
            const QString msg = m_analyzing
                                    ? QCoreApplication::translate("Waveform", "Đang phân tích waveform… %1%").arg(int(m_progress * 100))
                                    : QStringLiteral("—");
            p.drawText(rect(), Qt::AlignCenter, msg);
        }
        p.setPen(theme::color(theme::C::border));
        p.drawLine(0, mid, w, mid);
        return;
    }

    // Có hiển thị vùng IN/OUT không? Chỉ khi đang ở chế độ cắt (interactive) hoặc
    // bài thực sự có điểm cắt — tránh vạch thừa ở 2 mép trên trang phát bình thường.
    const bool showTrim = m_interactive || m_inMs > 0 || m_outMs >= 0;

    // vùng ngoài in/out mờ đi
    int x0 = 0, x1 = w;
    if (m_lenMs > 0 && showTrim) {
        x0 = msToX(m_inMs);
        x1 = m_outMs >= 0 ? msToX(m_outMs) : w;
        QColor outside = theme::color(theme::C::bg0); // vùng ngoài IN/OUT: phủ tối
        outside.setAlpha(150);
        p.fillRect(0, 0, x0, h, outside);
        p.fillRect(x1, 0, w - x1, h, outside);
    }

    // Vị trí đang chạy -> chia sóng thành ĐÃ PHÁT (trái, sáng) / CHƯA PHÁT (phải, mờ).
    const int headX = (m_lenMs > 0) ? qBound(0, msToX(m_tMs), w) : -1;

    // nền mờ tô phần đã phát (hiện rõ ở khoảng trống trên/dưới cột sóng)
    if (headX > 0) {
        QColor played = theme::color(theme::C::armed);
        played.setAlpha(20);
        p.fillRect(0, 0, headX, h, played);
    }

    // sóng — map kBuckets bucket sang từng cột pixel. Chừa ~13% đệm trên/dưới.
    const int n = m_peaks.size();
    const int maxBar = qMax(1, int((mid - 2) * kAmpScale));
    const QColor cPlayed = theme::color(theme::C::armedHover);    // đã phát — sáng
    const QColor cAhead = theme::color(theme::C::waveAhead);     // chưa phát — mờ tối
    const QColor cUndecoded = theme::color(theme::C::waveUndecoded); // chưa phân tích xong
    for (int x = 0; x < w; ++x) {
        const int b = qMin(n - 1, int(qint64(x) * n / qMax(1, w)));
        const float v = m_peaks[b];
        const bool decoded = m_decodeDone || (double(x) / w <= m_progress + 0.001);
        p.setPen(Qt::NoPen);
        if (!decoded)
            p.setBrush(cUndecoded);
        else
            p.setBrush(headX >= 0 && x <= headX ? cPlayed : cAhead);
        const int bar = qMax(1, int(v * maxBar));
        p.drawRect(x, mid - bar, 1, bar * 2);
    }

    // đang phân tích: thanh tiến trình + %
    if (!m_decodeDone && m_analyzing) {
        const int px = int(m_progress * w);
        p.setPen(QPen(theme::color(theme::C::warn), 1));
        p.drawLine(px, 0, px, h);
        p.fillRect(0, h - 3, px, 3, theme::color(theme::C::warn));
        p.setPen(theme::color(theme::C::textDim));
        p.drawText(rect().adjusted(0, 0, -8, -4), Qt::AlignRight | Qt::AlignBottom,
                   QCoreApplication::translate("Waveform", "Đang phân tích… %1%").arg(int(m_progress * 100)));
    }

    // tay nắm IN / OUT (ẩn khi phát bình thường không cắt)
    if (m_lenMs > 0 && showTrim) {
        p.setPen(QPen(theme::color(theme::C::armed), 2));
        p.drawLine(x0, 0, x0, h);
        const int xoR = qBound(1, x1, w - 1);
        p.setPen(QPen(theme::color(theme::C::go), 2));
        p.drawLine(xoR, 0, xoR, h);
        if (m_interactive) {
            p.setPen(Qt::NoPen);
            p.setBrush(theme::color(theme::C::armed));
            p.drawRect(x0 - 3, 0, 6, 11);
            p.drawRect(x0 - 3, h - 11, 6, 11);
            p.setBrush(theme::color(theme::C::go));
            p.drawRect(qMin(xoR, w - 6) - 3, 0, 6, 11);
            p.drawRect(qMin(xoR, w - 6) - 3, h - 11, 6, 11);
        }
    }

    // playhead
    if (m_lenMs > 0) {
        const int px = msToX(m_tMs);
        p.setPen(QPen(theme::color(theme::C::live), 2));
        p.drawLine(px, 0, px, h);
    }
}
