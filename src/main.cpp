// Hải Tú Event — bản viết lại C++/Qt
// Giai đoạn 2: cửa sổ điều khiển + cửa sổ trình chiếu trên màn hình phụ, đồng bộ
// lệnh phát bằng Qt signal/slot (cùng tiến trình).

#include "audio_selftest.h"
#ifdef HTE_AUDIO_ONLY
#include "app_language.h"
#include "audio_main_window.h"
#else
#include "control_window.h"
#endif
#include "platform.h"
#include "theme.h"

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileOpenEvent>
#include <QSettings>
#include <QStandardPaths>
#include <QTextStream>
#include <QTimer>

static void logLine(const QString &s)
{
    // KHÔNG dùng applicationDirPath() — khi cài vào Program Files, user không
    // phải admin không có quyền ghi vào đó -> QFile::open() luôn fail ÂM THẦM,
    // log không bao giờ được tạo. Dùng thư mục dữ liệu ứng dụng (AppData) —
    // luôn ghi được cho user hiện tại, kể cả bản cài per-machine.
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
#ifdef HTE_STORE_EDITION
    QFile f(dir + "/debug.log");
#else
    QFile f(dir + "/haitu-debug.log");
#endif
    if (f.open(QIODevice::Append | QIODevice::Text)) {
        QTextStream(&f) << QDateTime::currentDateTime().toString("hh:mm:ss.zzz")
                        << "  " << s << '\n';
    }
}

// Bản chỉ âm thanh (-DHTE_AUDIO_ONLY=ON) dùng cửa sổ AudioMainWindow; bản đầy đủ
// dùng ControlWindow. Cả 2 đều có openProjectFile().
#ifdef HTE_AUDIO_ONLY
using MainWindowT = AudioMainWindow;
#ifndef HTE_APP_ORG_NAME
#define HTE_APP_ORG_NAME "Hai Tu Event"
#endif
#ifndef HTE_APP_SETTINGS_NAME
#define HTE_APP_SETTINGS_NAME "HTE ProPlayer Audio"
#endif
#else
using MainWindowT = ControlWindow;
#endif

// macOS gửi file được bấm đúp trong Finder qua QFileOpenEvent (không qua argv).
class FileOpenCatcher : public QObject
{
public:
    explicit FileOpenCatcher(MainWindowT *w) : QObject(w), m_w(w) {}

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() == QEvent::FileOpen) {
            const QString p = static_cast<QFileOpenEvent *>(e)->file();
            if (!p.isEmpty()) {
                MainWindowT *w = m_w;
                QTimer::singleShot(0, w, [w, p]() { w->openProjectFile(p); });
            }
            return true;
        }
        return QObject::eventFilter(o, e);
    }

private:
    MainWindowT *m_w;
};

#ifdef HTE_AUDIO_ONLY
// ---------------------------------------------------------------------------
// Bản chỉ âm thanh: không có QWebEngine/YouTube, không màn chiếu. Kiểm tra cập
// nhật theo kênh riêng "hte-audio" (tắt khi chạy từ gói Store). Tên app/thư mục cài đặt
// RIÊNG ("HTE ProPlayer Audio") để chạy song song với bản đầy đủ mà không đè
// cài đặt / bản tự lưu của nhau.
int main(int argc, char *argv[])
{
    QCoreApplication::setApplicationName(QStringLiteral(HTE_APP_SETTINGS_NAME));
    QCoreApplication::setOrganizationName(QStringLiteral(HTE_APP_ORG_NAME));
    {
        const int pct = QSettings().value(QStringLiteral("ui/scalePercent"), 100).toInt();
        if (pct >= 50 && pct <= 200 && pct != 100 && qEnvironmentVariableIsEmpty("QT_SCALE_FACTOR"))
            qputenv("QT_SCALE_FACTOR", QByteArray::number(pct / 100.0, 'f', 2));
    }

    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral(HTE_APP_SETTINGS_NAME));
    QApplication::setOrganizationName(QStringLiteral(HTE_APP_ORG_NAME));

    // Tự kiểm tra phần phát tiếng (không mở cửa sổ): --selftest-audio <file-báo-cáo>
    {
        const QStringList a = QApplication::arguments();
        const int i = a.indexOf(QStringLiteral("--selftest-audio"));
        if (i >= 0)
            return runAudioSelfTest(i + 1 < a.size() ? a.at(i + 1)
                                                     : QDir::tempPath() + QStringLiteral("/hte_selftest_audio.txt"));
    }

    platform::disableAppNap();
    theme::loadFonts();
    // Ngôn ngữ giao diện (Tệp > Ngôn ngữ, mặc định theo Windows/macOS) + phông
    // dự phòng cho chữ Thái / Trung / Nhật / Hàn — trước khi dựng style sheet.
    {
        const QString lang = applang::current();
        applang::install(app, lang);
        theme::setExtraUiFonts(applang::fallbackFonts(lang));
    }
    app.setStyleSheet(theme::styleSheet());

    const QStringList args = QApplication::arguments();
    logLine(QString("--- start (audio), args=%1 ---").arg(args.size()));

    AudioMainWindow window;
    window.show();
    app.installEventFilter(new FileOpenCatcher(&window));

    // Tham số: file nhạc / file dự án (.phatnhac) để mở sẵn; --audioplay phát bài đầu.
    QStringList files;
    QString openProjPath;
    bool audioPlay = false;
    for (int i = 1; i < args.size(); ++i) {
        const QString a = args.at(i);
        if (a == QLatin1String("--audioplay"))
            audioPlay = true;
        else if (a.endsWith(".phatnhac", Qt::CaseInsensitive) || a.endsWith(".json", Qt::CaseInsensitive))
            openProjPath = a;
        else if (QFileInfo::exists(a))
            files << a;
    }
    if (!openProjPath.isEmpty() || !files.isEmpty() || audioPlay) {
        QMetaObject::invokeMethod(
            &window,
            [&window, openProjPath, files, audioPlay]() {
                if (!openProjPath.isEmpty())
                    window.openProjectFile(openProjPath);
                if (!files.isEmpty())
                    window.addFiles(files);
                if (audioPlay)
                    QTimer::singleShot(400, &window, [&window]() { window.testPlayFirst(); });
            },
            Qt::QueuedConnection);
    }
    return app.exec();
}

#else
int main(int argc, char *argv[])
{
    // Cần cho QWebEngine (hướng YouTube).
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    // Tương đương app.commandLine.appendSwitch('autoplay-policy',...) của bản
    // Electron: cho phép webview YouTube tự phát có tiếng khi vào bài mới mà
    // không cần người dùng bấm trực tiếp vào webview (lệnh play gửi gián tiếp từ
    // cửa sổ điều khiển). Thiếu cờ này -> player.playVideo() trong onReady bị
    // Chromium chặn -> khung đen -> watchdog hiểu nhầm là bị chặn nhúng.
    qputenv("QTWEBENGINE_CHROMIUM_FLAGS", "--autoplay-policy=no-user-gesture-required");

    // Cỡ giao diện (Tệp > Cỡ giao diện): nhân THÊM lên mức Scale của Windows/macOS.
    // Laptop 1366x768 hay để Windows 125% -> chữ/nút to, chiếm chỗ; chọn 80% thì
    // gần bằng 100% thật. Phải đặt TRƯỚC khi tạo QApplication.
    QCoreApplication::setApplicationName("Hải Tú Event");
    QCoreApplication::setOrganizationName("Hai Tu Event");
    {
        const int pct = QSettings().value(QStringLiteral("ui/scalePercent"), 100).toInt();
        if (pct >= 50 && pct <= 200 && pct != 100 && qEnvironmentVariableIsEmpty("QT_SCALE_FACTOR"))
            qputenv("QT_SCALE_FACTOR", QByteArray::number(pct / 100.0, 'f', 2));
    }

    QApplication app(argc, argv);
    QApplication::setApplicationName("Hải Tú Event");
    QApplication::setOrganizationName("Hai Tu Event");

    // Tự kiểm tra phần phát tiếng (không mở cửa sổ): --selftest-audio <file-báo-cáo>
    {
        const QStringList a = QApplication::arguments();
        const int i = a.indexOf(QStringLiteral("--selftest-audio"));
        if (i >= 0)
            return runAudioSelfTest(i + 1 < a.size() ? a.at(i + 1)
                                                     : QDir::tempPath() + QStringLiteral("/hte_selftest_audio.txt"));
    }

    platform::disableAppNap();

    // Giao diện: font nhúng (OFL) + stylesheet sinh từ token — nguồn style DUY
    // NHẤT là theme.h/.cpp (style.qss chỉ tham chiếu "@token").
    theme::loadFonts();
    app.setStyleSheet(theme::styleSheet());

    const QStringList args = QApplication::arguments();
    logLine(QString("--- start, args=%1 ---").arg(args.size()));

    ControlWindow window;
    window.show();
    app.installEventFilter(new FileOpenCatcher(&window));

    // Tham số test: các file media để thêm sẵn; --go tự bấm GO;
    // --screen N tự mở màn chiếu trên màn hình chỉ số N rồi GO.
    QStringList files;
    bool autoGo = false;
    bool audioMode = false;
    bool audioPlay = false;
    bool audioSyncTest = false;
    bool audioFadeTest = false;
    bool ytDiag = false;
    bool bkDiag = false;
    bool hotkeyTest = false;
    bool monitorTest = false;
    bool cueDlgTest = false;
    bool goSpamTest = false;
    bool videoEndTest = false;
    bool audioVideoIsoTest = false;
    bool imageStaticTest = false;
    bool previewFloatTest = false;
    bool ytOutBlackDiag = false;
    bool ytBlackoutMinTest = false;
    bool webviewHotkeyTest = false;
    bool ytGrabMonitorPoc = false;
    bool cueMenuRaceTest = false;
    bool dblClickStutterTest = false;
    bool captureDupNameTest = false;
    bool liveMonitorTest = false;
    bool ytSeekGuardTest = false;
    bool ytBlankFsRetryTest = false;
    bool ytEndedSyncTest = false;
    bool closeOutputYtTest = false;
    bool closeOutputYtNoStopTest = false;
    bool cueLoopScenarioTest = false;
    bool cueNextScenarioTest = false;
    bool controlWindowCloseTest = false;
    bool ytShutdownAudioTest = false;
    bool widescreenFitTest = false;
    bool ytLoopRepeatTest = false;
    bool ytLoopRealCyclesTest = false;
    bool ytVolTest = false;
    bool ytExclTest = false;
    bool muteTest = false;
    bool audioDevTest = false;
    int demoScreen = -1;
    QString saveProjPath, openProjPath, ytArg;
    for (int i = 1; i < args.size(); ++i) {
        const QString a = args.at(i);
        if (a == "--go")
            autoGo = true;
        else if (a == "--testmute")
            muteTest = true;
        else if (a == "--testaudiodev")
            audioDevTest = true;
        else if (a == "--audio")
            audioMode = true;
        else if (a == "--audioplay")
            audioMode = audioPlay = true;
        else if (a == "--testaudiosync")
            audioMode = audioSyncTest = true;
        else if (a == "--testfade")
            audioMode = audioFadeTest = true;
        else if (a == "--ytdiag")
            ytDiag = true;
        else if (a == "--bkdiag")
            bkDiag = true;
        else if (a == "--testhotkey")
            hotkeyTest = true;
        else if (a == "--testmonitor")
            monitorTest = true;
        else if (a == "--testcuedlg")
            cueDlgTest = true;
        else if (a == "--testgospam")
            goSpamTest = true;
        else if (a == "--testvideoend")
            videoEndTest = true;
        else if (a == "--testaudiovideo")
            audioVideoIsoTest = true;
        else if (a == "--testimagestatic")
            imageStaticTest = true;
        else if (a == "--testpreviewfloat")
            previewFloatTest = true;
        else if (a == "--ytoutblackdiag")
            ytOutBlackDiag = true;
        else if (a == "--ytblackoutmintest")
            ytBlackoutMinTest = true;
        else if (a == "--testwebviewhotkey")
            webviewHotkeyTest = true;
        else if (a == "--ytgrabmonitorpoc")
            ytGrabMonitorPoc = true;
        else if (a == "--testcuemenurace")
            cueMenuRaceTest = true;
        else if (a == "--testdblclickstutter")
            dblClickStutterTest = true;
        else if (a == "--testcapturedupname")
            captureDupNameTest = true;
        else if (a == "--testlivemonitor")
            liveMonitorTest = true;
        else if (a == "--testytseekguard")
            ytSeekGuardTest = true;
        else if (a == "--testytblankfsretry")
            ytBlankFsRetryTest = true;
        else if (a == "--testytendedsync")
            ytEndedSyncTest = true;
        else if (a == "--testcloseoutputyt")
            closeOutputYtTest = true;
        else if (a == "--testcloseoutputytnostop")
            closeOutputYtNoStopTest = true;
        else if (a == "--testcueloopscenario")
            cueLoopScenarioTest = true;
        else if (a == "--testcuenextscenario")
            cueNextScenarioTest = true;
        else if (a == "--testcontrolwindowclose")
            controlWindowCloseTest = true;
        else if (a == "--testytshutdownaudio")
            ytShutdownAudioTest = true;
        else if (a == "--testwidescreenfit")
            widescreenFitTest = true;
        else if (a == "--testytlooprepeat")
            ytLoopRepeatTest = true;
        else if (a == "--testytloopreal")
            ytLoopRealCyclesTest = true;
        else if (a == "--ytvoltest")
            ytVolTest = true;
        else if (a == "--ytexcl")
            ytExclTest = true;
        else if (a == "--screen" && i + 1 < args.size())
            demoScreen = args.at(++i).toInt();
        else if (a == "--saveproj" && i + 1 < args.size())
            saveProjPath = args.at(++i);
        else if (a == "--openproj" && i + 1 < args.size())
            openProjPath = args.at(++i);
        else if (a == "--yt" && i + 1 < args.size())
            ytArg = args.at(++i);
        else if (a.endsWith(".phatnhac", Qt::CaseInsensitive)
                 || a.endsWith(".json", Qt::CaseInsensitive))
            openProjPath = a; // mở thẳng khi bấm đúp file dự án
        else if (QFileInfo::exists(a))
            files << a;
    }
    if (!ytArg.isEmpty()) {
        QMetaObject::invokeMethod(
            &window, [&window, ytArg]() { window.showYoutube(ytArg); }, Qt::QueuedConnection);
        return app.exec();
    }
    if (!openProjPath.isEmpty()) {
        QMetaObject::invokeMethod(
            &window, [&window, openProjPath]() { window.testOpenProject(openProjPath); },
            Qt::QueuedConnection);
        return app.exec();
    }
    if (audioMode) {
        logLine("audio page + " + files.join(" | "));
        QMetaObject::invokeMethod(
            &window, [&window, files, audioPlay]() {
                window.showAudioPage(files);
                if (audioPlay)
                    QTimer::singleShot(400, &window, [&window]() { window.testAudioPlayFirst(); });
            },
            Qt::QueuedConnection);
    } else if (!files.isEmpty()) {
        logLine("auto-add: " + files.join(" | "));
        QMetaObject::invokeMethod(
            &window, [&window, files]() { window.showVideoPage(); window.addFiles(files); },
            Qt::QueuedConnection);
    }
    if (audioSyncTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runAudioSyncTest(); }, Qt::QueuedConnection);
    if (audioFadeTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runAudioFadeTest(); }, Qt::QueuedConnection);
    if (ytDiag)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runYtEndDiag(); }, Qt::QueuedConnection);
    if (bkDiag)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runBlackoutDiag(); }, Qt::QueuedConnection);
    if (hotkeyTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.testBeginAssign(); }, Qt::QueuedConnection);
    if (monitorTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runMonitorTest(); }, Qt::QueuedConnection);
    if (cueDlgTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.testOpenCueDialog(); }, Qt::QueuedConnection);
    if (goSpamTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runGoSpamTest(); }, Qt::QueuedConnection);
    if (videoEndTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runVideoEndTest(); }, Qt::QueuedConnection);
    if (audioVideoIsoTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runAudioVideoIsolationTest(); }, Qt::QueuedConnection);
    if (imageStaticTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runImageStaticTest(); }, Qt::QueuedConnection);
    if (previewFloatTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runPreviewFloatTest(); }, Qt::QueuedConnection);
    if (ytOutBlackDiag)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runYtOutputBlackDiag(); }, Qt::QueuedConnection);
    if (ytBlackoutMinTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runYtBlackoutAndMinimizeTest(); }, Qt::QueuedConnection);
    if (webviewHotkeyTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runWebviewHotkeyTest(); }, Qt::QueuedConnection);
    if (ytGrabMonitorPoc)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runYtGrabMonitorPoc(); }, Qt::QueuedConnection);
    if (cueMenuRaceTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runCueMenuRaceTest(); }, Qt::QueuedConnection);
    if (dblClickStutterTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runDblClickStutterTest(); }, Qt::QueuedConnection);
    if (captureDupNameTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runCaptureDupNameTest(); }, Qt::QueuedConnection);
    if (liveMonitorTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runLiveMonitorTest(); }, Qt::QueuedConnection);
    if (ytSeekGuardTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runYtSeekGuardTest(); }, Qt::QueuedConnection);
    if (ytBlankFsRetryTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runYtBlankFsRetryTest(); }, Qt::QueuedConnection);
    if (ytEndedSyncTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runYtEndedSyncTest(); }, Qt::QueuedConnection);
    if (closeOutputYtTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runCloseOutputYtTest(); }, Qt::QueuedConnection);
    if (closeOutputYtNoStopTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runCloseOutputYtNoStopTest(); }, Qt::QueuedConnection);
    if (cueLoopScenarioTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runCueLoopScenarioTest(); }, Qt::QueuedConnection);
    if (cueNextScenarioTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runCueNextScenarioTest(); }, Qt::QueuedConnection);
    if (controlWindowCloseTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runControlWindowCloseTest(); }, Qt::QueuedConnection);
    if (ytShutdownAudioTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runYtShutdownAudioTest(); }, Qt::QueuedConnection);
    if (widescreenFitTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runWidescreenFitTest(); }, Qt::QueuedConnection);
    if (ytLoopRepeatTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runYtLoopRepeatTest(); }, Qt::QueuedConnection);
    if (ytLoopRealCyclesTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runYtLoopRealCyclesTest(); }, Qt::QueuedConnection);
    if (ytVolTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runYtVolTest(); }, Qt::QueuedConnection);
    if (ytExclTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runYtExclTest(); }, Qt::QueuedConnection);
    if (muteTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runMuteSelfTest(); }, Qt::QueuedConnection);
    if (audioDevTest)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.runAudioDevSelfTest(); }, Qt::QueuedConnection);
    if (!saveProjPath.isEmpty())
        QMetaObject::invokeMethod(
            &window, [&window, saveProjPath]() { window.testSaveProject(saveProjPath); },
            Qt::QueuedConnection);

    if (demoScreen >= 0)
        QMetaObject::invokeMethod(
            &window, [&window, demoScreen]() { window.demoOutput(demoScreen); }, Qt::QueuedConnection);
    else if (autoGo)
        QMetaObject::invokeMethod(
            &window, [&window]() { window.demoOutput(-1); }, Qt::QueuedConnection);

    return app.exec();
}
#endif // HTE_AUDIO_ONLY
