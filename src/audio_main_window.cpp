// Cửa sổ chính bản chỉ âm thanh — xem audio_main_window.h.
// Lưu/mở dự án, tự lưu, khôi phục bản nháp, Cỡ giao diện: giống ControlWindow
// (cùng định dạng .phatnhac), nhưng không có phần Video/YouTube.
#include "audio_main_window.h"

#include "about_dialog.h"
#include "app_state.h"
#include "audio_page.h"
#include "help_dialog.h"
#include "project_io.h"
#include "theme.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QStyle>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>

#include <QDesktopServices>
#include <QHBoxLayout>
#include <QPointer>
#include <QThreadPool>
#include <QUrl>

#include <cmath>

#ifdef HTE_STORE_LICENSE
#include "store_license.h"
#endif

#ifndef HTE_APP_VERSION
#define HTE_APP_VERSION "0.0.0-dev"
#endif
#ifndef HTE_APP_DISPLAY_NAME
#define HTE_APP_DISPLAY_NAME "HTE ProPlayer Audio"
#endif

namespace {

// Chạy test (--test*, *diag, *test): không ghi/xóa bản tự lưu và cài đặt thật.
bool isDiagnosticRun()
{
    static const bool diag = []() {
        const QStringList args = QCoreApplication::arguments();
        for (int i = 1; i < args.size(); ++i) {
            const QString &a = args[i];
            if (a.startsWith(QLatin1String("--test")) || a.endsWith(QLatin1String("diag"))
                || a.endsWith(QLatin1String("test")))
                return true;
        }
        return false;
    }();
    return diag;
}

QString autoSaveCachePath()
{
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return appData.isEmpty() ? QString() : QDir(appData).filePath("project-autosave.phatnhac");
}

bool isAutoSaveCachePath(const QString &path)
{
    return !path.isEmpty() && QFileInfo(path).absoluteFilePath() == autoSaveCachePath();
}

bool hasProjectContent(const AppState &state)
{
    if (state.playlists.size() > 1)
        return true;
    for (const Playlist &playlist : state.playlists) {
        if (!playlist.tracks.isEmpty() || playlist.name != QStringLiteral("Danh sách 1"))
            return true;
    }
    return false;
}

QString clearAutoSaveCache()
{
    if (isDiagnosticRun())
        return QString();
    const QString path = autoSaveCachePath();
    if (path.isEmpty() || !QFile::exists(path) || QFile::remove(path))
        return QString();
    return QString("Không xóa được bản tự lưu tạm: %1").arg(path);
}

bool isProjectFile(const QString &path)
{
    const QString suf = QFileInfo(path).suffix().toLower();
    return suf == QLatin1String("phatnhac") || suf == QLatin1String("json");
}

} // namespace

AudioMainWindow::AudioMainWindow(QWidget *parent) : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral(HTE_APP_DISPLAY_NAME "  v" HTE_APP_VERSION));
    const QRect available = QGuiApplication::primaryScreen()
                                ? QGuiApplication::primaryScreen()->availableGeometry()
                                : QRect(0, 0, 1240, 780);
    resize(qMin(1240, available.width() * 95 / 100), qMin(780, available.height() * 90 / 100));

    m_state = new AppState(this);

    auto *central = new QWidget;
    auto *v = new QVBoxLayout(central);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    // Dải báo dùng thử / hết hạn (chỉ hiện ở bản Microsoft Store đang dùng thử).
    m_trialBar = new QWidget(central);
    m_trialBar->setObjectName("trialBar");
    m_trialBar->setStyleSheet(QStringLiteral(
        "#trialBar { background: %1; } #trialBar QLabel { color: %2; font-weight: 600; }")
                                  .arg(theme::hex(theme::C::panel), theme::hex(theme::C::text)));
    {
        auto *h = new QHBoxLayout(m_trialBar);
        h->setContentsMargins(theme::kSp12, theme::kSp4, theme::kSp12, theme::kSp4);
        h->setSpacing(theme::kSp8);
        m_trialLbl = new QLabel(m_trialBar);
        m_trialLbl->setWordWrap(true);
        h->addWidget(m_trialLbl, 1);
        auto *buy = new QPushButton(tr("Mua trên Microsoft Store"), m_trialBar);
        buy->setObjectName("primaryBtn");
        connect(buy, &QPushButton::clicked, this, &AudioMainWindow::openStorePage);
        h->addWidget(buy);
    }
    m_trialBar->hide();
    v->addWidget(m_trialBar);

    m_audioPage = new AudioPage(m_state, central);
    v->addWidget(m_audioPage, 1);
    connect(m_audioPage, &AudioPage::status, this, &AudioMainWindow::setStatus);

    // Bản này chỉ có 1 hướng -> ẩn nút "Đổi hướng" của trang Âm thanh (nút do
    // AudioPage tự dựng; tìm theo tên trợ năng để không phải sửa audio_page.cpp).
    for (QPushButton *b : m_audioPage->findChildren<QPushButton *>()) {
        if (b->accessibleName() == QStringLiteral("Đổi hướng"))
            b->hide();
    }

    m_status = new QLabel("Sẵn sàng.");
    m_status->setObjectName("statusLabel");
    m_status->setWordWrap(true);
    m_status->setContentsMargins(theme::kSp12, theme::kSp4, theme::kSp12, theme::kSp4);
    v->addWidget(m_status);

    setCentralWidget(central);

    // ---------- Menu Tệp ----------
    QMenu *fileMenu = menuBar()->addMenu("&Tệp");
    QAction *actNew = fileMenu->addAction("Dự án mới");
    QAction *actOpen = fileMenu->addAction("Mở dự án…");
    QAction *actSave = fileMenu->addAction("Lưu dự án");
    QAction *actSaveAs = fileMenu->addAction("Lưu thành…");
    actNew->setShortcut(QKeySequence::New);
    actOpen->setShortcut(QKeySequence::Open);
    actSave->setShortcut(QKeySequence::Save);
    actSaveAs->setShortcut(QKeySequence::SaveAs);
    connect(actNew, &QAction::triggered, this, &AudioMainWindow::newProject);
    connect(actOpen, &QAction::triggered, this, &AudioMainWindow::openProject);
    connect(actSave, &QAction::triggered, this, &AudioMainWindow::saveProject);
    connect(actSaveAs, &QAction::triggered, this, &AudioMainWindow::saveProjectAs);

    // Cỡ giao diện: lưu % rồi áp ở lần mở app sau (QT_SCALE_FACTOR, xem main.cpp).
    fileMenu->addSeparator();
    {
        QMenu *scaleMenu = fileMenu->addMenu("Cỡ giao diện");
        const int cur = QSettings().value(QStringLiteral("ui/scalePercent"), 100).toInt();
        auto *grp = new QActionGroup(scaleMenu);
        grp->setExclusive(true);
        for (int pct : {60, 67, 75, 80, 90, 100, 110, 125}) {
            QAction *a = scaleMenu->addAction(pct == 100 ? QStringLiteral("100% (theo hệ thống)")
                                                         : QStringLiteral("%1%").arg(pct));
            a->setCheckable(true);
            a->setChecked(pct == cur);
            grp->addAction(a);
            connect(a, &QAction::triggered, this, [this, pct]() {
                QSettings().setValue(QStringLiteral("ui/scalePercent"), pct);
                QMessageBox::information(
                    this, "Cỡ giao diện",
                    QStringLiteral("Đã chọn cỡ %1%. Đóng rồi mở lại app để áp dụng.").arg(pct));
            });
        }
    }
    fileMenu->addSeparator();
    QAction *actQuit = fileMenu->addAction("Thoát");
    actQuit->setShortcut(QKeySequence::Quit);
    connect(actQuit, &QAction::triggered, this, &QWidget::close);

    // ---------- Menu Trợ giúp ----------
    QMenu *helpMenu = menuBar()->addMenu("Trợ &giúp");
    QAction *actHelp = helpMenu->addAction("Hướng dẫn");
    connect(actHelp, &QAction::triggered, this,
            [this]() { showHelp(this, "Hướng dẫn — Âm thanh", helpHtmlAudio()); });
    QAction *actAbout = helpMenu->addAction("Giới thiệu");
    connect(actAbout, &QAction::triggered, this, [this]() { AboutDialog(this).exec(); });

    setAcceptDrops(true);
    qApp->installEventFilter(this);

    if (!isDiagnosticRun())
        m_audioPage->loadAppSettings();
    m_audioPage->onPageShown();

    m_autoSaveTimer = new QTimer(this);
    m_autoSaveTimer->setInterval(3 * 60 * 1000);
    connect(m_autoSaveTimer, &QTimer::timeout, this, &AudioMainWindow::autoSaveProject);
    m_autoSaveTimer->start();
    if (QCoreApplication::arguments().size() == 1)
        QTimer::singleShot(0, this, &AudioMainWindow::recoverAutoSave);
    QTimer::singleShot(300, this, &AudioMainWindow::checkStoreLicense);

    // Màn phóng to mà chưa chọn cỡ giao diện: gợi ý 1 lần ở dòng trạng thái.
    if (!isDiagnosticRun()) {
        QTimer::singleShot(2500, this, [this]() {
            QSettings st;
            if (st.contains(QStringLiteral("ui/scalePercent"))
                || st.value(QStringLiteral("ui/scaleHintShown")).toBool())
                return;
            const QScreen *sc = screen();
            if (!sc)
                return;
            const qreal dpr = sc->devicePixelRatio();
            if (dpr < 1.24 || sc->availableGeometry().height() > 800)
                return;
            const int suggest = qBound(60, int(std::lround(100.0 / dpr)), 90);
            st.setValue(QStringLiteral("ui/scaleHintShown"), true);
            setStatus(QStringLiteral("Màn hình đang phóng to %1%, app thấy chật. Thử Tệp > Cỡ giao diện > %2% "
                                     "rồi mở lại app.")
                          .arg(int(std::lround(dpr * 100)))
                          .arg(suggest),
                      false);
        });
    }
}

void AudioMainWindow::addFiles(const QStringList &paths)
{
    if (m_locked)
        return;
    QStringList media;
    for (const QString &p : paths) {
        if (isProjectFile(p))
            openProjectFile(p);
        else
            media << p;
    }
    if (!media.isEmpty())
        m_audioPage->addFiles(media);
}

void AudioMainWindow::testPlayFirst() { m_audioPage->testPlayFirst(); }

void AudioMainWindow::setStatus(const QString &text, bool isError)
{
    // Màu lỗi: style.qss QLabel#statusLabel[error="true"]
    if (m_status->property("error").toBool() != isError) {
        m_status->setProperty("error", isError);
        m_status->style()->unpolish(m_status);
        m_status->style()->polish(m_status);
    }
    m_status->setText(isError ? "Lỗi: " + text : text);
}

bool AudioMainWindow::confirmAction(const QString &title, const QString &text)
{
    if (isDiagnosticRun())
        return true;
    return QMessageBox::question(this, title, text, QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
           == QMessageBox::Yes;
}

// ---------------------------------------------------------------- project ---

void AudioMainWindow::newProject()
{
    if (m_audioPage->isLive()
        && !confirmAction("Dự án mới", "Đang phát nhạc. Bỏ danh sách hiện tại để tạo dự án mới?"))
        return;
    m_state->cues.clear();
    m_state->ytQueue.clear();
    m_state->playlists.clear();
    Playlist pl;
    pl.id = QUuid::createUuid().toString(QUuid::Id128);
    pl.name = QStringLiteral("Danh sách 1");
    m_state->playlists.push_back(pl);
    m_projectPath.clear();
    m_audioPage->reloadFromState();
    const QString cacheError = clearAutoSaveCache();
    setStatus(cacheError.isEmpty() ? "Dự án mới." : cacheError, !cacheError.isEmpty());
}

bool AudioMainWindow::doSave(const QString &path)
{
    const QString err = ProjectIO::save(*m_state, path);
    if (!err.isEmpty()) {
        setStatus(err, true);
        return false;
    }
    m_projectPath = isAutoSaveCachePath(path) ? QString() : path;
    const QString cacheError = isAutoSaveCachePath(path) ? QString() : clearAutoSaveCache();
    setStatus(cacheError.isEmpty() ? "Đã lưu: " + path : cacheError, !cacheError.isEmpty());
    return true;
}

bool AudioMainWindow::loadProject(const QString &path)
{
    const QString err = ProjectIO::load(*m_state, path);
    if (!err.isEmpty()) {
        setStatus(err, true);
        return false;
    }
    m_projectPath = isAutoSaveCachePath(path) ? QString() : path;
    const QString cacheError = isAutoSaveCachePath(path) ? QString() : clearAutoSaveCache();
    m_audioPage->reloadFromState();
    setStatus(cacheError.isEmpty()
                  ? QString("Đã mở: %1 (%2 playlist)").arg(path).arg(m_state->playlists.size())
                  : cacheError,
              !cacheError.isEmpty());
    return true;
}

void AudioMainWindow::openProjectFile(const QString &path)
{
    if (!isProjectFile(path)) {
        m_audioPage->addFiles({path}); // file nhạc mở bằng app -> thêm vào danh sách
        return;
    }
    if (m_audioPage->isLive()
        && !confirmAction("Mở dự án", "Đang phát nhạc. Mở dự án khác sẽ thay danh sách hiện tại. Tiếp tục?"))
        return;
    loadProject(path);
}

void AudioMainWindow::saveProject()
{
    if (m_projectPath.isEmpty())
        saveProjectAs();
    else
        doSave(m_projectPath);
}

void AudioMainWindow::saveProjectAs()
{
    QString path = QFileDialog::getSaveFileName(this, "Lưu dự án", m_projectPath,
                                                "Dự án phát nhạc HTE ProPlayer (*.phatnhac)");
    if (path.isEmpty())
        return;
    if (!path.endsWith(".phatnhac", Qt::CaseInsensitive))
        path += ".phatnhac";
    doSave(path);
}

void AudioMainWindow::openProject()
{
    const QString path = QFileDialog::getOpenFileName(
        this, "Mở dự án", m_projectPath,
        "Dự án phát nhạc HTE ProPlayer (*.phatnhac *.json);;Tất cả (*.*)");
    if (path.isEmpty())
        return;
    openProjectFile(path);
}

void AudioMainWindow::autoSaveProject()
{
    if (isDiagnosticRun())
        return;
    m_audioPage->saveAppSettings();
    const bool toCache = m_projectPath.isEmpty() || isAutoSaveCachePath(m_projectPath);
    if (toCache && !hasProjectContent(*m_state))
        return;

    const QString path = toCache ? autoSaveCachePath() : m_projectPath;
    if (path.isEmpty()) {
        setStatus("Tự động lưu thất bại: không xác định được thư mục dữ liệu ứng dụng.", true);
        return;
    }
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        setStatus("Tự động lưu thất bại: không tạo được thư mục lưu dự án.", true);
        return;
    }
    const QString err = ProjectIO::save(*m_state, path);
    if (!err.isEmpty()) {
        setStatus("Tự động lưu thất bại: " + err, true);
        return;
    }
    if (!toCache) {
        const QString cacheError = clearAutoSaveCache();
        if (!cacheError.isEmpty()) {
            setStatus(cacheError, true);
            return;
        }
    }
    setStatus(toCache ? "Đã tự lưu bản nháp vào cache." : "Đã tự động lưu dự án.", false);
}

void AudioMainWindow::recoverAutoSave()
{
    const QString path = autoSaveCachePath();
    if (path.isEmpty() || !QFile::exists(path))
        return;

    const QString savedAt = QFileInfo(path).lastModified().toString("dd/MM/yyyy HH:mm");
    QMessageBox box(QMessageBox::Question, "Khôi phục bản tự lưu",
                    QString("Tìm thấy bản cache dự án được lưu lúc %1. Bạn muốn khôi phục không?")
                        .arg(savedAt),
                    QMessageBox::Yes | QMessageBox::No, this);
    box.setDefaultButton(QMessageBox::Yes);
    box.button(QMessageBox::Yes)->setText("Khôi phục");
    box.button(QMessageBox::No)->setText("Bỏ qua");
    if (QMessageBox::StandardButton(box.exec()) != QMessageBox::Yes) {
        const QString cacheError = clearAutoSaveCache();
        setStatus(cacheError.isEmpty() ? "Đã bỏ qua bản cache dự án." : cacheError,
                  !cacheError.isEmpty());
        return;
    }
    const QString err = ProjectIO::load(*m_state, path);
    if (!err.isEmpty()) {
        setStatus("Không khôi phục được bản cache: " + err, true);
        return;
    }
    m_projectPath.clear();
    m_audioPage->reloadFromState();
    setStatus(QString("Đã khôi phục bản cache lúc %1 (%2 playlist).")
                  .arg(savedAt)
                  .arg(m_state->playlists.size()));
}

// ------------------------------------------------------------------ events ---

bool AudioMainWindow::eventFilter(QObject *obj, QEvent *ev)
{
    if (ev->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(ev);
        // Có Ctrl -> để phím tắt menu (Ctrl+S/O/N) tự chạy.
        if (ke->modifiers() & Qt::ControlModifier)
            return QMainWindow::eventFilter(obj, ev);
        // Hộp thoại modal của chính app (sửa bài, hướng dẫn...) hoặc menu/danh
        // sách xổ xuống đang mở -> để chúng nhận phím.
        if (qApp->activeModalWidget() && qApp->activeModalWidget() != this)
            return QMainWindow::eventFilter(obj, ev);
        if (qApp->activePopupWidget())
            return QMainWindow::eventFilter(obj, ev);
        // Chỉ bắt phím khi cửa sổ này đang hoạt động.
        if (!isActiveWindow())
            return QMainWindow::eventFilter(obj, ev);
        QWidget *fw = qApp->focusWidget();
        auto *combo = qobject_cast<QComboBox *>(fw);
        const bool typing = fw
                            && (fw->inherits("QLineEdit") || fw->inherits("QTextEdit")
                                || fw->inherits("QPlainTextEdit") || fw->inherits("QAbstractSpinBox")
                                || (combo && combo->isEditable()));
        if (m_locked)
            return QMainWindow::eventFilter(obj, ev);
        if (!typing && m_audioPage->handleKey(ke))
            return true;
    }
    return QMainWindow::eventFilter(obj, ev);
}

void AudioMainWindow::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls())
        e->acceptProposedAction();
}

void AudioMainWindow::dropEvent(QDropEvent *e)
{
    QStringList paths;
    for (const QUrl &u : e->mimeData()->urls()) {
        const QString p = u.toLocalFile();
        if (!p.isEmpty())
            paths << p;
    }
    if (paths.isEmpty() || m_locked)
        return;
    addFiles(paths);
    e->acceptProposedAction();
}

void AudioMainWindow::closeEvent(QCloseEvent *e)
{
    // Chỉ hỏi khi NGƯỜI DÙNG bấm đóng — close() từ code/test không bị chặn.
    if (e->spontaneous() && m_audioPage->isLive()
        && !confirmAction("Thoát " HTE_APP_DISPLAY_NAME, "Đang phát nhạc. Thoát thật không?")) {
        e->ignore();
        return;
    }
    autoSaveProject();
    QMainWindow::closeEvent(e);
}

void AudioMainWindow::changeEvent(QEvent *e)
{
    // Quay lại app (vd vừa mua xong trong Microsoft Store) -> hỏi lại giấy phép.
    if (e->type() == QEvent::ActivationChange && isActiveWindow())
        checkStoreLicense();
    QMainWindow::changeEvent(e);
}

// ------------------------------------------------------- giấy phép Store ---

void AudioMainWindow::checkStoreLicense()
{
#ifdef HTE_STORE_LICENSE
    if (m_licenseCheckRunning)
        return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_lastLicenseCheckMs > 0 && now - m_lastLicenseCheckMs < 5000)
        return; // không hỏi Store dồn dập mỗi lần bấm qua lại giữa các cửa sổ
    m_lastLicenseCheckMs = now;
    m_licenseCheckRunning = true;
    QPointer<AudioMainWindow> self(this);
    // GetAppLicenseAsync().get() chặn luồng -> chạy ở luồng nền, trả kết quả về
    // luồng giao diện qua qApp (luôn sống lâu hơn cửa sổ).
    QThreadPool::globalInstance()->start([self]() {
        const storelicense::Info info = storelicense::query();
        QMetaObject::invokeMethod(
            qApp,
            [self, info]() {
                if (!self)
                    return;
                self->m_licenseCheckRunning = false;
                self->applyStoreLicense(info.packaged, info.queried, info.isActive, info.isTrial,
                                        qint64(info.expiresUnixMs),
                                        QString::fromStdWString(info.packageFamilyName));
            },
            Qt::QueuedConnection);
    });
#endif
}

void AudioMainWindow::applyStoreLicense(bool packaged, bool queried, bool isActive, bool isTrial,
                                        qint64 expiresUnixMs, const QString &pfn)
{
    m_packageFamilyName = pfn;
    // Không chạy trong gói MSIX, hỏi Store lỗi, hoặc đã mua: không khoá, ẩn dải báo.
    if (!packaged || !queried || !isTrial) {
        m_trialBar->hide();
        setLocked(false);
        return;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool expired = !isActive || (expiresUnixMs > 0 && expiresUnixMs <= now);
    if (!expired) {
        const qint64 leftMs = expiresUnixMs > now ? expiresUnixMs - now : 0;
        const int days = int((leftMs + 86400000 - 1) / 86400000);
        if (expiresUnixMs > 0)
            m_trialLbl->setText(tr("Bản dùng thử: còn %n ngày. Mua để dùng tiếp sau khi hết hạn.", nullptr, days));
        else
            m_trialLbl->setText(tr("Bản dùng thử. Mua để dùng tiếp sau khi hết hạn."));
        m_trialBar->show();
        setLocked(false);
        return;
    }
    m_trialLbl->setText(tr("Đã hết hạn dùng thử. Mua trên Microsoft Store để tiếp tục dùng."));
    m_trialBar->show();
    // Đang phát nhạc thì KHÔNG cắt ngang (có thể đang giữa show) — khoá ở lần
    // kiểm tra sau, khi đã dừng nhạc.
    if (m_audioPage->isLive())
        return;
    setLocked(true);
    if (!m_expiredNoticeShown) {
        m_expiredNoticeShown = true;
        QMessageBox box(QMessageBox::Information, tr("Hết hạn dùng thử"),
                        tr("7 ngày dùng thử đã hết. Mua %1 trên Microsoft Store để tiếp tục phát nhạc. "
                           "Danh sách nhạc và dự án của bạn vẫn được giữ nguyên.")
                            .arg(QStringLiteral(HTE_APP_DISPLAY_NAME)),
                        QMessageBox::NoButton, this);
        QPushButton *buy = box.addButton(tr("Mua ngay"), QMessageBox::AcceptRole);
        box.addButton(tr("Để sau"), QMessageBox::RejectRole);
        box.exec();
        if (box.clickedButton() == buy)
            openStorePage();
    }
}

void AudioMainWindow::setLocked(bool locked)
{
    if (m_locked == locked)
        return;
    m_locked = locked;
    m_audioPage->setEnabled(!locked);
}

void AudioMainWindow::openStorePage()
{
    // Trang của app trong Microsoft Store, tìm theo Package Family Name (biết
    // được lúc chạy, không cần ghi cứng Store ID). Mua xong quay lại app ->
    // changeEvent() hỏi lại giấy phép và tự mở khoá.
    if (m_packageFamilyName.isEmpty()) {
        setStatus(tr("Bản này không cài từ Microsoft Store."), true);
        return;
    }
    QDesktopServices::openUrl(QUrl(QStringLiteral("ms-windows-store://pdp/?PFN=") + m_packageFamilyName));
}
