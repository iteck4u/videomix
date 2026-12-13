// Modal ⚙ cho 1 bài: âm lượng riêng, điểm vào/ra, fade in/out, xử lý khi hết bài.
// Có waveform kéo được 2 tay nắm IN/OUT + dòng tóm tắt trực quan + hướng dẫn.
#pragma once

#include "track.h"

#include <QDialog>

class MediaEngine;
class WaveformWidget;
class QLabel;
class QLineEdit;
class QPushButton;
class QSlider;

class TrackSettingsDialog : public QDialog
{
    Q_OBJECT
public:
    // defFadeInMs/defFadeOutMs: "Fade mặc định" của playlist — hiển thị khi bài
    // chưa chỉnh riêng (fadeInMs/fadeOutMs == -1). Bấm "Xong" = coi như đã chỉnh
    // riêng (kể cả không đổi gì) -> từ đó không theo mặc định nữa.
    TrackSettingsDialog(const Track &track, const QString &globalEnd, qint64 defFadeInMs,
                        qint64 defFadeOutMs, QWidget *parent = nullptr);
    ~TrackSettingsDialog() override;

    Track result() const { return m_t; }

private:
    void updateLabels();
    QString fmt(qint64 ms) const;
    void setEnd(const QString &v);

    Track m_t;
    QString m_globalEnd;
    MediaEngine *m_prev = nullptr;
    WaveformWidget *m_wave = nullptr;
    QSlider *m_scrub = nullptr;
    QPushButton *m_playBtn = nullptr;
    QLabel *m_timeLbl = nullptr;
    QLabel *m_summary = nullptr;
    QSlider *m_vol = nullptr;
    QLabel *m_volLbl = nullptr;
    QLineEdit *m_inEdit = nullptr;
    QLineEdit *m_outEdit = nullptr;
    QLineEdit *m_chorusEdit = nullptr; // điểm điệp khúc (nút "Điệp khúc" ở trang chính nhảy tới)
    QMetaObject::Connection m_primeConn;
    bool m_primed = false;
    QSlider *m_fadeIn = nullptr;
    QSlider *m_fadeOut = nullptr;
    QLabel *m_fadeInLbl = nullptr;
    QLabel *m_fadeOutLbl = nullptr;
    QPushButton *m_endDef = nullptr;
    QPushButton *m_endNext = nullptr;
    QPushButton *m_endLoop = nullptr;
    QPushButton *m_endStop = nullptr;
    bool m_scrubbing = false;
};
