#include "mode_select.h"
#include "app_icons.h"
#include "theme.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QVBoxLayout>

namespace {
QPushButton *makeCard(const char *icon, const QString &name, const QString &desc, const QString &objName)
{
    auto *card = new QPushButton;
    card->setObjectName(objName);
    card->setCursor(Qt::PointingHandCursor);
    card->setFixedSize(theme::kModeCardW, theme::kModeCardH); // style: QSS #cardVideo/#cardAudio

    auto *v = new QVBoxLayout(card);
    v->setContentsMargins(theme::kSp16, theme::kSp24, theme::kSp16, theme::kSp16);
    v->setSpacing(theme::kSp8);
    v->setAlignment(Qt::AlignCenter);

    auto *ic = new QLabel;
    ic->setAlignment(Qt::AlignCenter);
    ic->setPixmap(uiIcon(icon).pixmap(42, 42));
    auto *nm = new QLabel(name);
    nm->setAlignment(Qt::AlignCenter);
    nm->setObjectName("modeCardName");
    auto *ds = new QLabel(desc);
    ds->setAlignment(Qt::AlignCenter);
    ds->setWordWrap(true);
    ds->setObjectName("modeCardDesc");

    v->addWidget(ic);
    v->addWidget(nm);
    v->addWidget(ds);
    return card;
}
} // namespace

ModeSelect::ModeSelect(QWidget *parent) : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setAlignment(Qt::AlignCenter);
    root->setSpacing(30);

    auto *title = new QLabel;
    title->setText(QString("<span style='color:%1'>HTE </span><span style='color:%2'>ProPlayer</span>")
                       .arg(theme::hex(theme::C::text), theme::hex(theme::C::go)));
    title->setObjectName("modeTitle");
    title->setAlignment(Qt::AlignCenter);

    auto *sub = new QLabel("CHỌN HƯỚNG VẬN HÀNH");
    sub->setAlignment(Qt::AlignCenter);
    sub->setObjectName("modeSub");

    auto *cards = new QHBoxLayout;
    cards->setSpacing(22);
    cards->setAlignment(Qt::AlignCenter);
    auto *aCard = makeCard("list-music", "ÂM THANH",
                           "Playlist nhạc, waveform & phổ tần\nthời gian thực, fade in/out.", "cardAudio");
#ifndef HTE_AUDIO_ONLY
    auto *vCard = makeCard("clapperboard", "VIDEO",
                           "Cue video, xuất màn hình phụ, crossfade,\ncắt điểm vào–ra, crop & scale.", "cardVideo");
    cards->addWidget(vCard);
#endif
    cards->addWidget(aCard);

    root->addStretch();
    root->addWidget(title);
    root->addWidget(sub);
    root->addSpacing(8);
    root->addLayout(cards);
    root->addStretch();

#ifndef HTE_AUDIO_ONLY
    connect(vCard, &QPushButton::clicked, this, &ModeSelect::pickVideo);
#endif
    connect(aCard, &QPushButton::clicked, this, &ModeSelect::pickAudio);

    auto *infoBtn = new QPushButton("Giới thiệu", this);
    infoBtn->setObjectName("ghostBtn");
    setUiIcon(infoBtn, "info", 16);
    infoBtn->setCursor(Qt::PointingHandCursor);
    infoBtn->move(18, 18);
    infoBtn->show();
    connect(infoBtn, &QPushButton::clicked, this, &ModeSelect::showAbout);
}

void ModeSelect::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), theme::color(theme::C::bg0));

    // Ảnh nền (assets/background.jpg) phủ toàn khung, cắt giữ tỉ lệ.
    static const QPixmap bg(":/background.jpg");
    if (!bg.isNull()) {
        const QPixmap scaled = bg.scaled(size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        const int x = (scaled.width() - width()) / 2;
        const int y = (scaled.height() - height()) / 2;
        p.drawPixmap(0, 0, scaled, x, y, width(), height());
    }

    // Lớp phủ tối cho dễ đọc chữ.
    QLinearGradient g(0, 0, 0, height());
    const auto shade = [](int alpha) {
        QColor c = theme::color(theme::C::bg0);
        c.setAlpha(alpha);
        return c;
    };
    g.setColorAt(0.0, shade(218));
    g.setColorAt(0.55, shade(240));
    g.setColorAt(1.0, shade(250));
    p.fillRect(rect(), g);
}
