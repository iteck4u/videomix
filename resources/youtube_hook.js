// Port của youtube-preload.js (bản Electron) sang QtWebEngine.
// Chạy BÊN TRONG trang youtube.com thật (chế độ dự phòng, khi video bị chặn
// nhúng). Nhiệm vụ: hook thẻ <video> thật để báo cho C++ khi video kết thúc
// (tự chuyển bài) + trạng thái play/pause + vị trí phát + tua.
//
// Được tiêm qua QWebEngineProfile::scripts() -> áp cho MỌI trang của profile
// YouTube, nên TỰ chặn: chỉ chạy trên *.youtube.com (không chạy trên trang bọc
// http://127.0.0.1 — trang đó đã có cầu nối riêng qua IFrame API).
(function () {
  try {
    if (!/(^|\.)youtube\.com$/.test(location.hostname)) return;
  } catch (e) { return; }
  if (window.__hteHookInstalled) return;
  window.__hteHookInstalled = true;

  var bridge = null;
  function connectBridge() {
    if (bridge || typeof QWebChannel === 'undefined' || !window.qt || !qt.webChannelTransport) return;
    try {
      new QWebChannel(qt.webChannelTransport, function (ch) { bridge = ch.objects.bridge; });
    } catch (e) {}
  }
  connectBridge();
  var bridgeTimer = setInterval(function () {
    connectBridge();
    if (bridge) clearInterval(bridgeTimer);
  }, 300);

  function dur(v) { return (v && isFinite(v.duration) && v.duration > 0) ? v.duration : 0; }

  // Tắt "tự phát video tiếp theo" của youtube.com — app tự quản việc chuyển bài
  // (nếu để bật, hết video là youtube tự nhảy sang video gợi ý, làm lệch hàng chờ).
  function killAutonav() {
    try {
      var t = document.querySelector('.ytp-autonav-toggle-button');
      if (t && t.getAttribute('aria-checked') === 'true') t.click();
    } catch (e) {}
  }

  // Âm lượng mong muốn do C++ đẩy xuống (YoutubePanel::setVolume đặt window.__hteVol).
  // Áp lại cho MỌI thẻ <video> mới vì YouTube (SPA) hay thay thẻ / chèn quảng cáo,
  // thẻ mới luôn về âm lượng mặc định.
  function applyVol(v) {
    if (!v || typeof window.__hteVol !== 'number') return;
    var vv = window.__hteVol;
    try { v.volume = Math.max(0, Math.min(1, vv / 100)); v.muted = (vv <= 0); } catch (e) {}
  }

  // Che đen: YouTube là SPA, có thể render lại body và xoá mất <div> overlay.
  // Giữ đồng bộ theo window.__hteBlackout (C++ đặt qua applyBlackoutJs()).
  function syncBlackout() {
    var want = !!window.__hteBlackout;
    var r = document.body || document.documentElement;
    if (!r) return;
    var ov = document.getElementById('__hte_blackout_overlay');
    if (!ov) {
      if (!want) return;
      ov = document.createElement('div');
      ov.id = '__hte_blackout_overlay';
      ov.style.cssText = 'position:fixed;inset:0;top:0;left:0;width:100vw;height:100vh;'
                       + 'background:#000;pointer-events:none;';
    }
    if (want) {
      r.appendChild(ov); // luôn là con cuối -> nằm trên #movie_player của trang fallback
      ov.style.setProperty('z-index', '2147483647', 'important');
      ov.style.setProperty('display', 'block', 'important');
    } else {
      ov.style.setProperty('display', 'none', 'important');
    }
  }

  var hooked = null;
  function hookVideo() {
    killAutonav();
    syncBlackout();
    var v = document.querySelector('video');
    if (!v || v === hooked) { applyVol(v); return; }
    hooked = v;
    applyVol(v);
    v.addEventListener('volumechange', function () {
      // YouTube tự chỉnh (vd sau quảng cáo) -> kéo lại theo giá trị người dùng đặt
      if (typeof window.__hteVol === 'number') {
        var want = Math.max(0, Math.min(1, window.__hteVol / 100));
        if (Math.abs(v.volume - want) > 0.02 || v.muted !== (window.__hteVol <= 0)) applyVol(v);
      }
    });
    v.addEventListener('ended', function () { if (bridge) bridge.onEnded(); });
    v.addEventListener('play', function () { if (bridge) bridge.onPlay(); });
    v.addEventListener('pause', function () { if (bridge) bridge.onPause(); });
    v.addEventListener('loadedmetadata', function () {
      if (bridge) bridge.onTime(v.currentTime || 0, dur(v));
    });
    v.addEventListener('timeupdate', function () {
      if (bridge) bridge.onTime(v.currentTime || 0, dur(v));
    });
    // Người dùng tua ngay trong trang YouTube ở khung xem trước -> đồng bộ luôn
    // sang màn hình trình chiếu.
    v.addEventListener('seeked', function () { if (bridge) bridge.onSeeked(v.currentTime || 0); });
  }
  // YouTube là SPA: đổi video KHÔNG nạp lại trang -> thẻ <video> có thể bị thay
  // mới ngầm. Kiểm tra định kỳ để luôn gắn đúng thẻ đang hoạt động.
  setInterval(hookVideo, 1000);
  if (document.readyState !== 'loading') hookVideo();
  document.addEventListener('DOMContentLoaded', hookVideo);

  // ---- Thêm nhanh video khi đang duyệt youtube.com (dùng ở giai đoạn UI hàng chờ) ----
  function findVideoLink(el) {
    return (el && el.closest) ? el.closest('a[href*="watch?v="], a[href*="/shorts/"]') : null;
  }
  function extractId(href) {
    try {
      var u = new URL(href, location.href);
      if (u.searchParams.get('v')) return u.searchParams.get('v');
      var m = u.pathname.match(/\/shorts\/([a-zA-Z0-9_-]{11})/);
      if (m) return m[1];
    } catch (e) {}
    return null;
  }
  function titleNear(a) {
    var scope = a.closest('ytd-rich-item-renderer, ytd-video-renderer, ytd-compact-video-renderer, ytd-grid-video-renderer') || a;
    var el = scope.querySelector('#video-title');
    if (el) {
      var t = (el.getAttribute('title') || el.textContent || '').trim();
      if (t) return t;
    }
    return (a.getAttribute('title') || a.getAttribute('aria-label') || '').trim() || '';
  }
  document.addEventListener('contextmenu', function (e) {
    var a = findVideoLink(e.target);
    if (!a) return;
    var id = extractId(a.getAttribute('href') || a.href);
    if (!id) return;
    e.preventDefault();
    if (bridge) bridge.addFromPage(id, titleNear(a));
  }, true);
  document.addEventListener('click', function (e) {
    if (e.button !== 0) return;
    var a = findVideoLink(e.target);
    if (!a) return;
    var id = extractId(a.getAttribute('href') || a.href);
    if (!id) return;
    // KHÔNG preventDefault -> trang vẫn điều hướng xem video như bình thường.
    if (bridge) bridge.pickFromPage(id, titleNear(a));
  }, true);
})();
