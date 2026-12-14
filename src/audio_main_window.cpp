// Cửa sổ chính bản chỉ âm thanh — xem audio_main_window.h.
// Lưu/mở dự án (cùng định dạng .phatnhac với bản đầy đủ), tự lưu, khôi phục bản
// nháp, Cỡ giao diện, Ngôn ngữ, giấy phép Microsoft Store (dùng thử 7 ngày).
#include "audio_main_window.h"

#include "audio_engine.h"

#include "about_dialog.h"
#include "app_language.h"
#include "app_state.h"
#include "audio_page.h"
#include "help_dialog.h"
#include "project_io.h"
#include "theme.h"
#ifndef HTE_NO_UPDATER
#include "update_checker.h"
#endif

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QByteArrayView>
#include <QCloseEvent>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHash>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QStyle>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>

#include <cmath>

#ifdef HTE_STORE_LICENSE
#include "store_license.h"
#endif

// Cài từ Microsoft Store (gói MSIX): Store tự cập nhật -> tắt kiểm tra cập nhật.
// Cài bằng HTEAudioSetup.exe / bản giải nén: kiểm tra trên server (kênh "hte-audio").
// Bản Store (HTE_STORE_EDITION) không có mã kiểm tra cập nhật (HTE_NO_UPDATER).
#ifndef HTE_NO_UPDATER
static bool installedFromStorePackage()
{
#ifdef HTE_STORE_LICENSE
    return storelicense::isPackaged();
#else
    return false;
#endif
}
#endif

#ifndef HTE_APP_VERSION
#define HTE_APP_VERSION "0.0.0-dev"
#endif
#ifndef HTE_APP_DISPLAY_NAME
#define HTE_APP_DISPLAY_NAME "HTE ProPlayer Audio"
#endif
#ifndef HTE_PROJECT_BRAND
#define HTE_PROJECT_BRAND "HTE ProPlayer"
#endif

namespace {

constexpr int kAutoSaveMs = 60 * 1000; // tự lưu mỗi 1 phút (chỉ khi có thay đổi)
constexpr int kMaxRecent = 8;

QString trw(const char *s) { return QCoreApplication::translate("AudioMainWindow", s); }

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

// Tên playlist đầu tiên của dự án trống (đã dịch theo ngôn ngữ giao diện).
QString defaultPlaylistName()
{
    return trw("Danh sách 1");
}

bool hasProjectContent(const AppState &state)
{
    if (state.playlists.size() > 1)
        return true;
    for (const Playlist &playlist : state.playlists) {
        if (!playlist.tracks.isEmpty()
            || (playlist.name != QStringLiteral("Danh sách 1") && playlist.name != defaultPlaylistName()))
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
    return trw("Không xóa được bản tự lưu tạm: %1").arg(QDir::toNativeSeparators(path));
}

bool isProjectFile(const QString &path)
{
    const QString suf = QFileInfo(path).suffix().toLower();
    return suf == QLatin1String("phatnhac") || suf == QLatin1String("json");
}

QString projectFilter()
{
    // Bản Store: "Dự án Music Play Show (*.phatnhac)"
    return QCoreApplication::translate("AudioMainWindow", "Dự án %1 (*.phatnhac)")
        .arg(QStringLiteral(HTE_PROJECT_BRAND));
}

QString defaultProjectDir()
{
    const QString last = QSettings().value(QStringLiteral("project/lastDir")).toString();
    if (!last.isEmpty() && QFileInfo(last).isDir())
        return last;
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
}

void rememberProjectDir(const QString &filePath)
{
    QSettings().setValue(QStringLiteral("project/lastDir"), QFileInfo(filePath).absolutePath());
}

} // namespace

AudioMainWindow::AudioMainWindow(QWidget *parent) : QMainWindow(parent)
{
    const QRect available = QGuiApplication::primaryScreen()
                                ? QGuiApplication::primaryScreen()->availableGeometry()
                                : QRect(0, 0, 1240, 780);
    resize(qMin(1240, available.width() * 95 / 100), qMin(780, available.height() * 90 / 100));

    m_state = new AppState(this);
    // Dự án trống: đặt tên playlist đầu theo ngôn ngữ giao diện.
    if (m_state->playlists.size() == 1 && m_state->playlists[0].tracks.isEmpty()
        && m_state->playlists[0].name == QStringLiteral("Danh sách 1"))
        m_state->playlists[0].name = defaultPlaylistName();

    auto *central = new QWidget;
    auto *v = new QVBoxLayout(central);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    // Dải báo dùng thử / hết hạn (chỉ hiện ở bản Microsoft Store đang dùng thử).
    m_trialBar = new QWidget(central);
    m_trialBar->setObjectName("trialBar");
    m_trialBar->setAttribute(Qt::WA_StyledBackground, true);
    m_trialBar->setStyleSheet(QStringLiteral("#trialBar { background: %1; border-bottom: 1px solid %2; }"
                                             " #trialBar QLabel { color: %3; font-weight: 600; }")
                                  .arg(theme::hex(theme::C::bg1), theme::hex(theme::C::go),
                                       theme::hex(theme::C::text)));
    {
        auto *h = new QHBoxLayout(m_trialBar);
        h->setContentsMargins(theme::kSp12, theme::kSp4, theme::kSp12, theme::kSp4);
        h->setSpacing(theme::kSp8);
        m_trialLbl = new QLabel(m_trialBar);
        m_trialLbl->setWordWrap(true);
        h->addWidget(m_trialLbl, 1);
        auto *buy = new QPushButton(tr("Mua trên Microsoft Store"), m_trialBar);
        connect(buy, &QPushButton::clicked, this, &AudioMainWindow::openStorePage);
        h->addWidget(buy);
    }
    m_trialBar->hide();
    v->addWidget(m_trialBar);

    m_audioPage = new AudioPage(m_state, central);
    v->addWidget(m_audioPage, 1);
    connect(m_audioPage, &AudioPage::status, this, &AudioMainWindow::setStatus);

    // Bản này chỉ có 1 hướng -> ẩn nút "Đổi hướng" của trang Âm thanh (nút do
    // AudioPage tự dựng; nhận theo tên trợ năng, gốc hoặc đã dịch).
    for (QPushButton *b : m_audioPage->findChildren<QPushButton *>()) {
        if (b->objectName() == QLatin1String("audioBackBtn")
            || b->accessibleName() == QStringLiteral("Đổi hướng")
            || b->accessibleName() == AudioPage::tr("Đổi hướng"))
            b->hide();
    }

    m_status = new QLabel(tr("Sẵn sàng."));
    m_status->setObjectName("statusLabel");
    m_status->setWordWrap(true);
    m_status->setContentsMargins(theme::kSp12, theme::kSp4, theme::kSp12, theme::kSp4);
    v->addWidget(m_status);

    setCentralWidget(central);

    // ---------- Menu Tệp ----------
    QMenu *fileMenu = menuBar()->addMenu(tr("&Tệp"));
    QAction *actNew = fileMenu->addAction(tr("Dự án mới"));
    QAction *actOpen = fileMenu->addAction(tr("Mở dự án…"));
    m_recentMenu = fileMenu->addMenu(tr("Mở gần đây"));
    QAction *actSave = fileMenu->addAction(tr("Lưu dự án"));
    QAction *actSaveAs = fileMenu->addAction(tr("Lưu thành…"));
    actNew->setShortcut(QKeySequence::New);
    actOpen->setShortcut(QKeySequence::Open);
    actSave->setShortcut(QKeySequence::Save);
    actSaveAs->setShortcut(QKeySequence::SaveAs);
    connect(actNew, &QAction::triggered, this, &AudioMainWindow::newProject);
    connect(actOpen, &QAction::triggered, this, &AudioMainWindow::openProject);
    connect(actSave, &QAction::triggered, this, &AudioMainWindow::saveProject);
    connect(actSaveAs, &QAction::triggered, this, &AudioMainWindow::saveProjectAs);
    rebuildRecentMenu();

    // Cỡ giao diện: lưu % rồi áp ở lần mở app sau (QT_SCALE_FACTOR, xem main.cpp).
    fileMenu->addSeparator();
    {
        QMenu *scaleMenu = fileMenu->addMenu(tr("Cỡ giao diện"));
        const int cur = QSettings().value(QStringLiteral("ui/scalePercent"), 100).toInt();
        auto *grp = new QActionGroup(scaleMenu);
        grp->setExclusive(true);
        for (int pct : {60, 67, 75, 80, 90, 100, 110, 125}) {
            QAction *a = scaleMenu->addAction(pct == 100 ? tr("100% (theo hệ thống)")
                                                         : QStringLiteral("%1%").arg(pct));
            a->setCheckable(true);
            a->setChecked(pct == cur);
            grp->addAction(a);
            connect(a, &QAction::triggered, this, [this, pct]() {
                QSettings().setValue(QStringLiteral("ui/scalePercent"), pct);
                QMessageBox::information(this, tr("Cỡ giao diện"),
                                         tr("Đã chọn cỡ %1%. Đóng rồi mở lại app để áp dụng.").arg(pct));
            });
        }
    }
    buildLanguageMenu(fileMenu);
#ifndef HTE_NO_UPDATER
    if (!installedFromStorePackage()) {
        m_updater = new UpdateChecker(this);
        connect(m_updater, &UpdateChecker::statusMessage, this, &AudioMainWindow::setStatus);
        QAction *actUpdate = fileMenu->addAction(tr("Kiểm tra cập nhật…"));
        connect(actUpdate, &QAction::triggered, this, [this]() { m_updater->check(false); });
    }
#endif
    QAction *actAudioLog = fileMenu->addAction(tr("Mở nhật ký âm thanh"));
    connect(actAudioLog, &QAction::triggered, this, [this]() {
        const QString path = AudioEngine::logPath();
        if (!QFileInfo::exists(path)) {
            setStatus(tr("Chưa có lần hụt tiếng nào được ghi."), false);
            return;
        }
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    });
    fileMenu->addSeparator();
    QAction *actQuit = fileMenu->addAction(tr("Thoát"));
    actQuit->setShortcut(QKeySequence::Quit);
    connect(actQuit, &QAction::triggered, this, &QWidget::close);

    // ---------- Menu Trợ giúp ----------
    QMenu *helpMenu = menuBar()->addMenu(tr("Trợ &giúp"));
    QAction *actHelp = helpMenu->addAction(tr("Hướng dẫn"));
    connect(actHelp, &QAction::triggered, this,
            [this]() { showHelp(this, tr("Hướng dẫn — Âm thanh"), helpHtmlAudio()); });
    QAction *actLicenses = helpMenu->addAction(tr("Giấy phép phần mềm nguồn mở"));
    connect(actLicenses, &QAction::triggered, this, [this]() {
        QFile f(QStringLiteral(":/THIRD_PARTY_NOTICES.txt"));
        QString text;
        if (f.open(QIODevice::ReadOnly | QIODevice::Text))
            text = QString::fromUtf8(f.readAll());
        showHelp(this, tr("Giấy phép phần mềm nguồn mở"),
                 QStringLiteral("<pre style='white-space:pre-wrap'>") + text.toHtmlEscaped()
                     + QStringLiteral("</pre>"));
    });
    QAction *actAbout = helpMenu->addAction(tr("Giới thiệu"));
    connect(actAbout, &QAction::triggered, this, [this]() { AboutDialog(this).exec(); });

    setAcceptDrops(true);
    qApp->installEventFilter(this);

    if (!isDiagnosticRun())
        m_audioPage->loadAppSettings();
    m_audioPage->onPageShown();
    markSaved();

    m_autoSaveTimer = new QTimer(this);
    m_autoSaveTimer->setInterval(kAutoSaveMs);
    connect(m_autoSaveTimer, &QTimer::timeout, this, &AudioMainWindow::autoSaveProject);
    m_autoSaveTimer->start();
    // Dấu ● (chưa lưu) trên tiêu đề cửa sổ: trang Âm thanh sửa thẳng dữ liệu,
    // không báo tín hiệu -> so dấu nội dung định kỳ (rẻ: vài trăm bài).
    m_titleTimer = new QTimer(this);
    m_titleTimer->setInterval(1500);
    connect(m_titleTimer, &QTimer::timeout, this, &AudioMainWindow::updateTitle);
    m_titleTimer->start();

    if (QCoreApplication::arguments().size() == 1) {
#ifdef Q_OS_MACOS
        // macOS: file bấm đúp trong Finder tới sau khi app chạy (QFileOpenEvent),
        // không qua argv -> chờ 1 chút rồi mới hỏi khôi phục bản tự lưu.
        QTimer::singleShot(1200, this, &AudioMainWindow::recoverAutoSave);
#else
        QTimer::singleShot(0, this, &AudioMainWindow::recoverAutoSave);
#endif
    }
    QTimer::singleShot(300, this, &AudioMainWindow::checkStoreLicense);
#ifndef HTE_NO_UPDATER
    if (m_updater && !isDiagnosticRun()) // test/chẩn đoán: không gọi mạng
        QTimer::singleShot(4000, this, [this]() { m_updater->check(true); });
#endif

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
            setStatus(tr("Màn hình đang phóng to %1%, app thấy chật. Thử Tệp > Cỡ giao diện > %2% "
                         "rồi mở lại app.")
                          .arg(int(std::lround(dpr * 100)))
                          .arg(suggest),
                      false);
        });
    }
}

void AudioMainWindow::buildLanguageMenu(QMenu *parent)
{
    QMenu *langMenu = parent->addMenu(tr("Ngôn ngữ") + QStringLiteral(" / Language"));
    const QString saved = applang::savedSetting();
    auto *grp = new QActionGroup(langMenu);
    grp->setExclusive(true);
    auto addLang = [&](const QString &code, const QString &label) {
        QAction *a = langMenu->addAction(label);
        a->setCheckable(true);
        a->setChecked(saved == code);
        grp->addAction(a);
        connect(a, &QAction::triggered, this, [this, code]() {
            QSettings().setValue(QStringLiteral("ui/language"), code);
            QMessageBox::information(this, tr("Ngôn ngữ"),
                                     tr("Đóng rồi mở lại app để đổi ngôn ngữ.")
                                         + QStringLiteral("\n\nRestart the app to change the language."));
        });
        return a;
    };
    QAction *autoAct = addLang(QStringLiteral("auto"), tr("Theo hệ thống"));
    bool anyChecked = autoAct->isChecked();
    langMenu->addSeparator();
    for (const applang::Language &l : applang::all()) {
        QAction *a = addLang(QString::fromLatin1(l.code), QString::fromUtf8(l.nativeName));
        anyChecked = anyChecked || a->isChecked();
    }
    if (!anyChecked)
        autoAct->setChecked(true);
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
    m_status->setText(isError ? tr("Lỗi: %1").arg(text) : text);
}

bool AudioMainWindow::confirmAction(const QString &title, const QString &text)
{
    if (isDiagnosticRun())
        return true;
    return QMessageBox::question(this, title, text, QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
           == QMessageBox::Yes;
}

// ------------------------------------------------------- trạng thái lưu ---

QByteArray AudioMainWindow::contentSignature() const
{
    // Mọi thứ người dùng sửa được; BỎ durationMs (app tự dò lại sau khi mở,
    // không phải thay đổi của người dùng -> không được làm hiện dấu "chưa lưu").
    QCryptographicHash h(QCryptographicHash::Sha1);
    auto add = [&h](const QString &s) {
        h.addData(QByteArrayView(s.toUtf8()));
        h.addData(QByteArrayView("\x1f", 1));
    };
    for (const Playlist &pl : m_state->playlists) {
        add(QStringLiteral("P"));
        add(pl.id);
        add(pl.name);
        for (const Track &t : pl.tracks) {
            add(t.id);
            add(t.filePath);
            add(t.name);
            add(QString::number(t.volume));
            add(QString::number(t.inPointMs));
            add(QString::number(t.outPointMs));
            add(QString::number(t.fadeInMs));
            add(QString::number(t.fadeOutMs));
            add(t.endBehavior);
            add(t.hotkey);
            add(QString::number(t.chorusMs));
        }
    }
    return h.result();
}

bool AudioMainWindow::isDirty() const
{
    return contentSignature() != m_savedSig;
}

void AudioMainWindow::markSaved()
{
    m_savedSig = contentSignature();
    updateTitle();
}

void AudioMainWindow::updateTitle()
{
    const QString name = m_projectPath.isEmpty() ? tr("Dự án chưa lưu")
                                                 : QFileInfo(m_projectPath).fileName();
    const bool dirty = isDirty() && (hasProjectContent(*m_state) || !m_projectPath.isEmpty());
    const QString title = QStringLiteral("%1%2 — " HTE_APP_DISPLAY_NAME "  v" HTE_APP_VERSION)
                              .arg(dirty ? QStringLiteral("● ") : QString(), name);
    if (windowTitle() != title)
        setWindowTitle(title);
}

bool AudioMainWindow::maybeSave(const QString &title)
{
    if (isDiagnosticRun() || !isDirty())
        return true;
    if (m_projectPath.isEmpty() && !hasProjectContent(*m_state))
        return true;
    QMessageBox box(QMessageBox::Question, title,
                    m_projectPath.isEmpty()
                        ? tr("Danh sách nhạc chưa được lưu thành file. Lưu lại không?")
                        : tr("Dự án \"%1\" có thay đổi chưa lưu. Lưu lại không?")
                              .arg(QFileInfo(m_projectPath).fileName()),
                    QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
    box.setDefaultButton(QMessageBox::Save);
    box.button(QMessageBox::Save)->setText(tr("Lưu"));
    box.button(QMessageBox::Discard)->setText(tr("Không lưu"));
    box.button(QMessageBox::Cancel)->setText(tr("Hủy"));
    const int answer = box.exec();
    if (answer == QMessageBox::Cancel)
        return false;
    if (answer == QMessageBox::Save) {
        saveProject();
        return !isDirty(); // hủy hộp "Lưu thành" hoặc lưu lỗi -> không làm tiếp
    }
    return true; // Không lưu
}

// ---------------------------------------------------------------- project ---

void AudioMainWindow::newProject()
{
    if (m_audioPage->isLive()
        && !confirmAction(tr("Dự án mới"), tr("Đang phát nhạc. Bỏ danh sách hiện tại để tạo dự án mới?")))
        return;
    if (!maybeSave(tr("Dự án mới")))
        return;
    m_state->cues.clear();
    m_state->ytQueue.clear();
    m_state->playlists.clear();
    Playlist pl;
    pl.id = QUuid::createUuid().toString(QUuid::Id128);
    pl.name = defaultPlaylistName();
    m_state->playlists.push_back(pl);
    m_projectPath.clear();
    m_backedUpPath.clear();
    m_audioPage->reloadFromState();
    markSaved();
    const QString cacheError = clearAutoSaveCache();
    setStatus(cacheError.isEmpty() ? tr("Dự án mới.") : cacheError, !cacheError.isEmpty());
}

bool AudioMainWindow::doSave(const QString &path)
{
    if (path.isEmpty())
        return false;
    const bool toCache = isAutoSaveCachePath(path);
    // Lần ĐẦU ghi đè 1 file dự án có sẵn trong phiên: giữ bản cũ thành .bak
    // (lỡ tay xoá bài rồi lưu vẫn lấy lại được bản trước).
    if (!toCache && QFile::exists(path) && m_backedUpPath != path) {
        const QString bak = path + QStringLiteral(".bak");
        QFile::remove(bak);
        if (QFile::copy(path, bak))
            m_backedUpPath = path;
    }
    // ProjectIO::save ghi qua QSaveFile: file cũ chỉ bị thay khi file mới đã
    // ghi xong trọn vẹn (mất điện / rút USB giữa chừng không làm hỏng file).
    const QString err = ProjectIO::save(*m_state, path);
    if (!err.isEmpty()) {
        setStatus(err, true);
        return false;
    }
    if (toCache)
        return true;
    m_projectPath = path;
    markSaved();
    addRecent(path);
    rememberProjectDir(path);
    const QString cacheError = clearAutoSaveCache();
    setStatus(cacheError.isEmpty() ? tr("Đã lưu: %1").arg(QDir::toNativeSeparators(path)) : cacheError,
              !cacheError.isEmpty());
    return true;
}

int AudioMainWindow::relinkMissingFiles(const QString &projectPath, int *stillMissing)
{
    // File nhạc bị dời cùng thư mục dự án (chép sang máy khác, đổi ổ đĩa...):
    // tìm file CÙNG TÊN trong thư mục dự án và các thư mục con.
    *stillMissing = 0;
    QList<Track *> missing;
    for (Playlist &pl : m_state->playlists)
        for (Track &t : pl.tracks)
            if (!t.filePath.isEmpty() && !QFileInfo::exists(t.filePath))
                missing << &t;
    if (missing.isEmpty())
        return 0;

    QHash<QString, QString> byName; // tên file (chữ thường) -> đường dẫn đầu tiên tìm thấy
    if (!projectPath.isEmpty()) {
        const QString root = QFileInfo(projectPath).absolutePath();
        const int rootDepth = QDir::cleanPath(root).count('/');
        QDirIterator it(root, QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
        int scanned = 0;
        while (it.hasNext() && scanned < 20000) { // giới hạn: dự án đặt ở gốc ổ đĩa
            const QString p = it.next();
            ++scanned;
            if (QDir::cleanPath(p).count('/') - rootDepth > 4)
                continue;
            const QString key = it.fileName().toLower();
            if (!byName.contains(key))
                byName.insert(key, p);
        }
    }
    int fixed = 0;
    for (Track *t : missing) {
        // Hiểu cả đường dẫn Windows ("C:\\Nhac\\a.mp3") khi mở trên Mac.
        const QString key = ProjectIO::fileNameAnyOs(t->filePath).toLower();
        const QString found = byName.value(key);
        if (!found.isEmpty()) {
            t->filePath = found;
            ++fixed;
        } else {
            ++*stillMissing;
        }
    }
    return fixed;
}

bool AudioMainWindow::loadProject(const QString &path)
{
    if (!QFileInfo::exists(path)) {
        setStatus(tr("Không tìm thấy file: %1").arg(QDir::toNativeSeparators(path)), true);
        return false;
    }
    // ProjectIO::load chỉ thay dữ liệu khi file đọc được và đúng định dạng;
    // lỗi -> danh sách đang mở giữ nguyên.
    const QString err = ProjectIO::load(*m_state, path);
    if (!err.isEmpty()) {
        setStatus(err, true);
        return false;
    }
    const bool fromCache = isAutoSaveCachePath(path);
    m_projectPath = fromCache ? QString() : path;
    m_backedUpPath.clear();
    const QString cacheError = fromCache ? QString() : clearAutoSaveCache();
    if (!fromCache) {
        addRecent(path);
        rememberProjectDir(path);
    }
    markSaved();
    int stillMissing = 0;
    const int fixed = relinkMissingFiles(m_projectPath, &stillMissing);
    m_audioPage->reloadFromState();
    updateTitle(); // tìm lại được file -> dự án đã đổi, hiện dấu ● để nhắc lưu

    int tracks = 0;
    for (const Playlist &pl : m_state->playlists)
        tracks += pl.tracks.size();
    QString msg = tr("Đã mở: %1 (%2 danh sách, %3 bài)")
                      .arg(QFileInfo(path).fileName())
                      .arg(m_state->playlists.size())
                      .arg(tracks);
    if (fixed > 0)
        msg += QStringLiteral(" ") + tr("Đã tìm lại %n file nhạc bị dời chỗ.", nullptr, fixed);
    if (stillMissing > 0)
        msg += QStringLiteral(" ") + tr("Còn %n bài không tìm thấy file.", nullptr, stillMissing);
    if (!cacheError.isEmpty())
        msg = cacheError;
    setStatus(msg, stillMissing > 0 || !cacheError.isEmpty());
    return true;
}

void AudioMainWindow::openProjectFile(const QString &path)
{
    if (!isProjectFile(path)) {
        if (!m_locked)
            m_audioPage->addFiles({path}); // file nhạc mở bằng app -> thêm vào danh sách
        return;
    }
    m_skipRecovery = true;
    if (m_audioPage->isLive()
        && !confirmAction(tr("Mở dự án"),
                          tr("Đang phát nhạc. Mở dự án khác sẽ thay danh sách hiện tại. Tiếp tục?")))
        return;
    if (!maybeSave(tr("Mở dự án")))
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
    const QString start = m_projectPath.isEmpty()
                              ? QDir(defaultProjectDir()).filePath(tr("Danh sách nhạc") + QStringLiteral(".phatnhac"))
                              : m_projectPath;
    QString path = QFileDialog::getSaveFileName(this, tr("Lưu dự án"), start, projectFilter());
    if (path.isEmpty())
        return;
    if (!path.endsWith(".phatnhac", Qt::CaseInsensitive))
        path += ".phatnhac";
    doSave(path);
}

void AudioMainWindow::openProject()
{
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Mở dự án"), m_projectPath.isEmpty() ? defaultProjectDir() : m_projectPath,
        projectFilter() + QStringLiteral(";;") + tr("Tất cả (*.*)"));
    if (path.isEmpty())
        return;
    openProjectFile(path);
}

void AudioMainWindow::addRecent(const QString &path)
{
    if (path.isEmpty() || isAutoSaveCachePath(path) || isDiagnosticRun())
        return;
    QSettings st;
    QStringList list = st.value(QStringLiteral("project/recent")).toStringList();
    const QString abs = QFileInfo(path).absoluteFilePath();
    list.removeAll(abs);
    list.prepend(abs);
    while (list.size() > kMaxRecent)
        list.removeLast();
    st.setValue(QStringLiteral("project/recent"), list);
    rebuildRecentMenu();
}

void AudioMainWindow::rebuildRecentMenu()
{
    if (!m_recentMenu)
        return;
    m_recentMenu->clear();
    const QStringList list = QSettings().value(QStringLiteral("project/recent")).toStringList();
    int n = 0;
    for (const QString &p : list) {
        if (!QFileInfo::exists(p))
            continue;
        QAction *a = m_recentMenu->addAction(QStringLiteral("%1  %2").arg(++n).arg(QFileInfo(p).fileName()));
        a->setToolTip(QDir::toNativeSeparators(p));
        a->setStatusTip(QDir::toNativeSeparators(p));
        connect(a, &QAction::triggered, this, [this, p]() { openProjectFile(p); });
    }
    if (n == 0) {
        QAction *none = m_recentMenu->addAction(tr("(trống)"));
        none->setEnabled(false);
    } else {
        m_recentMenu->addSeparator();
        QAction *clear = m_recentMenu->addAction(tr("Xóa danh sách"));
        connect(clear, &QAction::triggered, this, [this]() {
            QSettings().remove(QStringLiteral("project/recent"));
            rebuildRecentMenu();
        });
    }
}

void AudioMainWindow::autoSaveProject()
{
    if (isDiagnosticRun())
        return;
    m_audioPage->saveAppSettings();
    if (!isDirty())
        return; // không đổi gì -> không ghi đĩa
    if (m_projectPath.isEmpty()) {
        // Chưa có file: giữ bản nháp trong thư mục dữ liệu app, lần mở sau hỏi khôi phục.
        if (!hasProjectContent(*m_state))
            return;
        const QString path = autoSaveCachePath();
        if (path.isEmpty() || !QDir().mkpath(QFileInfo(path).absolutePath())) {
            setStatus(tr("Tự động lưu thất bại: không có thư mục dữ liệu ứng dụng."), true);
            return;
        }
        const QString err = ProjectIO::save(*m_state, path);
        if (!err.isEmpty())
            setStatus(tr("Tự động lưu thất bại: %1").arg(err), true);
        else
            setStatus(tr("Đã tự lưu bản nháp (chưa có file dự án)."), false);
        return; // vẫn "chưa lưu" -> đóng app sẽ hỏi lưu thành file
    }
    // Đã có file: ghi thẳng vào file (an toàn: QSaveFile + bản .bak lần đầu).
    if (!QFileInfo(m_projectPath).absoluteDir().exists()) {
        setStatus(tr("Tự động lưu thất bại: thư mục của dự án không còn (ổ USB đã rút?). "
                     "Dùng Tệp > Lưu thành… để lưu chỗ khác."),
                  true);
        return;
    }
    if (doSave(m_projectPath))
        setStatus(tr("Đã tự động lưu: %1").arg(QFileInfo(m_projectPath).fileName()), false);
}

void AudioMainWindow::recoverAutoSave()
{
    if (m_skipRecovery) // app được mở bằng 1 file dự án -> không hỏi, giữ file đó
        return;
    const QString path = autoSaveCachePath();
    if (isDiagnosticRun() || path.isEmpty() || !QFile::exists(path))
        return;

    const QString savedAt = QFileInfo(path).lastModified().toString("dd/MM/yyyy HH:mm");
    QMessageBox box(QMessageBox::Question, tr("Khôi phục bản tự lưu"),
                    tr("Tìm thấy danh sách nhạc chưa lưu từ lần trước (lúc %1). Khôi phục không?")
                        .arg(savedAt),
                    QMessageBox::Yes | QMessageBox::No, this);
    box.setDefaultButton(QMessageBox::Yes);
    box.button(QMessageBox::Yes)->setText(tr("Khôi phục"));
    box.button(QMessageBox::No)->setText(tr("Bỏ qua"));
    const auto answer = QMessageBox::StandardButton(box.exec());
    if (m_skipRecovery) // trong lúc hộp hỏi đang mở, người dùng đã mở 1 file dự án
        return;
    if (answer != QMessageBox::Yes) {
        const QString cacheError = clearAutoSaveCache();
        setStatus(cacheError.isEmpty() ? tr("Đã bỏ qua bản tự lưu.") : cacheError, !cacheError.isEmpty());
        return;
    }
    const QString err = ProjectIO::load(*m_state, path);
    if (!err.isEmpty()) {
        setStatus(tr("Không khôi phục được bản tự lưu: %1").arg(err), true);
        return;
    }
    m_projectPath.clear();
    m_audioPage->reloadFromState();
    m_savedSig.clear(); // bản nháp chưa phải file -> coi là chưa lưu
    updateTitle();
    setStatus(tr("Đã khôi phục bản tự lưu lúc %1. Dùng Tệp > Lưu thành… để lưu thành file.").arg(savedAt));
}

// ------------------------------------------------------------------ events ---

bool AudioMainWindow::eventFilter(QObject *obj, QEvent *ev)
{
    if (ev->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(ev);
        // Có Ctrl -> để phím tắt menu (Ctrl+S/O/N) tự chạy.
        if (ke->modifiers() & Qt::ControlModifier)
            return QMainWindow::eventFilter(obj, ev);
        // Hộp thoại modal (sửa bài, hướng dẫn...) hoặc menu/danh sách xổ xuống
        // đang mở -> để chúng nhận phím.
        if (qApp->activeModalWidget() && qApp->activeModalWidget() != this)
            return QMainWindow::eventFilter(obj, ev);
        if (qApp->activePopupWidget())
            return QMainWindow::eventFilter(obj, ev);
        if (!isActiveWindow() || m_locked)
            return QMainWindow::eventFilter(obj, ev);
        QWidget *fw = qApp->focusWidget();
        auto *combo = qobject_cast<QComboBox *>(fw);
        const bool typing = fw
                            && (fw->inherits("QLineEdit") || fw->inherits("QTextEdit")
                                || fw->inherits("QPlainTextEdit") || fw->inherits("QAbstractSpinBox")
                                || (combo && combo->isEditable()));
        if (!typing && m_audioPage->handleKey(ke))
            return true;
    }
    return QMainWindow::eventFilter(obj, ev);
}

void AudioMainWindow::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls() && !m_locked)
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
    if (e->spontaneous() && m_audioPage->isLive()
        && !confirmAction(tr("Thoát"), tr("Đang phát nhạc. Thoát thật không?"))) {
        e->ignore();
        return;
    }
    if (!isDiagnosticRun()) {
        m_audioPage->saveAppSettings();
        if (e->spontaneous()) {
            if (!maybeSave(tr("Thoát"))) {
                e->ignore();
                return;
            }
            // Chọn "Không lưu" với danh sách chưa có file -> bỏ bản nháp.
            if (m_projectPath.isEmpty() && isDirty())
                clearAutoSaveCache();
        } else {
            autoSaveProject(); // đóng từ hệ thống (tắt máy, đăng xuất): tự lưu, không hỏi
        }
    }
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
    // Không chạy trong gói MSIX, hỏi Store lỗi (mất mạng...), hoặc đã mua:
    // không khoá, ẩn dải báo.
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
        // Hạn rất xa (> 1 năm) = Store không đặt hạn -> không ghi số ngày.
        if (expiresUnixMs > 0 && days <= 366)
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
    autoSaveProject(); // giữ danh sách trước khi khoá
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
