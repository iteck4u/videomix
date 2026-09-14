// Thanh tiến trình tua cho trang Âm thanh — đặt ngay dưới waveform, cùng bề rộng.
// Phần đã phát tô GRADIENT nhạt->đậm dần về phía chấm tròn (playhead); phần chưa
// phát là rãnh mờ. Click nhảy tới, kéo chấm tròn để tua mượt. Dùng CHUNG hàm
// seek với waveform (AudioPage::seekAudio) nên 2 nơi không bao giờ lệch nhau.
#pragma once

#include <QWidget>

class SeekBar : public QWidget
{
    Q_OBJECT
public:
    explicit SeekBar(QWidget *parent = nullptr);

    // len > 0: đặt độ dài; len == 0: xoá (thanh trống); len < 0: giữ nguyên độ dài.
    void setPlayhead(qint64 timeMs, qint64 lengthMs);
    qint64 timeMs() const { return m_t; }
    qint64 lengthMs() const { return m_len; }

signals:
    void seekRequested(qint64 ms); // phát liên tục khi bấm/kéo (kể cả lúc thả)
    void seekPressed();
    void seekReleased();

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;

private:
    qint64 xToMs(int x) const;
    int msToX(qint64 ms) const;
    void seekToX(int x);

    qint64 m_t = 0;
    qint64 m_len = 0;
    bool m_drag = false;

    static constexpr int kKnobR = 7;
    static constexpr int kGroove = 6;
};
