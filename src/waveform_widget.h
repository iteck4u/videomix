// Waveform tĩnh: phân tích PCM 1 lần bằng ffmpeg (WaveformAnalyzer, thread nền),
// vẽ bằng QPainter.
// - Vẽ DẦN khi analyzer đẩy tiến độ (không đứng ở "đang phân tích", UI không đơ).
// - CACHE ra đĩa: mở lại cùng file là hiện tức thì, không phân tích lại.
// - Có vạch playhead + vùng in/out. Bấm để tua; chế độ tương tác kéo 2 tay nắm.
#pragma once

#include <QElapsedTimer>
#include <QVector>
#include <QWidget>

class WaveformAnalyzer;
class QThread;

class WaveformWidget : public QWidget
{
    Q_OBJECT
public:
    explicit WaveformWidget(QWidget *parent = nullptr);
    ~WaveformWidget() override;

    void load(const QString &filePath);
    void clearWave();
    void setPlayhead(qint64 timeMs, qint64 lengthMs);
    void setTrim(qint64 inMs, qint64 outMs); // outMs < 0 = đến hết
    void setInteractive(bool on);            // bật kéo tay nắm IN/OUT
    qint64 playheadMs() const { return m_tMs; }

signals:
    void sampleRateKnown(int hz);
    void seekRequested(qint64 ms);
    void seekPressed();  // bắt đầu kéo tua trên waveform
    void seekReleased(); // thả tay
    void inChanged(qint64 ms);
    void outChanged(qint64 ms);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;

private:
    enum Drag { DragNone, DragSeek, DragIn, DragOut };
    qint64 xToMs(int x) const;
    int msToX(qint64 ms) const;

    void ensureAnalyzer();
    void normalizeAndCache();

    static QString cacheFileFor(const QString &mediaPath);
    bool loadFromCache(const QString &mediaPath);
    void saveToCache(const QString &mediaPath) const;

    static constexpr int kBuckets = 800;
    // Hệ số vẽ biên độ: đỉnh cột chỉ cao ~75-82% khung -> chừa đệm ~15-18% trên/dưới.
    static constexpr float kAmpScale = 0.82f;

    QThread *m_thread = nullptr;
    WaveformAnalyzer *m_analyzer = nullptr;

    QString m_err;
    QString m_curFile;

    QVector<float> m_peaks;      // kBuckets giá trị 0..1
    double m_progress = 0.0;     // 0..1
    bool m_decodeDone = false;
    bool m_analyzing = false;
    int m_sampleRate = 0;

    bool m_ready = false;        // có gì đó để vẽ
    bool m_interactive = false;
    Drag m_drag = DragNone;
    qint64 m_tMs = 0, m_lenMs = 0;
    qint64 m_inMs = 0, m_outMs = -1;
    int m_token = 0;
    QElapsedTimer m_repaintClock;
    QElapsedTimer m_loadClock; // TẠM: đo thời gian phân tích
};
