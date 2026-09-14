// Lưới/danh sách bài trong playlist đang chọn.
#pragma once

#include "track.h"

#include <QVector>
#include <QWidget>

class QListWidget;

class TrackGridWidget : public QWidget
{
    Q_OBJECT
public:
    explicit TrackGridWidget(QWidget *parent = nullptr);
    void refresh(const QVector<Track> &tracks, int armed, int live, int listeningKey = -1,
                const QString &globalEnd = QStringLiteral("next"));

signals:
    void armRequested(int index);
    void goRequested(int index);
    void editRequested(int index);
    void assignKeyRequested(int index);
    void deleteRequested(int index);
    void renameRequested(int index);
    void moveRequested(int index, int delta);

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override;

private:
    void showTileMenu(int idx, const QPoint &globalPos);
    QListWidget *m_list = nullptr;
};
