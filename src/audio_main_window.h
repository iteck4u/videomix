// Cửa sổ chính của BẢN CHỈ ÂM THANH (build với -DHTE_AUDIO_ONLY=ON).
// Chỉ chứa trang Âm thanh (AudioPage) + menu Tệp / Trợ giúp + dòng trạng thái.
// Không có hướng Video, màn chiếu, capture, xem trước, YouTube, kiểm tra cập nhật
// (bản Store cập nhật qua Microsoft Store). Bản đầy đủ vẫn dùng ControlWindow.
#pragma once

#include <QMainWindow>
#include <QString>
#include <QStringList>

#include <QByteArray>

class AppState;
class AudioPage;
class QLabel;
class QMenu;
class QTimer;
class UpdateChecker;

class AudioMainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit AudioMainWindow(QWidget *parent = nullptr);

    void addFiles(const QStringList &paths);    // tham số dòng lệnh / kéo-thả / mở bằng app
    void openProjectFile(const QString &path);
    void skipAutoSaveRecovery() { m_skipRecovery = true; } // mở app bằng 1 file -> không hỏi khôi phục  // .phatnhac: bấm đúp, Finder (QFileOpenEvent)
    void testPlayFirst();                       // --audioplay

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override;
    void dragEnterEvent(class QDragEnterEvent *e) override;
    void dropEvent(class QDropEvent *e) override;
    void closeEvent(class QCloseEvent *e) override;
    void changeEvent(QEvent *e) override;

private:
    void setStatus(const QString &text, bool isError = false);
    bool confirmAction(const QString &title, const QString &text);
    void newProject();
    void openProject();
    void saveProject();
    void saveProjectAs();
    bool doSave(const QString &path);
    bool loadProject(const QString &path);
    void autoSaveProject();
    void recoverAutoSave();

    // --- Lưu file kỹ ---
    QByteArray contentSignature() const;   // dấu nội dung dự án (bỏ qua độ dài bài tự dò)
    bool isDirty() const;                  // có thay đổi chưa lưu
    void markSaved();                      // nội dung hiện tại = đã lưu
    void updateTitle();                    // tên file + dấu ● khi chưa lưu
    bool maybeSave(const QString &title);  // hỏi Lưu / Không lưu / Hủy; false = hủy thao tác
    int relinkMissingFiles(const QString &projectPath, int *stillMissing); // tìm lại file nhạc bị dời
    void addRecent(const QString &path);
    void rebuildRecentMenu();
    void buildLanguageMenu(QMenu *parent);

    // Giấy phép Microsoft Store: dùng thử 7 ngày rồi mua (chỉ bản Store trên
    // Windows, HTE_STORE_LICENSE). Các bản khác: hàm rỗng, không khoá gì.
    void checkStoreLicense();
    void applyStoreLicense(bool packaged, bool queried, bool isActive, bool isTrial,
                           qint64 expiresUnixMs, const QString &pfn);
    void openStorePage();
    void setLocked(bool locked);

    AppState *m_state = nullptr;
    QWidget *m_trialBar = nullptr;
    QLabel *m_trialLbl = nullptr;
    QString m_packageFamilyName;
    bool m_locked = false;
    bool m_expiredNoticeShown = false;
    bool m_licenseCheckRunning = false;
    qint64 m_lastLicenseCheckMs = 0;
    AudioPage *m_audioPage = nullptr;
    QLabel *m_status = nullptr;
    QTimer *m_autoSaveTimer = nullptr;
    QString m_projectPath;
    bool m_skipRecovery = false; // đã mở 1 file dự án (Finder/menu) -> bỏ hỏi khôi phục bản nháp
    QByteArray m_savedSig;           // dấu nội dung lúc lưu/mở gần nhất
    QString m_backedUpPath;          // đã sao lưu .bak cho file này trong phiên chưa
    QMenu *m_recentMenu = nullptr;
    QTimer *m_titleTimer = nullptr;
    UpdateChecker *m_updater = nullptr; // null khi cài từ Store (Store tự cập nhật)
};
