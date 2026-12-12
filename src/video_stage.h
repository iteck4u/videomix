// Sân khấu video: 2 MediaEngine A/B + 1 StageCompositor vẽ chồng để crossfade
// thật giữa 2 luồng. Dùng chung cho khung xem trước và cửa sổ trình chiếu.
#pragma once

#include "cue.h"

#include <QList>
#include <QPair>
#include <QWidget>

struct libvlc_instance_t;
class MediaEngine;
class StageCompositor;
class QPropertyAnimation;

class VideoStage : public QWidget
{
    Q_OBJECT
public:
    explicit VideoStage(libvlc_instance_t *sharedVlc, QWidget *parent = nullptr);

    // startMs >= 0: bắt đầu ở vị trí này (mở màn 2 giữa chừng); -1 = theo in-point của cue.
    void playCue(const Cue &cue, double xfadeSec, qint64 startMs = -1);
    int dbgPlayCueCount() const { return m_dbgPlayCueCount; } // TẠM: đếm số lần mở cue thật
    void dbgForceCueEnd() { signalCueEnded(); }               // TẠM: ép phát cueEnded để test endBehavior
    void stopStage();
    void seekLive(qint64 ms);
    void togglePauseLive();
    void setLivePaused(bool paused); // pause/resume ĐÚNG player đang live (A hoặc B)
    bool isLivePaused() const { return m_livePaused; }
    bool isLivePlaying() const;      // trạng thái THẬT của player đang live
    void setBlackout(bool on);
    bool isBlackout() const;
    bool isLive() const { return m_liveValid; }

    void setVolume(int percent);
    void setMuted(bool muted);
    void applyLiveGeometry(const Cue &cue); // cập nhật fit/zoom/pan cho cue đang live

    // Card âm thanh: liệt kê (từ engine A) + chọn. Thiết bị được NHỚ và áp lại cho
    // cả A/B mỗi lần playCue mở cue mới.
    QList<QPair<QByteArray, QString>> audioOutputDevices() const;
    void setAudioOutputDevice(const QByteArray &id);
    QByteArray audioOutputDevice() const { return m_audioDevId; }

    qint64 liveTimeMs() const;
    qint64 liveLengthMs() const;
    Cue liveCue() const { return m_liveCue; }
    QString liveInfoLine() const;   // "1920×1080 · 25 fps"

signals:
    void positionChanged(qint64 timeMs, qint64 lengthMs);
    void cueEnded();
    void errorOccurred(const QString &message);
    void livePlayingChanged(bool playing); // player đang live đổi trạng thái phát/dừng (kể cả tự hết)
    void debugState(const QString &line);  // TẠM: soi số player đang chạy (Bước 1)

private:
    MediaEngine *idleEngine() const;
    MediaEngine *liveEngine() const;
    void onLivePosition(qint64 t, qint64 len);
    void signalCueEnded(); // phát cueEnded tối đa 1 lần / cue

    MediaEngine *m_engA = nullptr;
    MediaEngine *m_engB = nullptr;
    MediaEngine *m_fadingOut = nullptr; // player đang fade ra — PHẢI được stop() dù fade bị cắt ngang
    StageCompositor *m_comp = nullptr;
    QPropertyAnimation *m_xfade = nullptr;
    QMetaObject::Connection m_xfadeConn; // lambda 'finished' của lần fade hiện tại (ngắt khi fade bị cắt)

    bool m_activeIsA = true;
    bool m_liveValid = false;
    bool m_livePaused = false;
    bool m_cueEndSignalled = false;
    int m_dbgPlayCueCount = 0;
    bool m_muted = false;
    int m_volume = 80;
    QByteArray m_audioDevId; // "" = mặc định hệ thống
    Cue m_liveCue;
};
