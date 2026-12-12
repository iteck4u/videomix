#include "about_dialog.h"

#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

// Do CMake định nghĩa (target_compile_definitions) — fallback chỉ để IDE/lint
// không báo lỗi khi phân tích ngoài hệ build.
#ifndef HTE_APP_VERSION
#define HTE_APP_VERSION "0.0.0-dev"
#endif
// Tên hiển thị: bản đầy đủ "HTE ProPlayer", bản chỉ âm thanh do CMake đặt.
#ifndef HTE_APP_DISPLAY_NAME
#define HTE_APP_DISPLAY_NAME "HTE ProPlayer"
#endif

AboutDialog::AboutDialog(QWidget *parent) : QDialog(parent)
{
    setWindowTitle(QCoreApplication::translate("About", "Giới thiệu — %1").arg(QStringLiteral(HTE_APP_DISPLAY_NAME)));
    setModal(true);
    resize(600, 600);

    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(22, 20, 22, 18);
    v->setSpacing(12);

    // Nội dung TĨNH (chỉ hiển thị) — rich-text trong QLabel, cho cuộn vì đoạn dài.
    // Tên công ty giữ nguyên "Hải Tú Event"; tên phần mềm là "HTE ProPlayer".
#ifdef HTE_STORE_EDITION
    // Bản Microsoft Store: giới thiệu trung tính, không tên công ty / số điện thoại.
    auto *body = new QLabel(
        QStringLiteral("<h3 style='color:#4FD1D9; margin:0 0 6px'>" HTE_APP_DISPLAY_NAME "</h3>")
        + QCoreApplication::translate("About",
            "<p style='line-height:150%; color:#c9ccd1'>Trình phát nhạc cho sự kiện và sân khấu: nhiều "
            "danh sách phát, phím tắt cho từng bài, dạng sóng, phổ tần, fade và đếm ngược thời gian còn lại.</p>"
            "<p style='line-height:150%; color:#c9ccd1'>Mọi thứ chạy trên máy của bạn, không cần tài khoản.</p>"));
#else
    auto *body = new QLabel(
        QCoreApplication::translate("About", "<h3 style='color:#FF6A2B; margin:0 0 6px'>Hải Tú Event – Giải Pháp Sự Kiện Trọn Gói "
        "&amp; Phần Mềm Trình Chiếu Chuyên Nghiệp</h3>"

        "<p style='line-height:150%; color:#c9ccd1'>Hải Tú Event cung cấp dịch vụ kỹ thuật sự kiện "
        "trọn gói cho hội nghị, đám cưới và chương trình quy mô vừa – nhỏ. Với sự kiện trực tiếp, "
        "không có cơ hội làm lại — nên độ chính xác và ổn định trong từng khâu kỹ thuật luôn là ưu "
        "tiên hàng đầu của chúng tôi.</p>"

        "<p style='line-height:150%; color:#c9ccd1'>Bên cạnh dịch vụ tổ chức và kỹ thuật, chúng tôi "
        "phát triển <b>HTE ProPlayer</b> — phần mềm trình chiếu âm thanh, video cho sự kiện — được "
        "xây dựng từ chính nhu cầu vận hành thực tế, không phải lý thuyết trên giấy.</p>"

        "<p style='color:#EDEEF0; font-weight:700; margin:10px 0 2px'>Hệ sinh thái dịch vụ tại "
        "Hải Tú Event</p>"
        "<ul style='line-height:150%; color:#c9ccd1; margin-top:0'>"
        "<li><b>Event &amp; Show Setup:</b> Thiết kế, dàn dựng và vận hành sự kiện trọn gói, trang "
        "thiết bị đồng bộ.</li>"
        "<li><b>Hệ thống LED &amp; Ánh sáng:</b> Màn hình LED, hệ thống ánh sáng sân khấu chuyên "
        "nghiệp.</li>"
        "<li><b>Live Stream &amp; Âm thanh:</b> Livestream ổn định, hệ thống âm thanh đảm bảo chất "
        "lượng cho sân khấu lớn.</li>"
        "<li><b>Phần mềm chuyên dụng:</b> HTE ProPlayer — phần mềm trình chiếu âm thanh/video sự "
        "kiện, tối ưu cho thao tác nhanh và vận hành ổn định trong lúc diễn.</li>"
        "</ul>"

        "<p style='line-height:150%; color:#c9ccd1'>Chúng tôi cung cấp thiết bị và phần mềm đi kèm "
        "hỗ trợ kỹ thuật trong suốt quá trình sử dụng. Uy tín và độ ổn định là tiêu chí hàng đầu "
        "trong mọi hợp tác với anh em kỹ thuật trong nghề.</p>"

        "<p style='color:#EDEEF0; font-weight:700; margin:10px 0 2px'>Kết nối cùng Hải Tú Event</p>"
        "<p style='line-height:150%; color:#c9ccd1'>Hotline / Zalo: "
        "<b>0967.497.680 – 0898.578.567</b><br>"
        "Liên hệ Zalo hoặc Facebook để được tư vấn chi tiết.</p>"));
#endif
    body->setWordWrap(true);
    body->setTextInteractionFlags(Qt::TextBrowserInteraction);
    body->setOpenExternalLinks(true);
    body->setAlignment(Qt::AlignTop | Qt::AlignLeft);

    auto *scroll = new QScrollArea(this);
    scroll->setWidget(body);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setObjectName("dialogFitScroll"); // nền trong suốt: style.qss
    scroll->viewport()->setAutoFillBackground(false);
    body->setObjectName("dialogFitContent");
    v->addWidget(scroll, 1);

    auto *verLbl = new QLabel(QCoreApplication::translate("About", "%1  ·  phiên bản %2")
                                   .arg(QStringLiteral(HTE_APP_DISPLAY_NAME), QStringLiteral(HTE_APP_VERSION)),
                               this);
    verLbl->setObjectName("hintLabel");
    verLbl->setAlignment(Qt::AlignRight);
    v->addWidget(verLbl);

    auto *bb = new QDialogButtonBox(QDialogButtonBox::Close, this);
    bb->button(QDialogButtonBox::Close)->setText(QCoreApplication::translate("About", "Đóng"));
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    v->addWidget(bb);
}
