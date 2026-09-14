// Modal ⚙: cắt điểm vào/ra + crop/scale (fit, zoom, dịch ngang/dọc) cho 1 cue
// video, có khung xem trước libVLC áp dụng ngay.
#pragma once

#include "cue.h"

#include <QDialog>

struct libvlc_instance_t;
class MediaEngine;
class SeekBar;
class StageCompositor;
class QLabel;
class QPushButton;
class QSlider;

class CueSettingsDialog : public QDialog
{
    Q_OBJECT
public:
    CueSettingsDialog(libvlc_instance_t *sharedVlc, const Cue &cue,
                      const QString &globalEnd = QStringLiteral("next"), QWidget *parent = nullptr);
    ~CueSettingsDialog() override;

    Cue result() const { return m_cue; }
    bool dbgPlaying() const; // TẠM: kiểm tra modal không tự phát

private:
    void applyGeometryToPreview();
    void updateLabels();
    void setEnd(const QString &v); // "" = theo mặc định chung
    QString fmt(qint64 ms) const;

    Cue m_cue;
    QString m_globalEnd;
    MediaEngine *m_prev = nullptr;
    StageCompositor *m_comp = nullptr;

    SeekBar *m_scrub = nullptr;         // thanh tua dùng CHUNG (gradient + chấm tròn)
    QPushButton *m_playBtn = nullptr;   // ▶ Nghe / ⏸ Tạm dừng — mặc định KHÔNG tự phát
    QMetaObject::Connection m_primeConn;
    bool m_primed = false;
    QLabel *m_timeLbl = nullptr;
    QLabel *m_inLbl = nullptr;
    QLabel *m_outLbl = nullptr;
    QPushButton *m_fitContain = nullptr;
    QPushButton *m_fitCover = nullptr;
    QPushButton *m_fitStretch = nullptr; // "Widescreen" — lấp đầy, giãn hình, không crop
    QPushButton *m_endDef = nullptr;   // "Khi cue này hết": ↩ Theo mặc định
    QPushButton *m_endNext = nullptr;  // ⏭ Kế tiếp
    QPushButton *m_endLoop = nullptr;  // 🔁 Lặp
    QPushButton *m_endStop = nullptr;  // ⏹ Dừng
    QSlider *m_zoom = nullptr;
    QSlider *m_scaleX = nullptr;
    QSlider *m_scaleY = nullptr;
    QSlider *m_panX = nullptr;
    QSlider *m_panY = nullptr;
    QLabel *m_zoomLbl = nullptr;
    QLabel *m_scaleXLbl = nullptr;
    QLabel *m_scaleYLbl = nullptr;
    QLabel *m_panXLbl = nullptr;
    QLabel *m_panYLbl = nullptr;
    bool m_scrubbing = false;
};
