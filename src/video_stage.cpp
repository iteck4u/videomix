#include "video_stage.h"

#include "media_engine.h"
#include "stage_compositor.h"

#include <QPropertyAnimation>
#include <QVBoxLayout>

VideoStage::VideoStage(libvlc_instance_t *sharedVlc, QWidget *parent)
    : QWidget(parent)
{
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    m_comp = new StageCompositor(this);
    lay->addWidget(m_comp);

    m_engA = new MediaEngine(this, sharedVlc);
    m_engB = new MediaEngine(this, sharedVlc);

    for (MediaEngine *e : {m_engA, m_engB})
        connect(e, &MediaEngine::errorOccurred, this, &VideoStage::errorOccurred);

    connect(m_engA, &MediaEngine::positionChanged, this, [this](qint64 t, qint64 l) {
        if (m_liveValid && m_activeIsA)
            onLivePosition(t, l);
    });
    connect(m_engB, &MediaEngine::positionChanged, this, [this](qint64 t, qint64 l) {
        if (m_liveValid && !m_activeIsA)
            onLivePosition(t, l);
    });
    // BUG 2 — lớp phòng thủ THỨ HAI: endReached (libVLC tự báo hết media
    // THẬT) TRƯỚC ĐÂY gọi thẳng signalCueEnded() mà KHÔNG hề xem cờ
    // m_liveCue.loop. Nguyên nhân chính đã sửa ở onLivePosition() (biên an
    // toàn 400ms), nhưng nếu vì lý do gì đó (clip cực ngắn, máy chậm…)
    // onLivePosition() vẫn không kịp seek trước khi libVLC tự Ended, endReached
    // PHẢI tôn trọng loop giống hệt onLivePosition() thay vì luôn coi là hết
    // bài — nếu không, control_window coi đó như "next" (không có nhánh loop
    // riêng ở đó) -> hết cue kế -> doStop() -> Lặp đứng im.
    connect(m_engA, &MediaEngine::endReached, this, [this]() {
        if (!m_liveValid || !m_activeIsA)
            return;
        if (m_liveCue.loop) {
            liveEngine()->seek(m_liveCue.inPointMs > 0 ? m_liveCue.inPointMs : 0);
            return;
        }
        signalCueEnded();
    });
    connect(m_engB, &MediaEngine::endReached, this, [this]() {
        if (!m_liveValid || m_activeIsA)
            return;
        if (m_liveCue.loop) {
            liveEngine()->seek(m_liveCue.inPointMs > 0 ? m_liveCue.inPointMs : 0);
            return;
        }
        signalCueEnded();
    });
    // Đổi trạng thái phát/dừng THẬT của player đang live -> báo ra ngoài (để nút
    // toggle tự cập nhật icon, kể cả khi video tự hết / lỗi).
    connect(m_engA, &MediaEngine::playingChanged, this, [this](bool p) {
        if (m_liveValid && m_activeIsA)
            emit livePlayingChanged(p);
    });
    connect(m_engB, &MediaEngine::playingChanged, this, [this](bool p) {
        if (m_liveValid && !m_activeIsA)
            emit livePlayingChanged(p);
    });

    m_xfade = new QPropertyAnimation(m_comp, "mix", this);
}

MediaEngine *VideoStage::idleEngine() const { return m_activeIsA ? m_engB : m_engA; }
MediaEngine *VideoStage::liveEngine() const { return m_activeIsA ? m_engA : m_engB; }

void VideoStage::playCue(const Cue &cue, double xfadeSec, qint64 startMs)
{
    ++m_dbgPlayCueCount;
    MediaEngine *outgoing = m_liveValid ? liveEngine() : nullptr;
    MediaEngine *incoming = idleEngine();

    m_xfade->stop();
    QObject::disconnect(m_xfadeConn); // stop() KHÔNG phát finished -> lambda cũ còn nối, phải ngắt tay
    m_livePaused = false;
    m_cueEndSignalled = false; // cue mới -> cho phép phát cueEnded lại

    // Nếu lần crossfade TRƯỚC bị cắt ngang (m_xfade->stop() KHÔNG phát 'finished'
    // -> lambda dừng outgoing không chạy), player đó vẫn kêu tiếng ngầm -> "player
    // mồ côi". Dừng nó ngay ở đây trước khi tái sử dụng engine.
    if (m_fadingOut)
        m_fadingOut->stop();
    m_fadingOut = nullptr;

    // Nguồn capture (DirectShow) là exclusive: KHÔNG crossfade với nó, và phải
    // nhả nguồn cũ TRƯỚC khi mở nguồn mới (kể cả khi mở lại cùng 1 card).
    const bool captureInvolved = cue.isCapture() || m_liveCue.isCapture();
    if (captureInvolved && outgoing)
        outgoing->stop();

    incoming->setVolume(m_muted ? 0 : m_volume);
    if (cue.isCapture())
        incoming->openCapture(cue.captureVideoDev, cue.captureAudioDev);
    else
        incoming->open(cue.filePath, startMs >= 0 ? startMs : (cue.inPointMs > 0 ? cue.inPointMs : -1));
    // Card âm thanh đã chọn phải theo cue mới (libVLC reset aout khi nạp media).
    if (!m_audioDevId.isEmpty())
        incoming->setOutputDevice(m_audioDevId);
    m_comp->setGeometryIn(cue);

    const bool doFade = outgoing && xfadeSec > 0.05 && !captureInvolved;
    if (doFade) {
        // Chỉ VIDEO fade (opacity). Tiếng thì CẮT ngay: hạ âm lượng outgoing về 0
        // để không bao giờ nghe 2 luồng chồng nhau trong lúc chuyển cảnh.
        outgoing->setVolume(0);
        m_fadingOut = outgoing;
        m_comp->setGeometryOut(m_liveCue);
        m_comp->setSources(outgoing, incoming);
        m_comp->setMix(0.0);
        m_xfade->setDuration(int(xfadeSec * 1000));
        m_xfade->setStartValue(0.0);
        m_xfade->setEndValue(1.0);
        m_xfadeConn = connect(
            m_xfade, &QPropertyAnimation::finished, this,
            [this, outgoing, incoming, cue]() {
                outgoing->stop();
                if (m_fadingOut == outgoing)
                    m_fadingOut = nullptr;
                m_comp->setSources(incoming, nullptr);
                m_comp->setGeometryOut(cue);
                m_comp->setMix(1.0);
            },
            Qt::SingleShotConnection);
        m_xfade->start();
    } else {
        m_comp->setSources(incoming, nullptr);
        m_comp->setGeometryOut(cue);
        m_comp->setMix(1.0);
        if (outgoing)
            outgoing->stop();
    }

    m_activeIsA = !m_activeIsA;
    m_liveValid = true;
    m_liveCue = cue;

    emit debugState(QStringLiteral("playCue: A.playing=%1 B.playing=%2 · live=%3 · fadeOut=%4")
                        .arg(m_engA->isPlaying()).arg(m_engB->isPlaying())
                        .arg(m_activeIsA ? "A" : "B")
                        .arg(m_fadingOut == m_engA ? "A" : (m_fadingOut == m_engB ? "B" : "-")));
}

void VideoStage::stopStage()
{
    m_xfade->stop();
    QObject::disconnect(m_xfadeConn);
    m_fadingOut = nullptr;
    m_livePaused = false;
    m_cueEndSignalled = true; // đã dừng -> chặn cueEnded phát thêm
    m_liveValid = false;      // đặt TRƯỚC khi stop() để positionChanged(0,0) không lọt vào onLivePosition
    m_engA->stop();
    m_engB->stop();
    m_comp->setSources(nullptr, nullptr);
    m_comp->update();
}

void VideoStage::seekLive(qint64 ms)
{
    if (m_liveValid)
        liveEngine()->seek(ms);
}

void VideoStage::togglePauseLive()
{
    setLivePaused(!m_livePaused);
}

bool VideoStage::isLivePlaying() const
{
    return m_liveValid && liveEngine()->isPlaying();
}

void VideoStage::setLivePaused(bool paused)
{
    if (!m_liveValid)
        return;
    m_livePaused = paused;
    // Chỉ tác động lên ĐÚNG player đang live (liveEngine() bám theo m_activeIsA).
    if (paused)
        liveEngine()->pause();
    else
        liveEngine()->play();

    emit debugState(QStringLiteral("setLivePaused(%1): live=%2 · A.playing=%3 B.playing=%4")
                        .arg(paused ? 1 : 0)
                        .arg(m_activeIsA ? "A" : "B")
                        .arg(m_engA->isPlaying())
                        .arg(m_engB->isPlaying()));
}

void VideoStage::setBlackout(bool on) { m_comp->setBlackout(on); }
bool VideoStage::isBlackout() const { return m_comp->isBlackout(); }

void VideoStage::setVolume(int percent)
{
    m_volume = percent;
    if (!m_muted && m_liveValid)
        liveEngine()->setVolume(percent);
}

void VideoStage::setMuted(bool muted)
{
    m_muted = muted;
    if (m_liveValid)
        liveEngine()->setVolume(muted ? 0 : m_volume);
}

QList<QPair<QByteArray, QString>> VideoStage::audioOutputDevices() const
{
    return m_engA->outputDevices();
}

void VideoStage::setAudioOutputDevice(const QByteArray &id)
{
    m_audioDevId = id;
    // Áp cho cả 2 engine (A/B) — cái nào đang có player sẽ đổi ngay, không dừng phát.
    m_engA->setOutputDevice(id);
    m_engB->setOutputDevice(id);
}

void VideoStage::applyLiveGeometry(const Cue &cue)
{
    m_liveCue = cue;
    m_comp->setGeometryOut(cue);
}

qint64 VideoStage::liveTimeMs() const { return m_liveValid ? liveEngine()->time() : 0; }
qint64 VideoStage::liveLengthMs() const { return m_liveValid ? liveEngine()->length() : 0; }

QString VideoStage::liveInfoLine() const
{
    if (!m_liveValid)
        return QStringLiteral("—");
    const QSize s = liveEngine()->frameSize();
    const double f = liveEngine()->fps();
    QString info;
    if (s.width() > 0)
        info = QString("%1×%2").arg(s.width()).arg(s.height());
    if (f > 0.1)
        info += (info.isEmpty() ? "" : "  ·  ") + QString::number(f, 'f', f < 10 ? 2 : 0) + " fps";
    return info.isEmpty() ? QStringLiteral("—") : info;
}

void VideoStage::onLivePosition(qint64 t, qint64 len)
{
    // BUG 2 (Lặp cue video chỉ chạy 1 lần rồi đứng im) — nguyên nhân THẬT (đo
    // bằng log tạm, không đoán): vị trí phát trả về từ libVLC nhảy bước khá
    // thô cho clip ngắn/keyframe thưa (quan sát thực tế ~300ms/bước ở clip
    // test 5s) — biên an toàn "gần hết" cũ (40ms, còn nhỏ hơn CẢ chu kỳ poll
    // 120ms) gần như KHÔNG BAO GIỜ trúng đúng lúc: giá trị cuối cùng trước
    // khi hết bài luôn còn cách hết bài xa hơn 40ms, nên seek() lặp ở đây
    // không kịp chạy — libVLC tự chuyển state Ended trước, và Ended tự nhiên
    // đó không tôn trọng cờ loop (khiến cueEnded bắn nhầm / player đứng im).
    // Tăng biên lên 400ms (thoải mái hơn cả bước nhảy vị trí quan sát được)
    // để lần cập nhật vị trí GẦN CUỐI CÙNG luôn rơi vào cửa sổ này, đảm bảo
    // seek() luôn thắng cuộc đua trước khi libVLC tự báo Ended.
    const bool hasOut = m_liveCue.outPointMs >= 0;
    const qint64 outAt = hasOut ? m_liveCue.outPointMs : len;
    if (outAt > 0) {
        if (m_liveCue.loop) {
            // Biên 400ms chỉ cần khi lặp tới HẾT FILE (đua với Ended). Có out-point giữa
            // file thì không có Ended để đua -> seek đúng lúc tới out-point.
            const qint64 margin = hasOut ? 0 : 400;
            if (t >= outAt - margin)
                liveEngine()->seek(m_liveCue.inPointMs > 0 ? m_liveCue.inPointMs : 0);
        } else if (hasOut && t >= outAt) {
            signalCueEnded();
            return;
        }
        // Không lặp + chạy hết file: KHÔNG cắt sớm, để endReached tự báo hết.
    }
    emit positionChanged(t, len);
}

// cueEnded chỉ được phát MỘT LẦN cho mỗi cue — nếu không, khi player đứng yên ở
// cuối bài, poll (120ms) hoặc positionChanged(0,0) lúc stop sẽ bắn cueEnded liên
// tục -> handler gọi doStop() lặp -> log "Đã dừng." spam mỗi giây.
void VideoStage::signalCueEnded()
{
    if (m_cueEndSignalled)
        return;
    m_cueEndSignalled = true;
    emit cueEnded();
}
