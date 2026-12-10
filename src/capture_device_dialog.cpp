#include "capture_device_dialog.h"

#include "capture_device.h"
#include "app_icons.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHash>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace {
constexpr int DeviceIdRole = Qt::UserRole + 1;

// A4: nếu 2+ thiết bị trùng FriendlyName, thêm hậu tố "(#N)" CHỈ TRÊN NHÃN
// HIỂN THỊ để người dùng phân biệt được trong combobox — giá trị thật dùng để
// mở (:dshow-vdev/-adev) vẫn là FriendlyName gốc (itemData vai trò UserRole),
// deviceId nội bộ (DevicePath/fallback) lưu riêng ở UserRole+1.
void fillCombo(QComboBox *box, const QVector<CaptureDeviceInfo> &devices)
{
    QHash<QString, int> total;
    for (const CaptureDeviceInfo &d : devices)
        total[d.friendlyName]++;
    QHash<QString, int> seen;
    for (const CaptureDeviceInfo &d : devices) {
        QString label = d.friendlyName;
        if (total.value(d.friendlyName) > 1)
            label = QStringLiteral("%1  (#%2)").arg(d.friendlyName).arg(++seen[d.friendlyName]);
        box->addItem(label, d.friendlyName);
        box->setItemData(box->count() - 1, d.deviceId, DeviceIdRole);
    }
}
} // namespace

CaptureDeviceDialog::CaptureDeviceDialog(QWidget *parent) : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Thêm nguồn Capture (card thu hình)"));
    setModal(true);
    resize(460, 200);

    auto *root = new QVBoxLayout(this);

    auto *form = new QFormLayout;
    m_video = new QComboBox(this);
    m_audio = new QComboBox(this);
    form->addRow(QStringLiteral("Thiết bị hình:"), m_video);
    form->addRow(QStringLiteral("Thiết bị tiếng:"), m_audio);
    root->addLayout(form);

    auto *hint = new QLabel(
        QStringLiteral("Cắm/rút thiết bị xong bấm “Làm mới danh sách”. "
                       "Nếu card có tiếng qua HDMI thì chọn thiết bị tiếng tương ứng."),
        this);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color:#8A8F98; font-size:11px;"));
    root->addWidget(hint);

    auto *refreshBtn = new QPushButton(QStringLiteral("Làm mới danh sách"), this);
    setUiIcon(refreshBtn, "refresh-cw");
    root->addWidget(refreshBtn);

    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    bb->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Thêm"));
    bb->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Hủy"));
    root->addWidget(bb);

    connect(refreshBtn, &QPushButton::clicked, this, &CaptureDeviceDialog::refresh);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);

    refresh();
}

void CaptureDeviceDialog::refresh()
{
    const QString keepV = m_video->currentData().toString();
    const QString keepVId = m_video->currentData(DeviceIdRole).toString();
    const QString keepA = m_audio->currentData().toString();
    const QString keepAId = m_audio->currentData(DeviceIdRole).toString();

    m_video->clear();
    fillCombo(m_video, enumerateVideoCaptureDevicesInfo());

    m_audio->clear();
    m_audio->addItem(QStringLiteral("— không lấy tiếng —"), QString());
    m_audio->setItemData(0, QString(), DeviceIdRole);
    fillCombo(m_audio, enumerateAudioCaptureDevicesInfo());

    // Khôi phục lựa chọn cũ theo deviceId trước (chính xác hơn khi có trùng
    // tên), rồi mới rơi về so tên nếu deviceId không còn thấy nữa.
    int vi = keepVId.isEmpty() ? -1 : m_video->findData(keepVId, DeviceIdRole);
    if (vi < 0)
        vi = m_video->findData(keepV);
    if (vi >= 0)
        m_video->setCurrentIndex(vi);

    int ai = keepAId.isEmpty() ? -1 : m_audio->findData(keepAId, DeviceIdRole);
    if (ai < 0)
        ai = m_audio->findData(keepA);
    if (ai >= 0)
        m_audio->setCurrentIndex(ai);
}

QString CaptureDeviceDialog::videoDevice() const
{
    return m_video->currentData().toString();
}

QString CaptureDeviceDialog::audioDevice() const
{
    // index 0 = "không lấy tiếng" -> data rỗng
    return m_audio->currentData().toString();
}

QString CaptureDeviceDialog::videoDeviceId() const
{
    return m_video->currentData(DeviceIdRole).toString();
}

QString CaptureDeviceDialog::audioDeviceId() const
{
    return m_audio->currentData(DeviceIdRole).toString();
}
