// Nhan 1 dong tu rut gon "..." theo DO RONG THAT cua no (QLabel thuong chi
// cat cung, hoac phai elide truoc theo 1 so px co dinh -> vo khi panel hep).
// Mau chu / font van theo QSS (palette foreground + font cua widget).
#pragma once

#include <QLabel>
#include <QPainter>

class ElideLabel : public QLabel
{
public:
    explicit ElideLabel(const QString &text = QString(), QWidget *parent = nullptr) : QLabel(text, parent)
    {
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        setMinimumWidth(0);
    }
    QSize minimumSizeHint() const override { return {0, QLabel::minimumSizeHint().height()}; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setPen(palette().color(foregroundRole()));
        p.setFont(font());
        const QRect r = contentsRect();
        p.drawText(r, int(alignment()) | Qt::TextSingleLine,
                   fontMetrics().elidedText(text(), Qt::ElideRight, r.width()));
    }
};
