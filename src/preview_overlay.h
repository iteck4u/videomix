// Khung XEM TRƯỚC kiểu Preview/Program broadcast: cửa sổ NỔI kéo-thả/resize tự do
// trong toàn trang Video (không giới hạn trong khung stage), viền cam để phân biệt
// với "live" (đỏ). Engine libVLC RIÊNG, độc lập hoàn toàn với engine đang phát live.
// Mặc định câm; có thanh mức âm thanh chạy theo PCM thật + nút unmute nghe thử.
// Cue capture -> không xem trước. Vị trí/kích thước do người dùng kéo chỉnh được
// GIỮ NGUYÊN cho các lần mở sau trong cùng phiên (widget sống suốt vòng đời app,
// hide()/show() không tự reset geometry — chỉ đặt 1 lần mặc định ở lần mở đầu).
#pragma once

#include "cue.h"

#include <QWidget>

struct libvlc_instance_t;
class MediaEngine;
class StageCompositor;
class AudioMeter;
class QLabel;
class QPushButton;
class SeekBar;

class PreviewOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit PreviewOverlay(libvlc_instance_t *sharedVlc, QWidget *parent = nullptr);

    void showCue(const Cue &cue); // mở/đổi nội dung xem trước
    void closeOverlay();          // ✕ : dừng engine + ẩn

    // --- TẠM: tự kiểm tra bug bật/tắt tiếng ---
    void dbgToggleMute();
    bool dbgErrorShown() const;   // banner "Không xem trước được" đang hiện?
    bool dbgVideoShown() const;
    QRect dbgGeometry() const { return geometry(); } // TẠM: soi vị trí/kích thước đang giữ

signals:
    void closed(); // người dùng bấm ✕

protected:
    // Kéo-thả (title bar) + resize tự do (rê sát mép/góc) — widget con (nút, seek
    // bar...) tự nuốt click của nó nên các hàm này chỉ nhận sự kiện rơi vào phần
    // NỀN của PreviewOverlay (viền + thanh tiêu đề), không tranh chấp gì với chúng.
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;

private:
    enum class DragMode {
        None, Move, ResizeL, ResizeR, ResizeT, ResizeB, ResizeTL, ResizeTR, ResizeBL, ResizeBR
    };
    DragMode hitTest(const QPoint &p) const;
    void updateCursorFor(const QPoint &p);
    void applyInitialGeometryOnce();

    QString tc(qint64 ms) const;
    void updateTimecodes(qint64 t, qint64 len);

    MediaEngine *m_eng = nullptr;
    StageCompositor *m_comp = nullptr;
    AudioMeter *m_meter = nullptr;
    QWidget *m_bar = nullptr;     // thanh tiêu đề — vùng để KÉO cửa sổ
    QLabel *m_title = nullptr;
    QLabel *m_noPrev = nullptr;   // "Không xem trước được nguồn trực tiếp"
    QLabel *m_tcCur = nullptr;
    QLabel *m_tcTotal = nullptr;
    QLabel *m_tcRemain = nullptr;
    QPushButton *m_playBtn = nullptr;
    QPushButton *m_muteBtn = nullptr;
    SeekBar *m_seek = nullptr;

    Cue m_cue;
    bool m_scrubbing = false;
    bool m_playing = false;
    qint64 m_inMs = 0;

    bool m_everShown = false; // đặt geometry mặc định đúng 1 lần ở lần mở đầu tiên
    DragMode m_dragMode = DragMode::None;
    QPoint m_dragStartMouse;
    QRect m_dragStartGeom;
};
