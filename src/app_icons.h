#pragma once

#include <QIcon>
#include <QPushButton>
#include <QSize>
#include <QString>

inline QIcon uiIcon(const char *name)
{
    return QIcon(QStringLiteral(":/icons/") + QString::fromLatin1(name) + QStringLiteral(".svg"));
}

inline void setUiIcon(QPushButton *button, const char *name, int size = 18)
{
    button->setIcon(uiIcon(name));
    button->setIconSize(QSize(size, size));
}
