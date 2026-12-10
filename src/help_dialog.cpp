#include "help_dialog.h"

#include "theme.h"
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
    bb->button(QDialogButtonBox::Close)->setText("Đóng");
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

        "<h3>YouTube</h3><ul>"
        "<li>Tab <b>YouTube</b> ở cột trái: dán link, phát trực tiếp ra màn 2.</li>"
        "<li>Phím <kbd>Space</kbd> = phát/tạm dừng, <kbd>S</kbd> = dừng (khi đang ở tab YouTube).</li></ul>"

        "<p style='color:#8A8F98'>Thanh log phía dưới ghi lại mọi thao tác &amp; lỗi.</p>");
}

QString helpHtmlAudio()
{
    return QStringLiteral(
        "<h2 style='color:#46D6FF;margin:0'>Hướng dẫn — giao diện Âm thanh</h2>"

        "<h3>Dự án</h3><ul>"
        "<li>Tự lưu mỗi 3 phút. Nếu chưa lưu thành file, bản nháp được giữ trong cache và hỏi khôi phục ở lần mở sau.</li></ul>"

        "<h3>Thêm nhạc &amp; playlist</h3><ul>"
        "<li>Bấm <b>＋ Thêm nhạc</b> (góc phải lưới), hoặc <b>kéo–thả</b> file nhạc vào.</li>"
        "<li>Kéo thanh <b>Cỡ ô</b> cạnh tiêu đề lưới để thu nhỏ hoặc phóng to các ô nhạc.</li>"
        "<li>Cột trái là <b>playlist</b>: nút <b>＋ Playlist mới</b>; chuột phải để đổi tên / xóa.</li></ul>"

        "<h3>Phát</h3><ul>"
        "<li><b>Nháy đúp</b> một ô nhạc = phát ngay. <b>Bấm 1 lần</b> = chọn sẵn (viền xanh).</li>"
        "<li>Phím tắt: <b>chỉ <kbd>Space</kbd></b> = phát / tạm dừng. (Đã bỏ các phím khác để tránh lỗi map phím.)</li>"
        "<li>Các nút điều khiển phát ở cột trái; <b>Khi hết bài</b>: Kế tiếp / Lặp / Dừng (thanh dưới).</li>"
        "<li><b>Card âm thanh</b>: chọn thiết bị ra ở thanh dưới.</li></ul>"

        "<h3>Tua &amp; xem</h3><ul>"
        "<li><b>Thanh tiến trình</b> ngay dưới waveform — kéo để tua. Bấm thẳng lên <b>waveform</b> cũng tua được.</li>"
        "<li><b>Phổ tần</b> hiển thị realtime khi đang phát.</li></ul>"

        "<h3>Cắt nhạc / âm lượng / fade</h3><ul>"
        "<li><b>Chuột phải</b> ô nhạc → <b>⚙ Âm lượng / cắt đoạn / fade</b>.</li>"
        "<li>Trong hộp thoại: kéo <span style='color:#46d6ff'><b>tay nắm xanh = điểm VÀO</b></span>, "
        "<span style='color:#ff8a3d'><b>tay nắm cam = điểm RA</b></span> ngay trên sóng; bấm chỗ khác để nghe thử.</li>"
        "<li>Ô nhạc đã chỉnh sẽ hiện badge: <b>✂</b> đã cắt · <b>◗</b> có fade · <b>NN%</b> âm lượng riêng.</li></ul>");
}
