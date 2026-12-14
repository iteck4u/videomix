#include "help_dialog.h"

#include "theme.h"
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QTextBrowser>
#include <QVBoxLayout>

void showHelp(QWidget *parent, const QString &title, const QString &bodyHtml)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(title);
    dlg.setModal(true);
    dlg.resize(560, 560);

    auto *v = new QVBoxLayout(&dlg);
    auto *tb = new QTextBrowser(&dlg);
    tb->setOpenExternalLinks(true);
    tb->setObjectName("helpBody"); // style khung: style.qss
    // CSS trong NỘI DUNG HTML (không phải stylesheet widget) — màu lấy từ token.
    tb->setHtml(QString("<style>h3{color:%1;margin:14px 0 6px;} "
                        "b{color:%2;} li{margin:5px 0;} kbd{background:%3;border:1px solid %4;"
                        "border-radius:4px;padding:1px 6px;font-family:Consolas,Menlo,monospace;}"
                        "</style>")
                    .arg(theme::hex(theme::C::go), theme::hex(theme::C::text),
                         theme::hex(theme::C::bg2), theme::hex(theme::C::borderStrong))
                + bodyHtml);
    v->addWidget(tb, 1);

    auto *bb = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
    bb->button(QDialogButtonBox::Close)->setText(QCoreApplication::translate("Help", "Đóng"));
    QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    v->addWidget(bb);

    dlg.exec();
}

QString helpHtmlVideo()
{
    return QStringLiteral(
        "<h2 style='color:#46D6FF;margin:0'>Hướng dẫn — giao diện Video</h2>"

        "<h3>Dự án</h3><ul>"
        "<li>Tự lưu mỗi 3 phút. Nếu chưa lưu thành file, bản nháp được giữ trong cache và hỏi khôi phục ở lần mở sau.</li></ul>"

        "<h3>Thêm &amp; lọc nội dung</h3><ul>"
        "<li>Bấm <b>＋ Thêm media</b> ở cột trái, hoặc <b>kéo–thả</b> file vào danh sách cue.</li>"
        "<li>Hàng nút <b>Tất cả / Video / Ảnh / Nhạc</b> để lọc nhanh.</li>"
        "<li>Mỗi hàng cue có các nút gán phím tắt, chỉnh và xóa. "
        "Chuột phải để đổi vị trí / xóa.</li></ul>"

        "<h3>Phát &amp; chuyển cảnh</h3><ul>"
        "<li><b>Nháy đúp</b> một cue để nạp &amp; phát.</li>"
        "<li><b>◄ CUE</b> / <b>CUE ►</b>: cue trước / sau.</li>"
        "<li>Nút tròn cam <b>GO</b>: chuyển cảnh có crossfade (thời lượng đặt ở thanh CROSSFADE).</li>"
        "<li><b>PHÁT · TẠM DỪNG · STOP</b>: điều khiển bài đang chiếu.</li>"
        "<li><b>⬛</b>: tắt hình tạm thời (blackout nhanh).</li></ul>"

        "<h3>Màn chiếu</h3><ul>"
        "<li><b>● SHOW / ○ BLACKOUT</b> (góc trên trái): hiện/che toàn bộ nội dung ra màn chiếu.</li>"
        "<li><b>Màn 2</b>: chọn màn hình ở ô bên phải rồi bấm <b>MÀN 2 : TẮT/BẬT</b> để mở/đóng cửa sổ chiếu toàn màn hình.</li>"

        "<li><b>Chế độ</b>: <i>Vừa khung hình</i> (không cắt) hoặc <i>Lấp đầy &amp; crop</i>.</li></ul>"

        "<h3>Phím tắt màn chiếu</h3>"
        "<p>Dùng được cả khi cửa sổ chiếu đang che kín app, hoặc đang ở app khác (Windows).</p><ul>"
        "<li><kbd>Ctrl+Shift+0</kbd>: tắt màn chiếu.</li>"
        "<li><kbd>Ctrl+Shift+1</kbd>: bật màn chiếu ở <b>Màn 1</b>, hoặc chuyển sang Màn 1 nếu đang chiếu ở màn khác.</li>"
        "<li><kbd>Ctrl+Shift+2</kbd>: bật / chuyển màn chiếu sang <b>Màn 2</b>. Có thêm màn thì <kbd>Ctrl+Shift+3</kbd>… tương tự.</li>"
        "<li><kbd>Shift+Esc</kbd>: tắt màn chiếu (khi đang ở app).</li>"
        "<li>Số màn đúng như trong ô chọn màn hình (Màn 1, Màn 2…).</li></ul>"
        "<p style='color:#FFB347'><b>Lỡ bật màn chiếu đè lên màn điều khiển</b> (không bấm được gì): "
        "bấm <kbd>Ctrl+Shift+0</kbd> để tắt, hoặc <kbd>Ctrl+Shift+2</kbd> để đưa nó sang màn 2.</p>"

        "<h3>YouTube</h3><ul>"
        "<li>Tab <b>YouTube</b> ở cột trái: dán link, phát trực tiếp ra màn 2.</li>"
        "<li>Phím <kbd>Space</kbd> = phát/tạm dừng, <kbd>S</kbd> = dừng (khi đang ở tab YouTube).</li></ul>"

        "<p style='color:#8A8F98'>Thanh log phía dưới ghi lại mọi thao tác &amp; lỗi.</p>");
}

QString helpHtmlAudio()
{
    const QString title = QCoreApplication::translate("Help",
        "<h2 style='color:#46D6FF;margin:0'>Hướng dẫn — giao diện Âm thanh</h2>");
#ifdef HTE_AUDIO_ONLY
    const QString project = QCoreApplication::translate("Help",
        "<h3>Dự án &amp; lưu file</h3><ul>"
        "<li><b>Tệp → Lưu dự án</b> (<kbd>Ctrl+S</kbd>) lưu toàn bộ playlist, thứ tự bài, phím tắt, "
        "điểm cắt, fade và âm lượng riêng vào 1 file <b>.phatnhac</b>. Bấm đúp file đó để mở lại.</li>"
        "<li>Tên file trên thanh tiêu đề có dấu <b>●</b> nghĩa là còn thay đổi chưa lưu. "
        "Đóng app, mở dự án khác hay tạo dự án mới khi còn thay đổi, app sẽ hỏi lưu trước.</li>"
        "<li>Tự lưu mỗi 1 phút. Dự án đã có file thì ghi thẳng vào file đó; chưa có file thì giữ bản nháp "
        "và hỏi khôi phục ở lần mở sau.</li>"
        "<li>File được ghi an toàn: mất điện hay rút USB giữa lúc lưu không làm hỏng file cũ. "
        "Lần đầu ghi đè trong mỗi lần mở app, bản cũ được giữ lại thành file <b>.phatnhac.bak</b> cạnh đó.</li>"
        "<li><b>Tệp → Mở gần đây</b>: mở lại nhanh các dự án vừa dùng.</li>"
        "<li>Chép dự án sang máy khác: để file nhạc trong cùng thư mục với file <b>.phatnhac</b> "
        "(hoặc thư mục con). Khi mở, app tự tìm lại các bài bị đổi chỗ theo tên file.</li></ul>");
#else
    const QString project = QStringLiteral(
        "<h3>Dự án</h3><ul>"
        "<li>Tự lưu mỗi 3 phút. Nếu chưa lưu thành file, bản nháp được giữ trong cache và hỏi khôi phục ở lần mở sau.</li></ul>");
#endif
    return title + project + QCoreApplication::translate("Help",
        "<h3>Thêm nhạc &amp; playlist</h3><ul>"
        "<li>Bấm <b>＋ Thêm nhạc</b> (góc phải lưới), hoặc <b>kéo–thả</b> file nhạc vào.</li>"
        "<li>Cạnh tiêu đề lưới có <b>một thanh kéo dùng chung</b>. Nút bên trái thanh cho biết đang chỉnh gì: "
        "<b>Cỡ thẻ ⇄</b> = độ rộng thẻ bài (px), <b>Aa Cỡ chữ ⇄</b> = cỡ chữ trong thẻ (80–160%). "
        "Bấm nút đó để đổi qua lại. App nhớ cả hai cho lần mở sau.</li>"
        "<li>Cột trái là <b>playlist</b>: nút <b>＋ Playlist mới</b>; chuột phải để đổi tên / xóa.</li></ul>"

        "<h3>Phát</h3><ul>"
        "<li><b>Nháy đúp</b> một thẻ bài = phát ngay. <b>Bấm 1 lần</b> = chọn sẵn (viền xanh).</li>"
        "<li><kbd>Space</kbd> = phát / tạm dừng. Gán phím riêng cho từng bài: <b>chuột phải</b> thẻ bài → <b>Gán phím tắt</b>.</li>"
        "<li>Các nút điều khiển phát ở cột trái; <b>Khi hết bài</b>: Kế tiếp / Lặp / Dừng (thanh dưới).</li>"
        "<li><b>Card âm thanh</b>: chọn thiết bị ra ở thanh dưới.</li>"
        "<li>Thanh <b>Âm lượng</b> (tổng và riêng từng bài) có <span style='color:#e63232'><b>vạch đỏ = 100%</b></span>: "
        "kéo tới gần sẽ dính ở 100%, kéo thêm mới qua được. <b>Bấm đúp</b> thanh để về ngay 100%.</li></ul>"

        "<h3>Tua &amp; xem</h3><ul>"
        "<li><b>Thanh tiến trình</b> ngay dưới waveform — kéo để tua. Bấm thẳng lên <b>waveform</b> cũng tua được.</li>"
        "<li><b>Phổ tần</b> hiển thị realtime khi đang phát.</li>"
        "<li><b>Thanh chia</b> giữa khu sóng nhạc / phổ tần và DANH SÁCH NHẠC kéo lên xuống được: "
        "kéo lên để danh sách rộng hơn, kéo xuống để sóng nhạc to hơn. App nhớ vị trí đã kéo.</li></ul>"

        "<h3>Màn hình nhỏ</h3><ul>"
        "<li><b>Tệp → Cỡ giao diện</b>: thu/phóng cả app (60–125%), áp khi mở lại app. "
        "Máy 1920x1080 để Windows phóng to 150% thì chọn <b>67%</b>; Windows 125% thì chọn <b>80%</b>.</li></ul>"

        "<h3>Cắt nhạc / âm lượng / fade</h3><ul>"
        "<li><b>Chuột phải</b> thẻ bài → <b>⚙ Âm lượng / cắt đoạn / fade</b>.</li>"
        "<li>Trong hộp thoại: kéo <span style='color:#46d6ff'><b>tay nắm xanh = điểm VÀO</b></span>, "
        "<span style='color:#ff8a3d'><b>tay nắm cam = điểm RA</b></span> ngay trên sóng; bấm chỗ khác để nghe thử.</li>"
        "<li>Thẻ bài đã chỉnh sẽ hiện badge: <b>✂</b> đã cắt · <b>◗</b> có fade · <b>NN%</b> âm lượng riêng.</li></ul>")
        + QCoreApplication::translate("Help",
        "<h3>Phổ tần</h3><ul>"
        "<li>Bấm chữ <b>PHỔ TẦN</b> để chọn kiểu vẽ. <b>Đồng hồ VU</b> là kim analog như đồng hồ thật.</li>"
        "<li>Tích <b>Giữ đỉnh</b> để mỗi cột có vạch đỉnh giữ một lúc rồi rơi chậm, xem đỉnh lên tới đâu "
        "(chỉ cho các kiểu dạng cột).</li></ul>")
        + QCoreApplication::translate("Help",
        "<h3>Điều khiển một chạm (lúc đang dẫn)</h3><ul>"
        "<li><b>MC nói</b> (<kbd>F2</kbd>): nhạc hạ nhỏ để MC nói, bấm lại là nhạc lên. Vẫn giữ khi sang bài khác.</li>"
        "<li><b>Fade out</b> (<kbd>F3</kbd>): nhạc nhỏ dần rồi dừng, không bị cụt. Bấm lại lúc đang nhỏ dần để hủy.</li>"
        "<li><b>Điệp khúc</b> (<kbd>F4</kbd>): nhảy tới điệp khúc của bài đang phát. Đánh dấu: chuột phải nút "
        "<b>Điệp khúc</b> lúc nhạc đang tới đoạn đó, hoặc gõ thời gian trong <b>⚙</b> của bài. Thẻ bài có điệp khúc hiện <b>♪</b>.</li>"
        "<li><b>Lặp cả list</b>: hết bài cuối quay lại bài đầu. <b>Trộn bài</b>: bài kế chọn ngẫu nhiên, hết vòng mới lặp lại. "
        "Lặp một bài: <b>Khi hết bài → Lặp</b>.</li>"
        "<li><b>Chuyển bài</b> (1–10 s): đổi bài bằng tay lúc đang phát thì bài cũ nhỏ dần rồi bài mới lên dần. "
        "<b>Tắt</b> = đổi ngay.</li>"
        "<li><b>Chuột phải</b> từng nút để chỉnh mức nhạc khi MC nói, thời gian Fade out và <b>gán phím</b>. "
        "Nút <b>Phím điều khiển</b> liệt kê mọi phím, kể cả Bài kế / Bài trước / Dừng. Một phím chỉ dùng cho một việc: "
        "phím đã gán cho bài thì không gán cho nút được, và ngược lại.</li></ul>")
        + QCoreApplication::translate("Help",
        "<h3>Kéo thả bài</h3><ul>"
        "<li>Kéo một thẻ bài tới chỗ khác trong lưới để đổi thứ tự. Vạch xanh chỉ chỗ sẽ thả.</li>"
        "<li>Kéo thẻ bài thả vào tên một playlist ở cột trái để chuyển bài sang playlist đó (vào cuối danh sách). "
        "Bài đang phát vẫn phát tiếp.</li></ul>");
}
