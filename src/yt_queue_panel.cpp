#include "yt_queue_panel.h"
#include "app_icons.h"

#include "app_state.h"
#include "yt_util.h"
#include "youtube_panel.h"

#include <QContextMenuEvent>
#include <QEvent>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPixmap>
#include <QPushButton>
#include <QSlider>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>

YtQueuePanel::YtQueuePanel(AppState *state, YoutubePanel *preview, QWidget *parent)
    : QWidget(parent), m_state(state), m_preview(preview)
{
    m_net = new QNetworkAccessManager(this);

    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(10, 10, 10, 12);
    v->setSpacing(8);

    // B1: Live Monitor — mirror RIÊNG của video đang live ở màn chiếu, tách
    // khỏi m_preview để VJ vẫn duyệt/tìm bài tiếp theo được trong lúc bài
    // hiện tại đang phát (trước đây playItem() gọi m_preview->loadDirect()
    // vô điều kiện -> chiếm mất khung duyệt duy nhất mỗi khi có bài live).
    m_liveView = new QLabel(this);
    m_liveView->setFixedHeight(150);
    m_liveView->setStyleSheet("background:#000; border:1px solid #262B33; border-radius:4px;"
                              " color:#4a5058; font-size:11px;");
    m_liveView->setAlignment(Qt::AlignCenter);
    m_liveView->setText(QStringLiteral("LIVE MONITOR"));
    m_liveView->hide(); // mặc định ẩn, chỉ hiện khi có bài đang live ra màn chiếu
    v->addWidget(m_liveView);

    v->addWidget(new QLabel(QStringLiteral("Thêm video YouTube")));
    m_url = new QLineEdit;
    m_url->setPlaceholderText(QStringLiteral("Dán link YouTube hoặc ID…"));
    v->addWidget(m_url);
    auto *addRow = new QHBoxLayout;
    auto *addBtn = new QPushButton(QStringLiteral("Thêm vào hàng chờ"));
    addBtn->setObjectName("primaryBtn");
    setUiIcon(addBtn, "plus");
    auto *browseBtn = new QPushButton(QStringLiteral("Duyệt YouTube"));
    setUiIcon(browseBtn, "tv");
    addRow->addWidget(addBtn, 1);
    addRow->addWidget(browseBtn);
    v->addLayout(addRow);

    m_list = new QListWidget;
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    v->addWidget(m_list, 1);

    // KHÔNG có cụm transport riêng ở đây nữa — dùng CHUNG thanh điều khiển dưới
    // video của control_window (◄CUE · PHÁT/DỪNG · STOP · CUE► · GO) để tránh 2
    // bộ nút trùng chức năng. Panel này chỉ giữ danh sách + "Khi hết video".
    auto *ebRow = new QHBoxLayout;
    ebRow->addWidget(new QLabel(QStringLiteral("Khi hết video:")));
    m_endNext = new QPushButton(QStringLiteral("Kế tiếp"));
    m_endLoop = new QPushButton(QStringLiteral("Lặp"));
    m_endStop = new QPushButton(QStringLiteral("Dừng"));
    setUiIcon(m_endNext, "skip-forward", 16);
    setUiIcon(m_endLoop, "refresh-cw", 16);
    setUiIcon(m_endStop, "square", 16);
    for (auto *b : {m_endNext, m_endLoop, m_endStop}) {
        b->setCheckable(true);
        ebRow->addWidget(b);
    }
    v->addLayout(ebRow);

    // ---- wiring ----
    connect(addBtn, &QPushButton::clicked, this, &YtQueuePanel::addByLink);
    connect(m_url, &QLineEdit::returnPressed, this, &YtQueuePanel::addByLink);
    connect(browseBtn, &QPushButton::clicked, this, [this]() {
        m_preview->browse();
        emit browseStarted(); // -> Program Monitor chuyển sang hiện trang duyệt
        emit status(QStringLiteral("YouTube: đang mở trang duyệt — bấm/chuột phải 1 video để thêm."), false);
    });
    connect(m_endNext, &QPushButton::clicked, this, [this]() { setEndBehavior("next"); });
    connect(m_endLoop, &QPushButton::clicked, this, [this]() { setEndBehavior("loop"); });
    connect(m_endStop, &QPushButton::clicked, this, [this]() { setEndBehavior("stop"); });

    // Dòng hàng chờ dùng setItemWidget -> QListWidget KHÔNG nhận click/dblclick;
    // bắt trực tiếp trên từng dòng qua eventFilter (xem eventFilter()).

    m_pulse = new QTimer(this);
    m_pulse->setInterval(560);
    connect(m_pulse, &QTimer::timeout, this, [this]() {
        if (!m_liveRow)
            return;
        m_pulseOn = !m_pulseOn;
        m_liveRow->setStyleSheet(
            QStringLiteral("#ytRow{background:#22161a; border-left:3px solid %1; border-radius:5px;}")
                .arg(m_pulseOn ? QStringLiteral("#ff7a5f") : QStringLiteral("#E8432E")));
    });

    // Người dùng tua/phát/dừng ngay trên trang youtube.com trong khung xem
    // trước -> đồng bộ sang màn chiếu. CHỈ áp dụng khi m_preview THẬT SỰ đang
    // mirror video live, tức khi màn chiếu CHƯA mở (chế độ test) — kể từ B1,
    // lúc màn chiếu ĐANG mở thì m_preview dùng để duyệt/tìm bài khác, tương
    // tác trên đó (tua/phát/dừng video KHÁC đang xem) KHÔNG được phép forward
    // sang màn chiếu nữa (trước đây sẽ vô tình đá lệnh sai video vào bài đang
    // live). Khi màn chiếu đang mở, progress/play-state THẬT đến từ
    // syncProgressFromOutput()/syncPlayingFromOutput() (nối từ OutputWindow).
    connect(m_preview, &YoutubePanel::seekedByUser, this, [this](double c) {
        if (m_outputOpen)
            return;
        m_cur = c;
        emit progress(m_cur, m_dur);
    });

    connect(m_preview, &YoutubePanel::positionChanged, this, [this](double c, double d) {
        if (m_outputOpen)
            return;
        m_cur = c;
        if (d > 1)
            m_dur = d;
        emit progress(m_cur, m_dur);
    });
    connect(m_preview, &YoutubePanel::playingChanged, this, [this](bool p) {
        if (m_outputOpen)
            return;
        m_playing = p;
        updatePlayIcon();
    });
    connect(m_preview, &YoutubePanel::ended, this, [this]() {
        if (m_outputOpen)
            return; // màn chiếu đang mở -> "hết video" đến từ syncEndedFromOutput() (m_yt thật)
        handleEnded();
    });
    connect(m_preview, &YoutubePanel::addFromPageRequested, this,
            [this](const QString &id, const QString &title) { addToQueue(id, title, false); });
    connect(m_preview, &YoutubePanel::pickFromPageRequested, this,
            [this](const QString &id, const QString &title) { addToQueue(id, title, true); });

    setEndBehavior("next");
    renderQueue();
}

QString YtQueuePanel::currentVideoId() const
{
    const int i = indexOfItem(m_liveId);
    return i >= 0 ? m_state->ytQueue[i].videoId : QString();
}

QString YtQueuePanel::liveName() const
{
    const int i = indexOfItem(m_liveId);
    return i >= 0 ? m_state->ytQueue[i].name : QString();
}

int YtQueuePanel::indexOfItem(const QString &itemId) const
{
    for (int i = 0; i < m_state->ytQueue.size(); ++i)
        if (m_state->ytQueue[i].id == itemId)
            return i;
    return -1;
}

int YtQueuePanel::currentIndex() const
{
    const QString id = !m_liveId.isEmpty() ? m_liveId : m_armedId;
    return id.isEmpty() ? -1 : indexOfItem(id);
}

void YtQueuePanel::addByLink()
{
    const QString id = extractYoutubeId(m_url->text());
    if (id.isEmpty()) {
        emit status(QStringLiteral("Không nhận ra link/ID YouTube hợp lệ."), true);
        return;
    }
    m_url->clear();
    addToQueue(id, QString(), false);
}

QString YtQueuePanel::addToQueue(const QString &videoId, const QString &title, bool arm)
{
    // đã có trong hàng chờ -> chỉ arm nếu cần
    for (const YtItem &y : m_state->ytQueue) {
        if (y.videoId == videoId) {
            if (arm) {
                m_armedId = y.id;
                renderQueue();
            }
            return y.id;
        }
    }
    YtItem y;
    y.id = QUuid::createUuid().toString(QUuid::Id128);
    y.videoId = videoId;
    y.name = title.isEmpty() ? QStringLiteral("Đang lấy tên video…") : title;
    m_state->ytQueue.push_back(y);
    if (arm)
        m_armedId = y.id;
    renderQueue();
    if (title.isEmpty())
        fetchTitle(videoId, y.id);
    emit status(QStringLiteral("YouTube: đã thêm video vào hàng chờ."), false);
    return y.id;
}

void YtQueuePanel::fetchTitle(const QString &videoId, const QString &itemId)
{
    const QUrl u(QStringLiteral("https://www.youtube.com/oembed?url=https://www.youtube.com/watch?v=%1&format=json")
                     .arg(videoId));
    QNetworkReply *rep = m_net->get(QNetworkRequest(u));
    connect(rep, &QNetworkReply::finished, this, [this, rep, itemId]() {
        rep->deleteLater();
        if (rep->error() != QNetworkReply::NoError)
            return;
        const QJsonObject o = QJsonDocument::fromJson(rep->readAll()).object();
        const QString title = o.value("title").toString();
        if (title.isEmpty())
            return;
        const int i = indexOfItem(itemId);
        if (i >= 0) {
            m_state->ytQueue[i].name = title;
            renderQueue();
        }
    });
}

void YtQueuePanel::renderQueue()
{
    m_pulse->stop();
    m_liveRow = nullptr;
    m_list->clear();

    // 3 trạng thái + viền trái + số thứ tự — dùng lại đúng bảng màu cue-list video.
    for (int i = 0; i < m_state->ytQueue.size(); ++i) {
        const YtItem &y = m_state->ytQueue[i];
        const bool live = (y.id == m_liveId);
        const bool armed = (y.id == m_armedId);

        auto *row = new QWidget;
        row->setObjectName("ytRow");
        row->setProperty("ytItemId", y.id);
        row->setCursor(Qt::PointingHandCursor);
        row->installEventFilter(this);
        auto *h = new QHBoxLayout(row);
        h->setContentsMargins(8, 6, 8, 6);
        h->setSpacing(8);

        auto *num = new QLabel(QStringLiteral("%1").arg(i + 1, 2, 10, QChar('0')));
        num->setObjectName("mono");
        num->setFixedWidth(20);
        num->setAttribute(Qt::WA_TransparentForMouseEvents);
        h->addWidget(num);

        auto *name = new QLabel;
        name->setStyleSheet(QStringLiteral("font-weight:600;"));
        name->setAttribute(Qt::WA_TransparentForMouseEvents);
        {
            QFontMetrics fm(name->font());
            name->setText(fm.elidedText(y.name, Qt::ElideRight, 200));
            name->setToolTip(y.name);
        }
        h->addWidget(name, 1);

        if (live) {
            auto *onair = new QLabel(QStringLiteral("● ON AIR"));
            onair->setObjectName("mono");
            onair->setStyleSheet(QStringLiteral("color:#E8432E; font-size:10px; font-weight:700;"));
            onair->setAttribute(Qt::WA_TransparentForMouseEvents);
            h->addWidget(onair);
        }

        auto *del = new QPushButton;
        del->setObjectName("rowBtn");
        del->setFixedWidth(24);
        setUiIcon(del, "trash", 14);
        del->setToolTip(QStringLiteral("Xóa video này khỏi hàng chờ"));
        const QString delId = y.id;
        connect(del, &QPushButton::clicked, this, [this, delId]() { deleteItem(delId); });
        h->addWidget(del);

        QString leftBar = QStringLiteral("#1F232B"), bg = QStringLiteral("#1B1F26");
        if (live) {
            leftBar = QStringLiteral("#E8432E");
            bg = QStringLiteral("#22161a");
        } else if (armed) {
            leftBar = QStringLiteral("#46D6FF");
            bg = QStringLiteral("#182430");
        }
        row->setStyleSheet(
            QStringLiteral("#ytRow{background:%1; border-left:3px solid %2; border-radius:5px;}")
                .arg(bg, leftBar));

        auto *item = new QListWidgetItem(m_list);
        item->setSizeHint(QSize(0, 40));
        item->setData(Qt::UserRole, y.id);
        m_list->addItem(item);
        m_list->setItemWidget(item, row);
        if (live)
            m_liveRow = row;
    }

    emit liveChanged(!m_liveId.isEmpty());
    if (m_liveId.isEmpty())
        emit progress(0, 0);
    if (m_liveRow)
        m_pulse->start(); // nhấp nháy nhẹ viền dòng đang phát
    updatePlayIcon();
}

void YtQueuePanel::seekTo(double seconds)
{
    if (m_liveId.isEmpty())
        return;
    m_cur = seconds;
    if (m_outputOpen)
        emit airSeek(seconds); // B1: m_preview không mirror video live nữa -> không seek nó
    else
        m_preview->seek(seconds);
    emit progress(m_cur, m_dur);
}

void YtQueuePanel::syncProgressFromOutput(double cur, double dur)
{
    if (!m_outputOpen || m_liveId.isEmpty())
        return;
    m_cur = cur;
    if (dur > 1)
        m_dur = dur;
    if (!m_seeking) // B2: đang kéo tay -> không ghi đè m_cur/emit progress()
        emit progress(m_cur, m_dur);
}

void YtQueuePanel::syncPlayingFromOutput(bool playing)
{
    if (!m_outputOpen || m_liveId.isEmpty())
        return;
    m_playing = playing;
    updatePlayIcon();
}

void YtQueuePanel::syncEndedFromOutput()
{
    if (!m_outputOpen)
        return;
    handleEnded();
}

void YtQueuePanel::emitState()
{
    emit liveChanged(!m_liveId.isEmpty());
    emit progress(m_cur, m_dur);
    updatePlayIcon();
}

bool YtQueuePanel::eventFilter(QObject *obj, QEvent *ev)
{
    auto *w = qobject_cast<QWidget *>(obj);
    if (w && w->objectName() == QLatin1String("ytRow")) {
        const QString id = w->property("ytItemId").toString();
        switch (ev->type()) {
        case QEvent::MouseButtonRelease: {
            auto *me = static_cast<QMouseEvent *>(ev);
            if (me->button() == Qt::LeftButton)
                armItem(id); // 1 lần bấm = chọn
            return false;
        }
        case QEvent::MouseButtonDblClick: {
            auto *me = static_cast<QMouseEvent *>(ev);
            if (me->button() == Qt::LeftButton)
                playItem(id); // nháy đúp = "▶ Phát ngay" (đúng hàm của menu chuột phải)
            return true;
        }
        case QEvent::ContextMenu: {
            auto *ce = static_cast<QContextMenuEvent *>(ev);
            showRowMenu(id, ce->globalPos());
            return true;
        }
        default:
            break;
        }
    }
    return QWidget::eventFilter(obj, ev);
}

void YtQueuePanel::showRowMenu(const QString &itemId, const QPoint &globalPos)
{
    QMenu menu(this);
    menu.addAction(uiIcon("play"), "Phát ngay", this, [this, itemId]() { playItem(itemId); });
    menu.addAction(uiIcon("skip-forward"), "Ưu tiên phát tiếp", this, [this, itemId]() { bumpPriority(itemId); });
    menu.addAction(uiIcon("pencil"), "Đổi tên", this, [this, itemId]() { renameItem(itemId); });
    menu.addSeparator();
    menu.addAction(uiIcon("trash"), "Xóa", this, [this, itemId]() { deleteItem(itemId); });
    menu.exec(globalPos);
}

void YtQueuePanel::armItem(const QString &itemId)
{
    m_armedId = itemId;
    renderQueue();
}

void YtQueuePanel::playItem(const QString &itemId)
{
    const int i = indexOfItem(itemId);
    if (i < 0)
        return;
    const YtItem y = m_state->ytQueue[i];
    m_armedId = itemId;
    m_liveId = itemId;
    m_endHandledFor.clear(); // bài mới -> cho phép xử lý "hết video" lại
    m_cur = 0.0;
    m_dur = 0.0;
    m_playing = true;
    m_aired = m_outputOpen;
    emit progress(0, 0); // xoá mốc thời lượng của bài cũ, chờ bài mới báo lại
    if (m_outputOpen) {
        // Màn chiếu đang mở -> KHÔNG dùng m_preview để mirror video đang live
        // nữa (trước đây gọi loadDirect() vô điều kiện -> chiếm khung duyệt
        // duy nhất, VJ không tìm được bài tiếp theo trong lúc bài này đang
        // phát). Live Monitor (m_liveView) mirror riêng qua grabWindow() (do
        // control_window bơm vào bằng setLiveFrame()), m_preview để nguyên
        // cho việc duyệt/tìm kiếm.
        m_liveView->show();
        emit airLoad(y.videoId, 0);
    } else {
        // Chế độ test (chưa mở màn chiếu) -> vẫn dùng m_preview để xem thử,
        // giữ đúng hành vi cũ.
        m_liveView->hide();
        m_preview->loadDirect(y.videoId);
    }
    updateMute();
    renderQueue();
    emit status(QStringLiteral("YouTube: phát — ") + y.name, false);
}

void YtQueuePanel::stopYt()
{
    if (m_liveId.isEmpty())
        return;
    m_liveId.clear();
    m_playing = false;
    if (m_outputOpen) {
        // m_preview KHÔNG phải thứ đang mirror video live khi màn chiếu đang
        // mở (xem playItem()) -> KHÔNG blank() nó, VJ có thể đang duyệt bài
        // khác ở đó, blank() nhầm sẽ xoá mất trang họ đang xem.
        m_liveView->hide();
        m_liveView->clear();
        m_liveView->setText(QStringLiteral("LIVE MONITOR"));
    } else {
        m_preview->blank();
    }
    updateMute();
    renderQueue();
    if (m_outputOpen)
        emit airStop();
    emit status(QStringLiteral("YouTube: đã dừng."), false);
}

void YtQueuePanel::nextYt()
{
    if (m_state->ytQueue.isEmpty())
        return;
    const int idx = currentIndex();
    const int n = qMin(m_state->ytQueue.size() - 1, (idx < 0 ? -1 : idx) + 1);
    if (n >= 0 && n < m_state->ytQueue.size())
        playItem(m_state->ytQueue[n].id);
}

void YtQueuePanel::prevYt()
{
    if (m_state->ytQueue.isEmpty())
        return;
    const int idx = currentIndex();
    const int p = qMax(0, (idx < 0 ? 0 : idx) - 1);
    if (p >= 0 && p < m_state->ytQueue.size())
        playItem(m_state->ytQueue[p].id);
}

void YtQueuePanel::bumpPriority(const QString &itemId)
{
    const int idx = indexOfItem(itemId);
    if (idx < 0)
        return;
    const YtItem item = m_state->ytQueue.takeAt(idx);
    const int liveIdx = m_liveId.isEmpty() ? -1 : indexOfItem(m_liveId);
    const int insertAt = liveIdx >= 0 ? liveIdx + 1 : 0;
    m_state->ytQueue.insert(qBound(0, insertAt, int(m_state->ytQueue.size())), item);
    renderQueue();
}

void YtQueuePanel::deleteItem(const QString &itemId)
{
    const int idx = indexOfItem(itemId);
    if (idx < 0)
        return;
    if (itemId == m_liveId)
        stopYt();
    if (m_armedId == itemId)
        m_armedId.clear();
    m_state->ytQueue.remove(idx);
    renderQueue();
}

void YtQueuePanel::renameItem(const QString &itemId)
{
    const int idx = indexOfItem(itemId);
    if (idx < 0)
        return;
    bool ok = false;
    const QString n = QInputDialog::getText(this, QStringLiteral("Đổi tên video"),
                                            QStringLiteral("Tên:"), QLineEdit::Normal,
                                            m_state->ytQueue[idx].name, &ok);
    if (ok && !n.trimmed().isEmpty()) {
        m_state->ytQueue[idx].name = n.trimmed();
        renderQueue();
    }
}

void YtQueuePanel::uiGo() { toggleGo(); }
void YtQueuePanel::uiStop() { stopYt(); }
void YtQueuePanel::uiPrev() { prevYt(); }
void YtQueuePanel::uiNext() { nextYt(); }

void YtQueuePanel::toggleGo()
{
    // armed == live -> GO thành Phát/Tạm dừng (không phát lại từ đầu video đang chạy).
    if (!m_liveId.isEmpty() && m_armedId == m_liveId) {
        togglePlayPause();
        return;
    }
    if (!m_armedId.isEmpty())
        playItem(m_armedId);
    else
        emit status(QStringLiteral("Chưa chọn video nào trong hàng chờ."), true);
}

void YtQueuePanel::togglePlayPause()
{
    if (m_liveId.isEmpty())
        return;
    if (m_outputOpen) {
        // B1: m_preview không còn mirror video live nữa khi màn chiếu đang mở
        // -> điều khiển THẲNG màn chiếu bằng lệnh, không đụng m_preview (đang
        // để VJ duyệt bài khác). Trạng thái thật cập nhật qua
        // OutputWindow::youtubePlayingChanged -> syncPlayingFromOutput().
        if (m_playing)
            emit airPause();
        else
            emit airPlay();
        return;
    }
    if (m_playing)
        m_preview->pause();
    else
        m_preview->play();
    // trạng thái thật cập nhật qua YoutubePanel::playingChanged
}

void YtQueuePanel::handleEnded()
{
    if (m_liveId.isEmpty())
        return;
    // Chặn xử lý "hết video" lặp: hook <video> của youtube.com có thể bắn 'ended'
    // nhiều lần (SPA thay thẻ, seek về cuối…). Chỉ xử lý 1 lần cho tới bài kế.
    if (m_endHandledFor == m_liveId)
        return;
    m_endHandledFor = m_liveId;
    const QString finishedId = m_liveId;
    if (m_endBehavior == QLatin1String("loop")) {
        if (m_outputOpen)
            emit airLoad(currentVideoId(), 0); // nạp lại từ đầu ngay trên màn chiếu
        else {
            m_preview->seek(0);
            m_preview->play();
        }
        // BUG đã sửa: "Lặp" giữ nguyên m_liveId (không đổi bài) nên guard
        // chặn-trùng phía trên (so theo videoId) sẽ coi lần "hết video" THẬT
        // SỰ TIẾP THEO của cùng video đang lặp là bản lặp lại của lần vừa xử
        // lý, im lặng bỏ qua mãi mãi — Lặp chỉ chạy được đúng 1 lần rồi đứng
        // im. KHÔNG xoá m_endHandledFor NGAY: youtube_hook.js tự kiểm tra lại
        // thẻ <video> mỗi 1s vì YouTube (SPA) có thể âm thầm thay thẻ mới —
        // guard này tồn tại chính để chặn 'ended' bắn trùng lặp cho CÙNG 1
        // lần kết thúc thật nếu việc thay thẻ rơi đúng lúc đó. Trì hoãn 500ms
        // (đủ ngắn để không chặn nhầm chu kỳ lặp thật tiếp theo, đủ dài để
        // lọc trùng lặp tức thời).
        const QString loopedId = finishedId;
        QTimer::singleShot(500, this, [this, loopedId]() {
            if (m_endHandledFor == loopedId)
                m_endHandledFor.clear();
        });
        return;
    }
    if (m_endBehavior == QLatin1String("stop")) {
        stopYt();
        deleteItem(finishedId);
        return;
    }
    // next
    const int idx = currentIndex();
    if (idx >= 0 && idx < m_state->ytQueue.size() - 1)
        nextYt();
    else
        stopYt();
    deleteItem(finishedId);
}

void YtQueuePanel::setEndBehavior(const QString &vv)
{
    m_endBehavior = vv;
    m_endNext->setChecked(vv == QLatin1String("next"));
    m_endLoop->setChecked(vv == QLatin1String("loop"));
    m_endStop->setChecked(vv == QLatin1String("stop"));
}

void YtQueuePanel::updateMute()
{
    // Khung xem trước câm khi màn chiếu đang mở, hoặc video này đã từng lên sóng
    // (tránh đóng màn chiếu rồi tiếng vẫn chạy ngầm ở máy điều khiển).
    m_preview->setMuted(m_outputOpen || (!m_liveId.isEmpty() && m_aired));
}

void YtQueuePanel::updatePlayIcon()
{
    // Nút phát/dừng nằm ở thanh chung dưới video (control_window) -> chỉ báo trạng thái.
    emit playingChanged(m_playing && !m_liveId.isEmpty());
}

void YtQueuePanel::setOutputOpen(bool open)
{
    m_outputOpen = open;
    if (open && !m_liveId.isEmpty()) {
        m_aired = true;
        m_liveView->show(); // chuyển sang mirror bằng Live Monitor, thôi chiếm m_preview
        emit airLoad(currentVideoId(), int(m_cur)); // phát tiếp đúng chỗ ra màn chiếu
    } else if (!open) {
        m_liveView->hide();
    }
    updateMute();
}

void YtQueuePanel::setLiveFrame(const QPixmap &pix)
{
    if (!m_liveView->isVisible())
        return;
    m_liveView->setPixmap(pix.scaled(m_liveView->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
}

bool YtQueuePanel::dbgLiveViewVisible() const
{
    return m_liveView->isVisible();
}

QPixmap YtQueuePanel::dbgLiveViewPixmap() const
{
    return m_liveView->pixmap(Qt::ReturnByValue);
}

void YtQueuePanel::addAndPlay(const QString &idOrUrl)
{
    const QString vid = extractYoutubeId(idOrUrl);
    if (vid.isEmpty()) {
        emit status(QStringLiteral("Link/ID YouTube không hợp lệ."), true);
        return;
    }
    const QString itemId = addToQueue(vid, QString(), true);
    playItem(itemId);
}

void YtQueuePanel::reload()
{
    m_armedId.clear();
    m_liveId.clear();
    m_playing = false;
    m_aired = false;
    m_cur = m_dur = 0.0;
    m_preview->blank();
    m_liveView->hide();
    renderQueue();
}

bool YtQueuePanel::handleKey(QKeyEvent *e)
{
    switch (e->key()) {
    case Qt::Key_Space:
        toggleGo();
        return true;
    case Qt::Key_S:
        stopYt();
        return true;
    case Qt::Key_Down:
        if (!m_state->ytQueue.isEmpty()) {
            const int i = qMin(m_state->ytQueue.size() - 1, currentIndex() < 0 ? 0 : currentIndex() + 1);
            armItem(m_state->ytQueue[qMax(0, i)].id);
        }
        return true;
    case Qt::Key_Up:
        if (!m_state->ytQueue.isEmpty()) {
            const int i = qMax(0, (currentIndex() < 0 ? 0 : currentIndex()) - 1);
            armItem(m_state->ytQueue[i].id);
        }
        return true;
    default:
        return false;
    }
}
