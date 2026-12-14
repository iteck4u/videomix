#include "track_grid_widget.h"
#include "theme.h"
#include "app_icons.h"
#include "elide_label.h"

#include <QCoreApplication>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFrame>
#include <QMimeData>
#include <QPainter>
#include <QScrollBar>
#include <QStyle>
#include <QEvent>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QStringList>
#include <QTime>
#include <QVBoxLayout>

static QString fmt(qint64 ms)
{
    if (ms <= 0)
        return QStringLiteral("--:--");
    const QTime t = QTime(0, 0).addMSecs(int(ms));
    return t.hour() > 0 ? t.toString("h:mm:ss") : t.toString("mm:ss");
}

const char *TrackGridWidget::kTrackMime = "application/x-hte-audio-track";

TrackGridWidget::DragInfo TrackGridWidget::readDrag(const QMimeData *md)
{
    DragInfo d;
    if (!md || !md->hasFormat(QString::fromLatin1(kTrackMime)))
        return d;
    const QStringList parts = QString::fromUtf8(md->data(QString::fromLatin1(kTrackMime))).split(QLatin1Char('\n'));
    if (parts.size() < 3)
        return d;
    d.playlistId = parts[0];
    d.trackId = parts[1];
    bool okIdx = false;
    d.index = parts[2].toInt(&okIdx);
    d.ok = okIdx && d.index >= 0;
    return d;
}

TrackGridWidget::TrackGridWidget(QWidget *parent) : QWidget(parent)
{
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    m_list = new QListWidget(this);
    m_list->setViewMode(QListWidget::IconMode);
    m_list->setMovement(QListView::Static);
    m_list->setResizeMode(QListView::Adjust);
    m_list->setWrapping(true);
    m_list->setSpacing(8);
    m_list->setUniformItemSizes(true);
    m_list->setSelectionMode(QAbstractItemView::NoSelection);
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    m_list->setFocusPolicy(Qt::NoFocus);
    lay->addWidget(m_list);

    // Kéo thả đổi chỗ bài: thả vào khung lưới. File kéo từ Explorer vẫn đi tiếp lên
    // cửa sổ chính (thêm nhạc) như cũ vì lưới bỏ qua dữ liệu không phải bài.
    m_list->viewport()->setAcceptDrops(true);
    m_list->viewport()->installEventFilter(this);
    m_dropMark = new QFrame(m_list->viewport());
    m_dropMark->setStyleSheet(QStringLiteral("background:%1; border-radius:2px;")
                                  .arg(theme::color(theme::C::armed).name()));
    m_dropMark->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_dropMark->hide();

    // Ô nhạc dùng setItemWidget nên list KHÔNG nhận được click/double-click —
    // bắt sự kiện chuột trực tiếp trên từng ô qua eventFilter.
}

void TrackGridWidget::showTileMenu(int idx, const QPoint &globalPos)
{
    QMenu menu(this);
    menu.addAction(uiIcon("play"), QCoreApplication::translate("TrackGrid", "Phát ngay"), this, [this, idx]() { emit goRequested(idx); });
    menu.addAction(uiIcon("keyboard"), QCoreApplication::translate("TrackGrid", "Gán phím tắt"), this, [this, idx]() { emit assignKeyRequested(idx); });
    menu.addAction(uiIcon("settings"), QCoreApplication::translate("TrackGrid", "Âm lượng / cắt đoạn / fade"), this, [this, idx]() { emit editRequested(idx); });
    menu.addAction(uiIcon("pencil"), QCoreApplication::translate("TrackGrid", "Đổi tên hiển thị"), this, [this, idx]() { emit renameRequested(idx); });
    menu.addSeparator();
    menu.addAction(uiIcon("arrow-up"), QCoreApplication::translate("TrackGrid", "Lên"), this, [this, idx]() { emit moveRequested(idx, -1); });
    menu.addAction(uiIcon("arrow-down"), QCoreApplication::translate("TrackGrid", "Xuống"), this, [this, idx]() { emit moveRequested(idx, 1); });
    menu.addAction(uiIcon("trash"), QCoreApplication::translate("TrackGrid", "Xóa bài"), this, [this, idx]() { emit deleteRequested(idx); });
    menu.exec(globalPos);
}

bool TrackGridWidget::eventFilter(QObject *obj, QEvent *ev)
{
    if (obj == m_list->viewport()) {
        switch (ev->type()) {
        case QEvent::DragEnter:
        case QEvent::DragMove: {
            auto *de = static_cast<QDropEvent *>(ev);
            const DragInfo d = readDrag(de->mimeData());
            if (!d.ok || d.playlistId != m_playlistId) {
                // không phải bài của playlist này (vd. file từ Explorer): để cửa sổ chính xử lý
                hideDropMark();
                de->ignore();
                return true;
            }
            QRect mark;
            dropIndexAt(de->position().toPoint(), &mark);
            if (mark.isValid()) {
                m_dropMark->setGeometry(mark);
                m_dropMark->show();
                m_dropMark->raise();
            }
            // gần mép trên / dưới: tự cuộn để kéo tới bài ngoài màn hình
            const int y = de->position().toPoint().y();
            const int h = m_list->viewport()->height();
            QScrollBar *sb = m_list->verticalScrollBar();
            if (y < 28)
                sb->setValue(sb->value() - 18);
            else if (y > h - 28)
                sb->setValue(sb->value() + 18);
            de->setDropAction(Qt::MoveAction);
            de->accept();
            return true;
        }
        case QEvent::DragLeave:
            hideDropMark();
            return false;
        case QEvent::Drop: {
            auto *de = static_cast<QDropEvent *>(ev);
            hideDropMark();
            const DragInfo d = readDrag(de->mimeData());
            if (!d.ok || d.playlistId != m_playlistId) {
                de->ignore();
                return true;
            }
            const int before = dropIndexAt(de->position().toPoint(), nullptr);
            de->setDropAction(Qt::MoveAction);
            de->accept();
            if (before >= 0 && before != d.index && before != d.index + 1)
                emit reorderRequested(d.index, before);
            return true;
        }
        default:
            break;
        }
        return QWidget::eventFilter(obj, ev);
    }
    auto *w = qobject_cast<QWidget *>(obj);
    if (w && w->objectName() == "trackTile") {
        const int idx = w->property("trackIndex").toInt();
        switch (ev->type()) {
        case QEvent::MouseButtonPress: {
            auto *me = static_cast<QMouseEvent *>(ev);
            if (me->button() == Qt::LeftButton) {
                m_pressPos = me->globalPosition().toPoint();
                m_pressIdx = idx;
            }
            return false;
        }
        case QEvent::MouseMove: {
            auto *me = static_cast<QMouseEvent *>(ev);
            if ((me->buttons() & Qt::LeftButton) && m_pressIdx == idx
                && (me->globalPosition().toPoint() - m_pressPos).manhattanLength() >= QApplication::startDragDistance()) {
                m_pressIdx = -1;
                startDrag(idx, w);
                return true;
            }
            return false;
        }
        case QEvent::MouseButtonRelease: {
            auto *me = static_cast<QMouseEvent *>(ev);
            m_pressIdx = -1;
            if (me->button() == Qt::LeftButton)
                emit armRequested(idx);
            return false;
        }
        case QEvent::MouseButtonDblClick: {
            auto *me = static_cast<QMouseEvent *>(ev);
            if (me->button() == Qt::LeftButton)
                emit goRequested(idx);
            return true;
        }
        case QEvent::ContextMenu: {
            auto *ce = static_cast<QContextMenuEvent *>(ev);
            showTileMenu(idx, ce->globalPos());
            return true;
        }
        default:
            break;
        }
    }
    return QWidget::eventFilter(obj, ev);
}

void TrackGridWidget::startDrag(int idx, QWidget *tile)
{
    if (idx < 0 || idx >= m_tracks.size() || m_playlistId.isEmpty())
        return;
    auto *md = new QMimeData;
    md->setData(QString::fromLatin1(kTrackMime),
                QStringLiteral("%1\n%2\n%3").arg(m_playlistId, m_tracks[idx].id).arg(idx).toUtf8());
    auto *drag = new QDrag(this); // nguồn là lưới (ô sẽ bị dựng lại, lưới thì còn)
    drag->setMimeData(md);
    if (tile) {
        // ảnh mờ của ô đang kéo, thu nhỏ một chút
        const QPixmap src = tile->grab();
        QPixmap pm(src.size() * 0.8);
        pm.setDevicePixelRatio(src.devicePixelRatio());
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setOpacity(0.75);
        p.drawPixmap(QRectF(QPointF(0, 0), pm.deviceIndependentSize()), src, QRectF(src.rect()));
        p.end();
        drag->setPixmap(pm);
        const QSizeF ds = pm.deviceIndependentSize();
        drag->setHotSpot(QPoint(int(ds.width() / 2), int(ds.height() / 2)));
    }
    drag->exec(Qt::MoveAction, Qt::MoveAction);
    hideDropMark();
}

int TrackGridWidget::dropIndexAt(const QPoint &pos, QRect *markRect) const
{
    if (markRect)
        *markRect = QRect();
    const int n = m_list->count();
    if (n == 0)
        return 0;
    // ô gần con trỏ nhất; nửa trái -> thả trước ô đó, nửa phải -> thả sau
    int best = -1;
    qint64 bestD = -1;
    QRect bestR;
    for (int i = 0; i < n; ++i) {
        const QRect r = m_list->visualItemRect(m_list->item(i));
        if (!r.isValid())
            continue;
        const int dx = pos.x() < r.left() ? r.left() - pos.x() : (pos.x() > r.right() ? pos.x() - r.right() : 0);
        const int dy = pos.y() < r.top() ? r.top() - pos.y() : (pos.y() > r.bottom() ? pos.y() - r.bottom() : 0);
        const qint64 d = qint64(dy) * 4 * dy + qint64(dx) * dx; // ưu tiên đúng hàng
        if (best < 0 || d < bestD) {
            best = i;
            bestD = d;
            bestR = r;
        }
    }
    if (best < 0)
        return n;
    const bool after = pos.x() > bestR.center().x();
    if (markRect) {
        const int gap = qMax(2, m_list->spacing() / 2);
        const int x = after ? bestR.right() + gap : bestR.left() - gap;
        *markRect = QRect(x - 2, bestR.top(), 4, bestR.height());
    }
    return after ? best + 1 : best;
}

void TrackGridWidget::hideDropMark()
{
    if (m_dropMark)
        m_dropMark->hide();
}

QString TrackGridWidget::tileSignature(const Track &t, int i, int listeningKey, const QString &gEnd) const
{
    // Mọi thứ refresh() vẽ lên ô, trừ viền armed/live (viền đổi bằng applyTileState).
    return QStringList{t.id, t.name, t.filePath, t.hotkey, t.endBehavior, gEnd,
                       QString::number(t.durationMs), QString::number(t.volume),
                       QString::number(t.fadeInMs), QString::number(t.fadeOutMs),
                       QString::number(t.chorusMs), QString::number(t.inPointMs),
                       QString::number(t.outPointMs), i == listeningKey ? QStringLiteral("L") : QString()}
        .join(QChar(0x1f));
}

void TrackGridWidget::applyTileState(QWidget *tile, int i, int armed, int live, int listeningKey) const
{
    if (!tile)
        return;
    const QString state = i == listeningKey ? QStringLiteral("listening")
                          : i == live       ? QStringLiteral("live")
                          : i == armed      ? QStringLiteral("armed")
                                            : QString();
    if (tile->property("state").toString() == state)
        return;
    tile->setProperty("state", state);
    // Màu viền nằm ở style.qss (#trackTile[state=...]) -> áp lại style cho riêng ô này.
    tile->style()->unpolish(tile);
    tile->style()->polish(tile);
    tile->update();
}

void TrackGridWidget::refresh(const QVector<Track> &tracks, int armed, int live, int listeningKey,
                             const QString &globalEnd)
{
    m_tracks = tracks;
    m_armed = armed;
    m_live = live;
    m_listeningKey = listeningKey;
    m_globalEnd = globalEnd;
    const QString gEndSig = globalEnd.isEmpty() ? QStringLiteral("next") : globalEnd;

    QStringList sigs;
    sigs.reserve(tracks.size());
    for (int i = 0; i < tracks.size(); ++i)
        sigs << tileSignature(tracks[i], i, listeningKey, gEndSig);

    // Đường NHẸ: nội dung các ô không đổi (vd. chỉ bấm chọn bài / đổi bài đang phát)
    // -> chỉ tô lại viền. KHÔNG xoá/dựng lại ô, nên danh sách không bị cuộn về đầu
    // và ô dưới con trỏ vẫn là ô cũ giữa 2 lần bấm của nháy đúp (trước đây mỗi lần
    // bấm dựng lại cả lưới -> nhảy lên đầu -> nháy đúp trúng bài khác).
    if (!m_needRebuild && sigs == m_tileSigs && m_list->count() == tracks.size()) {
        for (int i = 0; i < tracks.size(); ++i)
            applyTileState(m_list->itemWidget(m_list->item(i)), i, armed, live, listeningKey);
        return;
    }
    m_tileSigs = sigs;
    m_needRebuild = false;

    // Dựng lại (thêm/xoá/đổi chỗ bài, đổi cỡ ô…): giữ nguyên chỗ đang cuộn.
    QScrollBar *vsb = m_list->verticalScrollBar();
    const int keepScroll = vsb->value();
    // Cao thêm cho đủ 4 hàng (phím/loại · tên · thời lượng · nhãn fade/cắt) ở mọi cỡ ô.
    // Chữ to hơn 100% -> ô cao thêm cho tên bài và thời lượng khỏi bị cắt.
    const int tileHeight = qMax(88, (m_tileWidth * 92 + 70) / 140 + 12) + qMax(0, (m_textPct - 100) * 2 / 5);
    // Cỡ chữ riêng (đè font-size của style.qss chỉ cho nhãn này).
    const auto sized = [this](int basePx) {
        return QStringLiteral("font-size: %1px;").arg(qMax(8, basePx * m_textPct / 100));
    };
    const QString gEnd = globalEnd.isEmpty() ? QStringLiteral("next") : globalEnd;
    m_list->clear();
    for (int i = 0; i < tracks.size(); ++i) {
        const Track &t = tracks[i];

        auto *tile = new QWidget;
        tile->setObjectName("trackTile");
        tile->setFixedSize(m_tileWidth, tileHeight);
        tile->setCursor(Qt::PointingHandCursor);
        tile->setProperty("trackIndex", i);
        tile->setProperty("state", i == live ? "live" : (i == armed ? "armed" : ""));
        tile->installEventFilter(this);
        auto *v = new QVBoxLayout(tile);
        v->setContentsMargins(theme::kSp8, theme::kSp8, theme::kSp8, theme::kSp8);
        v->setSpacing(2);

        // Nhãn nhỏ dùng chung: kind = key | listen | end | vol | fade | trim (màu ở style.qss).
        auto chip = [](const QString &text, const char *kind) {
            auto *l = new QLabel(text);
            l->setObjectName("tileChip");
            l->setProperty("kind", kind);
            l->setAttribute(Qt::WA_TransparentForMouseEvents);
            return l;
        };
        QStringList tip{t.name};

        // ---- Hàng 1: phím tắt (hoặc "Nhấn phím…") · loại file · khi hết bài ----
        auto *top = new QHBoxLayout;
        top->setSpacing(theme::kSp4);
        if (i == listeningKey) {
            tile->setProperty("state", "listening");
            top->addWidget(chip(QCoreApplication::translate("TrackGrid", "Nhấn phím…"), "listen"));
        } else if (!t.hotkey.isEmpty()) {
            top->addWidget(chip(t.hotkey, "key"));
            tip << QCoreApplication::translate("TrackGrid", "Phím tắt: ") + t.hotkey;
        }
        const QString ext = QFileInfo(t.filePath).suffix().toUpper();
        auto *type = new QLabel(ext.isEmpty() ? QStringLiteral("AUDIO") : ext);
        type->setObjectName("tileType");
        if (m_textPct != 100)
            type->setStyleSheet(sized(theme::kFsSmall));
        type->setAttribute(Qt::WA_TransparentForMouseEvents);
        top->addWidget(type);
        top->addStretch(1);
        // "Khi hết bài": ẩn trường hợp phổ biến nhất (theo mặc định = kế tiếp).
        const bool endIsDefault = t.endBehavior.isEmpty();
        const QString beh = endIsDefault ? gEnd : t.endBehavior;
        if (!(endIsDefault && beh == "next")) {
            const QString word = beh == "loop" ? QCoreApplication::translate("TrackGrid", "Lặp")
                                 : (beh == "stop" ? QCoreApplication::translate("TrackGrid", "Dừng") : QCoreApplication::translate("TrackGrid", "Kế tiếp"));
            // Icon giống hộp thoại cài đặt: Lặp = refresh-cw, Dừng = square, Kế tiếp = skip-forward.
            auto *endChip = chip(QString(), "end");
            endChip->setPixmap(uiIcon(beh == "loop" ? "refresh-cw" : (beh == "stop" ? "square" : "skip-forward"))
                                   .pixmap(QSize(14, 14)));
            endChip->setProperty("inherited", endIsDefault); // theo mặc định -> viền nét đứt
            endChip->setAccessibleName(QCoreApplication::translate("TrackGrid", "Khi hết bài: ") + word);
            top->addWidget(endChip);
            tip << QCoreApplication::translate("TrackGrid", "Khi hết bài: ") + word + (endIsDefault ? QCoreApplication::translate("TrackGrid", " (theo mặc định)") : "");
        }
        v->addLayout(top);

        // ---- Hàng 2: tên bài (1 dòng, rút gọn "…", đủ tên ở tooltip) ----
        auto *name = new ElideLabel(t.name);
        name->setObjectName("tileName");
        if (m_textPct != 100)
            name->setStyleSheet(sized(theme::kFsBody));
        name->setAttribute(Qt::WA_TransparentForMouseEvents);
        v->addWidget(name);
        v->addStretch(1);

        // ---- Hàng 3: thời lượng · âm lượng riêng ----
        auto *mid = new QHBoxLayout;
        mid->setSpacing(theme::kSp4);
        auto *dur = new QLabel(fmt(t.durationMs));
        dur->setObjectName("tileDur");
        if (m_textPct != 100)
            dur->setStyleSheet(sized(theme::kFsSmall));
        dur->setAttribute(Qt::WA_TransparentForMouseEvents);
        mid->addWidget(dur);
        mid->addStretch(1);
        if (t.volume != 100) {
            mid->addWidget(chip(QString::number(t.volume) + "%", "vol"));
            tip << QCoreApplication::translate("TrackGrid", "Âm lượng riêng: %1%").arg(t.volume);
        }
        v->addLayout(mid);

        // ---- Hàng 4: fade vào / ra · đã cắt (chỉ hiện khi có) ----
        const auto secs = [](qint64 ms) {
            return QString::number(ms / 1000.0, 'f', ms % 1000 ? 1 : 0) + "s";
        };
        auto *marks = new QHBoxLayout;
        marks->setSpacing(theme::kSp4);
        if (t.fadeInMs > 0) {
            marks->addWidget(chip("↗ " + secs(t.fadeInMs), "fade"));
            tip << QCoreApplication::translate("TrackGrid", "Fade vào: ") + secs(t.fadeInMs);
        }
        if (t.fadeOutMs > 0) {
            marks->addWidget(chip("↘ " + secs(t.fadeOutMs), "fade"));
            tip << "Fade ra: " + secs(t.fadeOutMs);
        }
        if (t.chorusMs >= 0) {
            marks->addWidget(chip("♪ " + fmt(t.chorusMs), "trim"));
            tip << QCoreApplication::translate("TrackGrid", "Điệp khúc: ") + fmt(t.chorusMs);
        }
        if (t.inPointMs > 0 || t.outPointMs >= 0) {
            marks->addWidget(chip("✂", "trim"));
            tip << QCoreApplication::translate("TrackGrid", "Đã cắt đoạn: ") + fmt(t.inPointMs) + " → "
                       + (t.outPointMs >= 0 ? fmt(t.outPointMs) : QCoreApplication::translate("TrackGrid", "hết bài"));
        }
        if (marks->count() > 0) {
            marks->addStretch(1);
            v->addLayout(marks);
        } else {
            delete marks;
        }
        tile->setToolTip(tip.join("\n"));

        auto *item = new QListWidgetItem(m_list);
        item->setSizeHint(QSize(m_tileWidth, tileHeight));
        m_list->addItem(item);
        m_list->setItemWidget(item, tile);
    }
    // Xếp ô ngay (không chờ vòng sự kiện) để thanh cuộn có đủ chiều dài, rồi trả
    // về chỗ cũ — nếu danh sách ngắn đi thì Qt tự kẹp vào cuối.
    m_list->doItemsLayout();
    vsb->setValue(keepScroll);
}

void TrackGridWidget::setTextScale(int percent)
{
    const int p = qBound(80, percent, 160);
    if (p == m_textPct)
        return;
    m_textPct = p;
    m_needRebuild = true;
    refresh(m_tracks, m_armed, m_live, m_listeningKey, m_globalEnd);
}

void TrackGridWidget::setTileWidth(int width)
{
    const int boundedWidth = qBound(110, width, 220);
    if (boundedWidth == m_tileWidth)
        return;
    m_tileWidth = boundedWidth;
    m_needRebuild = true;
    refresh(m_tracks, m_armed, m_live, m_listeningKey, m_globalEnd);
}
