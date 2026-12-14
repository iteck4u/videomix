// macOS: bấm đúp file .phatnhac trong Finder (hoặc "Mở bằng" app) KHÔNG đưa đường
// dẫn qua argv mà gửi QFileOpenEvent tới QApplication. Sự kiện này có thể tới rất
// sớm — trong lúc cửa sổ chính còn đang dựng (QWebEngine, libVLC... có thể chạy
// vòng sự kiện) — TRƯỚC khi kịp gắn bộ lọc sự kiện. Bản cũ gắn bộ lọc sau
// window.show() nên sự kiện bị bỏ qua: app mở lên trống trơn.
//
// Cách sửa: bắt FileOpen ngay trong QApplication (từ lúc tạo app), giữ lại các
// đường dẫn tới trước khi có cửa sổ, rồi giao cho cửa sổ khi nó sẵn sàng.
#pragma once

#include <QApplication>
#include <QFileOpenEvent>
#include <QPointer>
#include <QStringList>
#include <QTimer>
#include <QUrl>

#include <functional>

class FileOpenApp : public QApplication
{
public:
    FileOpenApp(int &argc, char **argv) : QApplication(argc, argv) {}

    // Ghi nhật ký (haitu-debug.log) để chẩn đoán khi người dùng báo lỗi.
    void setLogger(std::function<void(const QString &)> log) { m_log = std::move(log); }

    // Gắn hàm mở file. Trả true nếu đã có file chờ (tới trước khi gắn) — khi đó
    // cửa sổ nên bỏ hỏi "Khôi phục bản tự lưu" vì người dùng đang mở 1 file cụ thể.
    bool setFileOpenHandler(QObject *ctx, std::function<void(const QString &)> fn)
    {
        m_ctx = ctx;
        m_fn = std::move(fn);
        const QStringList pending = m_pending;
        m_pending.clear();
        for (const QString &p : pending)
            deliver(p);
        return !pending.isEmpty();
    }

protected:
    bool event(QEvent *e) override
    {
        if (e->type() == QEvent::FileOpen) {
            auto *fe = static_cast<QFileOpenEvent *>(e);
            QString p = fe->file();
            if (p.isEmpty())
                p = fe->url().toLocalFile();
            if (m_log)
                m_log(QStringLiteral("FileOpen: ") + p + (m_fn ? QString() : QStringLiteral(" (chờ cửa sổ)")));
            if (!p.isEmpty()) {
                if (m_fn)
                    deliver(p);
                else
                    m_pending << p;
            }
            return true;
        }
        return QApplication::event(e);
    }

private:
    void deliver(const QString &p)
    {
        // Chạy ở vòng sự kiện sau: không mở hộp thoại/nạp dự án ngay trong event().
        auto fn = m_fn;
        QObject *ctx = m_ctx ? m_ctx.data() : this;
        QTimer::singleShot(0, ctx, [fn, p]() { fn(p); });
    }

    QStringList m_pending;
    QPointer<QObject> m_ctx;
    std::function<void(const QString &)> m_fn;
    std::function<void(const QString &)> m_log;
};
