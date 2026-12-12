// Hộp nhập 1 dòng chữ với nút tiếng Việt ("Đồng ý" / "Hủy") — thay
// QInputDialog::getText (nút "OK/Cancel" tiếng Anh). Cùng cách dùng, cùng kết
// quả: *ok = đã bấm Đồng ý; trả về chữ đã nhập (rỗng nếu Hủy).
#pragma once

#include <QCoreApplication>
#include <QInputDialog>
#include <QLineEdit>
#include <QString>

namespace viinput {

inline QString getText(QWidget *parent, const QString &title, const QString &label,
                       const QString &text, bool *ok)
{
    QInputDialog d(parent);
    d.setInputMode(QInputDialog::TextInput);
    d.setWindowTitle(title);
    d.setLabelText(label);
    d.setTextEchoMode(QLineEdit::Normal);
    d.setTextValue(text);
    d.setOkButtonText(QCoreApplication::translate("ViInput", "Đồng ý"));
    d.setCancelButtonText(QCoreApplication::translate("ViInput", "Hủy"));
    const bool accepted = d.exec() == QDialog::Accepted;
    if (ok)
        *ok = accepted;
    return accepted ? d.textValue() : QString();
}

} // namespace viinput
