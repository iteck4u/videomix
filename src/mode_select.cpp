#include "mode_select.h"
#include "app_icons.h"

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
    card->setFixedSize(250, 190);
    card->setStyleSheet(
        "QPushButton{background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #202731,stop:1 #14181F);"
        "border:1px solid #3A4654;border-bottom-color:#080A0D;border-radius:14px;}"
        "QPushButton:hover{background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #293541,stop:1 #18212B);"
        "border-color:#46D6FF;}");

    auto *v = new QVBoxLayout(card);
    v->setContentsMargins(22, 26, 22, 24);
    v->setSpacing(8);
    v->setAlignment(Qt::AlignCenter);

    auto *ic = new QLabel;
    ic->setAlignment(Qt::AlignCenter);
    ic->setPixmap(uiIcon(icon).pixmap(42, 42));
    auto *nm = new QLabel(name);
    nm->setAlignment(Qt::AlignCenter);
    nm->setStyleSheet("font-family:'Oswald','Inter'; font-size:17px; font-weight:700;"
                      " letter-spacing:1px; background:transparent;");
    auto *ds = new QLabel(desc);
    ds->setAlignment(Qt::AlignCenter);
    ds->setWordWrap(true);
    ds->setStyleSheet("color:#565C66; font-size:11px; background:transparent;");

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
    title->setText("<span style='color:#EDEEF0'>HTE </span><span style='color:#FF6A2B'>ProPlayer</span>");
    title->setAlignment(Qt::AlignCenter);
    title->setStyleSheet("font-family:'Oswald','Inter'; font-size:30px; font-weight:700;"
                         " letter-spacing:1px; background:transparent;");

    auto *sub = new QLabel("CHỌN HƯỚNG VẬN HÀNH");
    sub->setAlignment(Qt::AlignCenter);
    sub->setStyleSheet("color:#565C66; font-size:12px; letter-spacing:2px; background:transparent;");

    auto *cards = new QHBoxLayout;
    cards->setSpacing(22);
    cards->setAlignment(Qt::AlignCenter);
    auto *vCard = makeCard("clapperboard", "VIDEO",
                           "Cue video, xuất màn hình phụ, crossfade,\ncắt điểm vào–ra, crop & scale.", "cardVideo");
    auto *aCard = makeCard("list-music", "ÂM THANH",
                           "Playlist nhạc, waveform & phổ tần\nthời gian thực, fade in/out.", "cardAudio");
    cards->addWidget(vCard);
    cards->addWidget(aCard);

    root->addStretch();
    root->addWidget(title);
    root->addWidget(sub);
    root->addSpacing(8);
    root->addLayout(cards);
    root->addStretch();

    connect(vCard, &QPushButton::clicked, this, &ModeSelect::pickVideo);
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
    p.fillRect(rect(), QColor("#0B0D10"));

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
    g.setColorAt(0.0, QColor(11, 13, 16, 218));
    g.setColorAt(0.55, QColor(11, 13, 16, 240));
    g.setColorAt(1.0, QColor(11, 13, 16, 250));
    p.fillRect(rect(), g);
}
