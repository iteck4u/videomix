#include "youtube_panel.h"

#include "yt_server.h"

#include <QDesktopServices>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWebChannel>
#include <QWebEnginePage>
#include <QWebEnginePermission>
#include <QWebEngineProfile>
#include <QWebEngineView>

namespace {
// Trang YouTube chỉ được đi tới YouTube/Google (đăng nhập, đồng ý cookie) và trang bọc nội bộ.
// Link ra ngoài -> mở bằng trình duyệt hệ thống, KHÔNG mở trong app (cầu nối C++ có trên mọi trang).
class YtPage : public QWebEnginePage
{
public:
    using QWebEnginePage::QWebEnginePage;

protected:
    bool acceptNavigationRequest(const QUrl &url, NavigationType type, bool isMainFrame) override
    {
        if (!isMainFrame)
            return true;
        const QString scheme = url.scheme();
        if (scheme == QLatin1String("about") || scheme == QLatin1String("data")
            || scheme == QLatin1String("blob") || scheme == QLatin1String("qrc"))
            return true;
        const QString host = url.host().toLower();
        if (host == QLatin1String("127.0.0.1") || host == QLatin1String("localhost"))
            return true;
        static const char *const allowed[] = {"youtube.com", "youtu.be", "youtube-nocookie.com",
                                              "google.com", "google.com.vn", "googleusercontent.com",
                                              "gstatic.com", "ytimg.com"};
        for (const char *d : allowed) {
            const QString dom = QString::fromLatin1(d);
            if (host == dom || host.endsWith(QLatin1Char('.') + dom))
                return true;
        }
        if (type == NavigationTypeLinkClicked
            && (scheme == QLatin1String("http") || scheme == QLatin1String("https")))
            QDesktopServices::openUrl(url);
        return false;
    }
};
} // namespace

YoutubePanel::YoutubePanel(YtServer *server, QWebEngineProfile *profile, QWidget *parent)
    : QWidget(parent), m_server(server), m_profile(profile)
{
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    m_view = new QWebEngineView(this);

    // Trang chạy trên PROFILE RIÊNG của YouTube (persist:hte-youtube tương đương).
    // new QWebEngineView() mặc định tạo page trên defaultProfile -> phải tự tạo
    // page trên m_profile.
    auto *page = new YtPage(m_profile, m_view);
    page->setBackgroundColor(Qt::black); // mặc định trắng -> chớp trắng trên LED lúc nạp trang
    m_view->setPage(page);
    lay->addWidget(m_view);

    // Cấp quyền media/notifications CHỈ cho page này (page nằm trên m_profile).
    // KHÔNG đụng tới QWebEngineProfile::defaultProfile() hay bất kỳ page nào khác
    // của app — đúng như bản Electron chỉ gắn handler cho ytSession.
    connect(page, &QWebEnginePage::permissionRequested, page,
            [](QWebEnginePermission perm) {
                // Phát YouTube không cần mic/camera/thông báo -> từ chối hết.
                perm.deny();
            });

    m_bridge = new YtBridge(this);
    m_channel = new QWebChannel(this);
    m_channel->registerObject(QStringLiteral("bridge"), m_bridge);
    page->setWebChannel(m_channel); // MainWorld -> qt.webChannelTransport dùng được cả trên youtube.com

    connect(m_bridge, &YtBridge::state_, this, [this](int s) {
        m_gotBridgeSignal = true;
        m_lastState = s;
        emit stateChanged(s);
        if (s == 1)
            emit playingChanged(true);
        else if (s == 2)
            emit playingChanged(false);
        if (s == 0)
            emit ended();
    });
    connect(m_bridge, &YtBridge::time_, this, [this](double c, double d) {
        m_gotBridgeSignal = true;
        m_cur = c;
        // Player vừa sẵn sàng sau khi nạp video mới -> đẩy âm lượng đã chọn 1 lần
        // (trang/player mới luôn reset về mặc định).
        if (m_volPending) {
            m_volPending = false;
            setVolume(m_volume);
            m_volBurstLeft = 5; // đẩy lại ~3s để thắng cú khôi phục volume từ cookie của YouTube
            m_volBurst->start();
            applyBlackoutJs(); // trang đã sống -> tiêm lại lớp che đen theo trạng thái
        }
        emit positionChanged(c, d);
    });
    connect(m_bridge, &YtBridge::ended_, this, &YoutubePanel::ended);
    connect(m_bridge, &YtBridge::play_, this, [this]() { emit playingChanged(true); });
    connect(m_bridge, &YtBridge::pause_, this, [this]() { emit playingChanged(false); });
    connect(m_bridge, &YtBridge::seeked_, this, [this](double c) {
        m_cur = c;
        emit positionChanged(c, 0);
        emit seekedByUser(c);
    });
    connect(m_bridge, &YtBridge::addFromPage_, this, &YoutubePanel::addFromPageRequested);
    connect(m_bridge, &YtBridge::pickFromPage_, this, &YoutubePanel::pickFromPageRequested);
    // Chỉ 101/150 = "chủ kênh KHÔNG cho phát ở trình nhúng" -> chuyển sang trang
    // xem thật NGAY, khỏi chờ watchdog 7s. Các mã lỗi khác (2, 5, 100…) là lỗi
    // tạm/thật sự hỏng, trang xem thật cũng không cứu được -> để watchdog quyết.
    connect(m_bridge, &YtBridge::error_, this, [this](int code) {
        if (!m_fallbackDone && (code == 101 || code == 150))
            fallbackToWatch();
    });

    m_watchdog = new QTimer(this);
    m_watchdog->setSingleShot(true);
    connect(m_watchdog, &QTimer::timeout, this, [this]() {
        if (m_fallbackDone)
            return;
        // Hỏi THẲNG trạng thái player (như bản Electron dùng executeJavaScript
        // trong setTimeout), không dựa vào m_lastState có thể còn cũ.
        m_view->page()->runJavaScript(
            QStringLiteral("(function(){return window.__ytPlayer?window.__ytPlayer.getPlayerState():null;})()"),
            [this](const QVariant &v) {
                if (m_fallbackDone)
                    return;
                const bool stuck = v.isNull() || v.toInt() == -1;
                // Hoặc: 7s mà chưa hề nhận tín hiệu nào từ trang bọc -> coi như hỏng.
                if (stuck || !m_gotBridgeSignal)
                    fallbackToWatch();
            });
    });

    m_fsRetry = new QTimer(this);
    m_fsRetry->setInterval(600);

    // Trang mới tải xong (bọc HOẶC youtube.com thật) -> tiêm lại lớp che đen theo
    // trạng thái hiện tại. Delay nhẹ vì SPA youtube.com dựng body sau loadFinished.
    connect(m_view, &QWebEngineView::loadFinished, this, [this](bool ok) {
        if (!ok)
            return;
        applyBlackoutJs();
        QTimer::singleShot(800, this, [this]() { applyBlackoutJs(); });
    });

    // YouTube (trang xem thật) hay tự khôi phục âm lượng từ cookie sau khi player
    // khởi tạo -> đè lên giá trị ta vừa set. Đẩy lại vài lần sau mỗi lần nạp.
    m_volBurst = new QTimer(this);
    m_volBurst->setInterval(600);
    connect(m_volBurst, &QTimer::timeout, this, [this]() {
        setVolume(m_volume);
        if (--m_volBurstLeft <= 0)
            m_volBurst->stop();
    });
}

void YoutubePanel::armWatchdog()
{
    m_watchdog->start(7000);
}

void YoutubePanel::loadVideo(const QString &videoId, int startSeconds)
{
    m_videoId = videoId;
    m_startSeconds = startSeconds;
    m_lastState = -99;
    m_cur = 0.0;
    m_gotBridgeSignal = false;
    m_fallbackDone = false;
    m_volPending = true;

    // Hủy fallback đang chờ của lần trước (mirror clearEmbedWatchdog): nếu người
    // dùng đổi bài NGAY lúc watchdog vừa kích hoạt, không để listener cũ chạy
    // nhầm vào lần nạp mới.
    m_watchdog->stop();
    m_fsRetry->stop();
    if (m_fallbackConn)
        disconnect(m_fallbackConn);

    m_view->load(QUrl(m_server->embedUrl(videoId, startSeconds)));
    armWatchdog();
}

void YoutubePanel::loadDirect(const QString &videoId)
{
    // XEM TRƯỚC: nạp thẳng trang xem thật của youtube.com (như bản Electron) —
    // youtube_hook.js (tiêm theo profile, chỉ chạy trên youtube.com) sẽ hook thẻ
    // <video> thật và forward sự kiện. Không cần watchdog/wrapper ở đây.
    m_videoId = videoId;
    m_startSeconds = 0;
    m_cur = 0.0;
    m_fallbackDone = true; // không dùng cơ chế fallback ở chế độ này
    m_volPending = true;
    m_watchdog->stop();
    m_fsRetry->stop();
    if (m_fallbackConn)
        disconnect(m_fallbackConn);
    m_view->load(QUrl(QStringLiteral("https://www.youtube.com/watch?v=%1").arg(videoId)));
}

void YoutubePanel::loadDirectFullscreen(const QString &videoId, int startSeconds)
{
    // Đường nạp CHÍNH của "1 master player thật ở màn chiếu": loadDirect() rồi
    // tự ép fullscreen bằng ĐÚNG đoạn JS đã có/đã sửa cho fallbackToWatch().
    ++m_dbgLoadDirectCount; // TẠM: soi test loop có bị chặn nhầm không
    m_videoId = videoId;
    m_startSeconds = startSeconds;
    m_cur = 0.0;
    m_fallbackDone = true;
    m_volPending = true;
    m_watchdog->stop();
    m_fsRetry->stop();
    if (m_fallbackConn)
        disconnect(m_fallbackConn);
    const QUrl url(startSeconds > 0
                       ? QStringLiteral("https://www.youtube.com/watch?v=%1&autoplay=1&t=%2s")
                             .arg(videoId).arg(startSeconds)
                       : QStringLiteral("https://www.youtube.com/watch?v=%1&autoplay=1").arg(videoId));
    m_fallbackConn = connect(m_view, &QWebEngineView::loadFinished, this, [this](bool ok) {
        if (ok)
            armFullscreenFitRetry();
    });
    m_view->load(url);
}

void YoutubePanel::browse()
{
    m_watchdog->stop();
    m_fsRetry->stop();
    m_fallbackDone = true;
    m_view->load(QUrl(QStringLiteral("https://www.youtube.com")));
}

void YoutubePanel::blank()
{
    // B3: gỡ listener loadFinished của lần phát TRƯỚC ngay ở đây — nếu không,
    // nó vẫn sống lúc điều hướng sang about:blank, bắn nhầm armFullscreenFitRetry()
    // (15 lần retry x 300ms tìm #movie_player) vô ích ~4.5s trên trang trống.
    if (m_fallbackConn)
        disconnect(m_fallbackConn);
    m_watchdog->stop();
    m_fsRetry->stop();
    m_volBurst->stop();
    m_volPending = false;
    m_videoId.clear();
    m_cur = 0.0;
    m_view->setUrl(QUrl(QStringLiteral("about:blank")));
}

void YoutubePanel::setMuted(bool muted)
{
    m_view->page()->setAudioMuted(muted);
}

void YoutubePanel::setBlackout(bool on)
{
    m_blackout = on;
    applyBlackoutJs();
}

void YoutubePanel::applyBlackoutJs()
{
    // <div> đen NẰM TRONG DOM trang -> chắc chắn trên cùng bề mặt composite của
    // WebEngine (không phụ thuộc z-order widget Qt). Dùng cho CẢ trang bọc
    // 127.0.0.1 LẪN trang xem thật youtube.com. window.__hteBlackout để hook
    // (youtube_hook.js) tự dựng lại sau khi SPA của YouTube render lại.
    runJs(QStringLiteral(
              "(function(){window.__hteBlackout=%1;var want=window.__hteBlackout;"
              "var r=document.body||document.documentElement;if(!r)return;"
              "var ov=document.getElementById('__hte_blackout_overlay');"
              "if(!ov){ov=document.createElement('div');ov.id='__hte_blackout_overlay';"
              "ov.style.cssText='position:fixed;inset:0;top:0;left:0;width:100vw;height:100vh;"
              "background:#000;pointer-events:none;';}"
              // z-index max + LUÔN là con cuối của <body> để nằm trên #movie_player
              // (trang fallback đặt player z-index cũng = max). display dùng !important
              // để thắng đoạn fullscreenify hay ẩn hết con của <body>.
              "if(want){r.appendChild(ov);ov.style.setProperty('z-index','2147483647','important');"
              "ov.style.setProperty('display','block','important');}"
              "else{ov.style.setProperty('display','none','important');}})()")
              .arg(m_blackout ? QStringLiteral("true") : QStringLiteral("false")));
}

void YoutubePanel::setVolume(int percent)
{
    m_volume = qBound(0, percent, 100);
    m_volPending = false;
    // 2 chế độ, 2 thang giá trị:
    //  - trang bọc (IFrame Player API): __ytPlayer.setVolume(0..100)
    //  - trang xem thật / fallback:     <video>.volume = 0.0..1.0
    runJs(QStringLiteral(
              "(function(){var vv=%1;window.__hteVol=vv;" // hook re-áp cho <video> mới
              "var p=window.__ytPlayer;"
              "if(p&&p.setVolume){p.setVolume(vv);try{vv>0?p.unMute():p.mute();}catch(e){}}"
              "else{var v=document.querySelector('video');"
              "if(v){v.volume=Math.max(0,Math.min(1,vv/100));v.muted=(vv<=0);}}"
              "})()")
              .arg(m_volume));
}

void YoutubePanel::runJs(const QString &js)
{
    m_view->page()->runJavaScript(js);
}

void YoutubePanel::dbgReadVolume(std::function<void(double)> cb)
{
    m_view->page()->runJavaScript(
        QStringLiteral(
            "(function(){var p=window.__ytPlayer;"
            "if(p&&p.getVolume)return (p.isMuted&&p.isMuted())?0:p.getVolume()/100;"
            // đọc thẻ <video> đang PHÁT (không phải thumbnail cạnh bên đang dừng)
            "var vs=document.querySelectorAll('video');"
            "for(var i=0;i<vs.length;i++){var v=vs[i];if(!v.paused&&!v.ended)return v.muted?0:v.volume;}"
            "return vs.length?(vs[0].muted?0:vs[0].volume):-1;})()"),
        [cb](const QVariant &r) { cb(r.toDouble()); });
}

void YoutubePanel::play()
{
    runJs(QStringLiteral("(function(){var p=window.__ytPlayer;if(p&&p.playVideo)p.playVideo();"
                         "else{var v=document.querySelector('video');if(v)v.play();}})()"));
}

void YoutubePanel::pause()
{
    runJs(QStringLiteral("(function(){var p=window.__ytPlayer;if(p&&p.pauseVideo)p.pauseVideo();"
                         "else{var v=document.querySelector('video');if(v)v.pause();}})()"));
}

void YoutubePanel::stopVideo()
{
    // Trang bọc: dùng API player thật (__ytPlayer.stopVideo) — querySelector('video')
    // ở trang bọc luôn null vì video thật nằm trong <iframe> khác gốc, trước đây
    // khiến "dừng" chỉ ẩn hình mà tiếng vẫn phát ngầm. Ở chế độ dự phòng (trang
    // xem thật) thì <video> nằm ngay trong trang -> pause() được.
    runJs(QStringLiteral("(function(){var p=window.__ytPlayer;if(p&&p.stopVideo)p.stopVideo();"
                         "else{var v=document.querySelector('video');if(v)v.pause();}})()"));
}

void YoutubePanel::seek(double seconds)
{
    runJs(QStringLiteral("(function(){var p=window.__ytPlayer;if(p&&p.seekTo)p.seekTo(%1,true);"
                         "else{var v=document.querySelector('video');if(v)v.currentTime=%1;}})()")
              .arg(seconds));
}

void YoutubePanel::dbgBlackout(std::function<void(QString)> cb)
{
    m_view->page()->runJavaScript(
        QStringLiteral("(function(){var o=document.getElementById('__hte_blackout_overlay');"
                       "return (o?('div:'+o.style.display):'NO-DIV')+' flag='+window.__hteBlackout;})()"),
        [cb](const QVariant &r) { cb(r.toString()); });
}

QString YoutubePanel::dbgCurrentUrl() const
{
    return m_view->url().toString();
}

bool YoutubePanel::dbgIsAudible() const
{
    return m_view->page()->recentlyAudible();
}

void YoutubePanel::dbgConnectAudibleChanged(std::function<void(bool)> cb)
{
    connect(m_view->page(), &QWebEnginePage::recentlyAudibleChanged, this, std::move(cb));
}

bool YoutubePanel::dbgFsRetryActive() const
{
    return m_fsRetry->isActive();
}

void YoutubePanel::dbgVideoRect(std::function<void(QString)> cb)
{
    // TẠM: soi kích thước thật của <video> + #movie_player trên màn hình — dùng
    // để chẩn đoán "state báo playing nhưng render 0x0/đen" (xem youtube_panel.cpp
    // fallbackToWatch(): reparent phá lifecycle Polymer -> đổi hướng KHÔNG di
    // chuyển node trong DOM nữa, chỉ gỡ containing-block sai trên tổ tiên).
    m_view->page()->runJavaScript(
        QStringLiteral(
            "(function(){var v=document.querySelector('video');if(!v)return 'NO-VIDEO';"
            "var r=v.getBoundingClientRect();"
            "var p=document.getElementById('movie_player');var pr=p?p.getBoundingClientRect():null;"
            "return 'video rect='+JSON.stringify(r)+' videoWH='+v.videoWidth+'x'+v.videoHeight+"
            "' readyState='+v.readyState+' paused='+v.paused+"
            "' player rect='+(pr?JSON.stringify(pr):'null');})()"),
        [cb](const QVariant &r) { cb(r.toString()); });
}

void YoutubePanel::dbgProbe(std::function<void(QString)> cb)
{
    m_view->page()->runJavaScript(
        QStringLiteral("(function(){var vs=document.querySelectorAll('video');"
                       "for(var i=0;i<vs.length;i++){if(!vs[i].paused&&!vs[i].ended)return 'playing';}"
                       "return vs.length?'paused':'none';})()"),
        [cb](const QVariant &r) { cb(r.toString()); });
}

void YoutubePanel::fallbackToWatch()
{
    if (m_fallbackDone)
        return;
    m_fallbackDone = true;
    m_volPending = true; // trang xem thật vừa nạp -> đẩy lại volume khi <video> sẵn sàng
    m_watchdog->stop();

    const int t = qMax(0, m_startSeconds);
    const QUrl url(QStringLiteral("https://www.youtube.com/watch?v=%1&autoplay=1%2")
                       .arg(m_videoId, t > 0 ? QStringLiteral("&t=%1s").arg(t) : QString()));

    m_fallbackConn = connect(m_view, &QWebEngineView::loadFinished, this, [this](bool ok) {
        if (ok)
            armFullscreenFitRetry();
    });

    m_view->load(url);
    emit fellBackToWatchPage();
}

// TỪNG kéo hẳn #movie_player ra làm con trực tiếp <body> (document.body.
// appendChild(p)) rồi ẩn phần còn lại — nhưng #movie_player là 1 CUSTOM
// ELEMENT (Polymer) của YouTube; theo đúng spec Custom Elements, mọi lần
// appendChild() di dời 1 custom element ĐANG GẮN vào DOM đều bắn
// disconnectedCallback() rồi connectedCallback() — kể cả khi đích đến vẫn
// trong cùng document. YouTube dọn dẹp/ trạng thái phát trong disconnectedCallback,
// nên <video> MẤT LUÔN dữ liệu đang phát (readyState tụt về 0, videoWidth/
// Height = 0) => render ĐEN HOÀN TOÀN dù JS API vẫn báo "đang phát" (paused=
// false) — xác nhận qua dbgYtVideoRect(): height=0, videoWH=0x0, readyState=0.
// Sửa: KHÔNG di chuyển #movie_player trong DOM nữa. Vẫn cần "thoát" ra khỏi
// 1 tổ tiên có transform/filter/perspective/contain nào đó (lý do ban đầu
// phải reparent — position:fixed bị khối cha đó bắt làm khung chứa thay vì
// toàn viewport) — nhưng làm bằng cách GỠ các thuộc tính đó trên CHÍNH các
// tổ tiên thay vì bứng gốc phần tử. "Ẩn anh em" cũng làm ở TỪNG cấp cha (từ
// #movie_player lên tới <body>) thay vì chỉ ở cấp <body> như trước.
QString YoutubePanel::fullscreenFitJs()
{
    return QStringLiteral(R"JS((function(){
      function stripContainment(el){
        while(el){
          var cs=getComputedStyle(el);
          if(cs.transform!=='none'||cs.perspective!=='none'||(cs.filter&&cs.filter!=='none')||
             (cs.willChange&&cs.willChange!=='auto')||(cs.contain&&cs.contain!=='none')){
            el.style.setProperty('transform','none','important');
            el.style.setProperty('perspective','none','important');
            el.style.setProperty('filter','none','important');
            el.style.setProperty('will-change','auto','important');
            el.style.setProperty('contain','none','important');
          }
          if(el===document.documentElement) break;
          el=el.parentElement;
        }
      }
      function isolate(el){
        var cur=el;
        while(cur && cur.parentElement){
          var parent=cur.parentElement;
          [].forEach.call(parent.children,function(sib){
            if(sib!==cur && sib.id!=='__hte_blackout_overlay') sib.style.setProperty('display','none','important');
          });
          parent.style.setProperty('overflow','visible','important');
          // YouTube (SPA) đôi lúc tự đặt display:none ở 1 tổ tiên (vd <ytd-app>)
          // trong lúc chuyển trang/skeleton-loading -> toàn bộ nhánh bên trong nó
          // (kể cả #movie_player dù CSS của NÓ đúng) render ra 0x0, ĐEN HOÀN TOÀN
          // dù <video> đã có đủ dữ liệu (readyState=4). Ép hiện lại tổ tiên đó.
          if(getComputedStyle(parent).display==='none')
            parent.style.setProperty('display','block','important');
          if(parent===document.body) break;
          cur=parent;
        }
      }
      function fit(){
        var p=document.getElementById('movie_player')||document.querySelector('.html5-video-player');
        if(!p) return false;
        stripContainment(p.parentElement);
        isolate(p);
        if(window.__hteBlackout){var bo=document.getElementById('__hte_blackout_overlay');if(bo){document.body.appendChild(bo);bo.style.setProperty('display','block','important');}}
        p.style.cssText='position:fixed !important;inset:0 !important;top:0 !important;left:0 !important;width:100vw !important;height:100vh !important;max-width:none !important;max-height:none !important;z-index:2147483647 !important;margin:0 !important;background:#000 !important;';
        // <video> nằm sâu trong nhiều lớp bọc trung gian của YouTube — 1 lớp nào
        // đó trong chuỗi cha thường có height:auto (co theo <body>, mà <body> lúc
        // này height=0 vì mọi nội dung khác đã ẩn hết) nên height:100% trên video
        // resolve ra 0 dù #movie_player (đã dùng đơn vị viewport) đúng 1920x1080.
        // Dùng thẳng đơn vị viewport (100vw/100vh) cho CHÍNH thẻ <video> luôn —
        // không phụ thuộc chuỗi cha trung gian nữa.
        var v=p.querySelector('video');
        if(v) v.style.cssText='width:100vw !important;height:100vh !important;left:0 !important;top:0 !important;position:fixed !important;max-width:none !important;max-height:none !important;object-fit:contain !important;';
        document.documentElement.style.background='#000'; document.body.style.background='#000'; document.body.style.overflow='hidden';
        return true;
      }
      if(!window.__hteFitInt){
        window.__hteFitInt=setInterval(function(){ fit(); },700);
        setTimeout(function(){ clearInterval(window.__hteFitInt); window.__hteFitInt=0; },15000);
      }
      return fit();
    })())JS");
}

void YoutubePanel::armFullscreenFitRetry()
{
    int tries = 0;
    m_fsRetry->disconnect();
    connect(m_fsRetry, &QTimer::timeout, this, [this, tries]() mutable {
        m_view->page()->runJavaScript(fullscreenFitJs(), [this](const QVariant &done) {
            if (done.toBool() && m_fsRetry->isActive()) {
                m_fsRetry->stop();
                emit fullscreenFitDone();
            }
        });
        if (++tries > 15) {
            m_fsRetry->stop();
            emit fullscreenFitDone(); // hết lượt: vẫn mở lớp che, không giữ đen mãi
        }
    });
    m_fsRetry->start();
}
