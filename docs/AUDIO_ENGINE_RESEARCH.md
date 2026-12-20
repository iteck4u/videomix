# Các app phát âm thanh đưa tiếng ra loa và vẽ phổ thế nào (cho HTE 0.8)

Ngày 12/12/2026. Viết cho nhánh `audio-0.8`.

## Tóm tắt

- Mọi app làm tốt chuyện này đều theo một nguyên tắc: **một luồng tiếng duy nhất**. Cùng một bộ mẫu vừa đẩy ra card, vừa đưa vào bộ phân tích phổ, và phổ được lùi lại đúng bằng độ trễ của card. Không app nào mở hai trình phát song song rồi cố canh cho khớp.
- Bản 0.7 của HTE làm ngược lại: một VLC phát ra loa, một VLC thứ hai giải mã riêng để vẽ phổ, cứ 0,5 giây kéo lại cho khớp. Hai đồng hồ trôi khác nhau nên phổ lúc nhanh lúc chậm hơn tiếng.
- Bản 0.8 dùng **một VLC chỉ để giải mã**, mẫu đi qua app, app tự đưa ra card bằng **QAudioSink của Qt** (Qt Multimedia đã có sẵn trong bản build, không thêm thư viện mới) và vẽ phổ từ đúng những mẫu đang kêu.
- VLC vẫn là lựa chọn hợp lý nhất cho HTE lúc này (xem mục 4). Thứ có thể thay sau này là phần đưa tiếng ra loa (miniaudio), không phải phần giải mã.

## 1. Các app khác làm thế nào

| App | Đưa tiếng ra card | Phổ / đồng hồ đo lấy từ đâu |
|---|---|---|
| **Mixxx** (DJ, mã mở) | Một "engine" chạy theo nhịp của card ra chính. Chọn API: ASIO, WDM-KS, WASAPI (Windows), CoreAudio (Mac), ALSA/JACK (Linux). Bộ đệm khuyên 23–64 ms, và khuyên chạy thử ≥ 30 phút trước buổi diễn. | Từ chính khối mẫu engine vừa trộn để đưa ra card. |
| **mpv** | Mỗi hệ điều hành một driver riêng (`coreaudio`, `wasapi`, `pulse`…), có tuỳ chọn độ dài bộ đệm. Đồng hồ video chạy theo đồng hồ tiếng. | Không có phổ sẵn; vẽ phổ phải chèn bộ lọc vào chuỗi xử lý tiếng (cùng luồng). |
| **foobar2000** + `foo_vis_spectrum_analyzer` | Một output (WASAPI…) | Plugin đọc đúng đoạn mẫu đang kêu do foobar cung cấp, rồi FFT/CQT; có thông số "rơi" (dB/giây) và "afterglow" 80–150 ms để cột không giật. |
| **VLC** (app VLC) | Module output theo hệ điều hành: `mmdevice`/WASAPI trên Windows, `auhal` trên Mac. VLC đo độ trễ của card và tự canh. | Visualizer của VLC là bộ lọc gắn vào **cùng** luồng tiếng đang phát. |
| **BASS** (thư viện, nhiều app karaoke/radio dùng) | Một output | `BASS_ChannelGetData` giữ thêm dữ liệu ngoài bộ đệm "để tính đến độ trễ của card và trả về đúng đoạn đang được nghe". Tức là cũng một luồng, lùi theo độ trễ. |
| **Resolume** | Chọn card ra trong Preferences, có Buffer Size ("bộ đệm lớn hơn thì trễ hơn") và Clip Start Offset (ms) để bù trễ. | FFT lấy từ tiếng clip đang phát, hoặc từ một ngõ vào ngoài (External Audio FFT Input). |

Hai bài học cho HTE:

1. **Phổ và loa phải ăn chung một bộ mẫu.** Đó là chỗ 0.7 sai.
2. **Luôn có một ô bù trễ bằng ms** (Resolume: Clip Start Offset; foobar: afterglow; Mixxx: chỉnh bộ đệm). Card Bluetooth trễ 150–250 ms mà máy không đo được chính xác, nên người chạy show phải tự bù. HTE 0.8 có ô **Lệch phổ** cho việc này.

## 2. Bản 0.8 làm thế nào

```
file nhạc ──► VLC (chỉ giải mã, 16-bit, đúng tần số của card)
                 │ mỗi khối mẫu kèm "giờ phải kêu" (pts)
                 ▼
             PcmBridge (bộ đệm 5 giây trong app)
                 │ lấy đúng mẫu tới giờ kêu, nhân âm lượng/fade
                 ▼
             QAudioSink (thread riêng, ưu tiên cao, đệm 120 ms) ──► card
                 │ cùng lúc ghi lại: mẫu này sẽ kêu lúc nào
                 ▼
             Bộ phân tích phổ: FFT 4096 mẫu, tâm cửa sổ = mẫu đang kêu bây giờ − Lệch phổ
```

Những điểm đáng nói:

- **Canh giờ theo pts của VLC.** VLC gửi mỗi khối kèm thời điểm nó phải kêu. Tới sớm thì app chèn im lặng chờ, tới trễ thì bỏ bớt. Khi đang phát liền mạch, app chỉ sửa nếu lệch quá 250 ms, để sai số đo nhỏ không làm rè tiếng.
- **Âm lượng và fade làm trong app**, nhân trên từng mẫu (không còn bậc thang 30 ms). Giữ nguyên đường cong cũ (mức³) để show cũ không đổi độ to. Trên Mac giữ giới hạn 100% như trước.
- **Pause/tiếp tục** có vuốt 5 ms để không "bụp". Hết bài thì chờ phát nốt phần đuôi rồi mới báo hết bài.
- **Chọn card:** "Mặc định hệ thống" đi theo card mặc định của máy. Card đã chọn mà bị rút thì tự chuyển sang mặc định và báo trên trang, cắm lại thì tự quay về. Card cũ lưu ở bản 0.7 (id của VLC) được khớp lại theo tên; không khớp được thì phát qua mặc định, không lỗi.
- **Đổi sang card khác tần số** (44,1 ↔ 48 kHz) thì VLC giải mã lại từ đúng chỗ đang phát.

Giới hạn của VLC 3 mà thiết kế phải chịu (đã đọc mã nguồn VLC 3.0.21, module `amem`):

- Chỉ nhận định dạng 16-bit ("S16N"), dù bên trong có thể là float. 16-bit đủ cho loa show, nhưng không phải 24/32-bit.
- `amem` không báo độ trễ cho VLC, nên phần canh giờ phải do app làm (đã làm trong PcmBridge).
- Lệnh xoá bộ đệm khi tua không kèm thời điểm, nên app bỏ hết mẫu cũ và canh lại từ khối mới.

## 3. QAudioSink hay miniaudio/PortAudio

| | QAudioSink (đã chọn) | miniaudio | PortAudio |
|---|---|---|---|
| Thêm vào build | Không: Qt Multimedia đã có trong cả hai CI | 1 file header, mã mở (public domain/MIT) | Thư viện C riêng, phải build cho từng máy |
| Độ trễ | Bản Qt 6.8 chỉ có kiểu "kéo dữ liệu" qua QIODevice, đệm mặc định 250 ms; HTE đặt 120 ms và chạy trên thread riêng | Callback thẳng từ thread của card, độ trễ thấp nhất | Callback, có ASIO trên Windows |
| Rút/cắm card | Qt báo danh sách card đổi; app tự chuyển | Có, nhưng bản 0.11 từng crash khi Windows tự chuyển card (đã sửa ở nhánh dev 0.12) | Phải tự làm |
| Rủi ro | Thấp: không thêm gì để ký/đóng gói | Thêm mã mới cần test kỹ trên Mac + Windows | Nặng nhất |

Lý do chọn QAudioSink cho 0.8: không thêm phụ thuộc (an toàn cho ký mã, đóng gói Mac, installer), độ trễ 120 ms không ảnh hưởng vì phổ đã được lùi đúng bằng độ trễ đó. Nếu sau này cần trễ thấp hơn (ví dụ tiếng phải khớp với bấm phím trực tiếp), có thể thay riêng lớp `AudioOutput` bằng miniaudio mà không đụng phần còn lại. Qt bản mới hơn 6.8 cũng có kiểu callback cho QAudioSink.

## 4. Có trình phát nào hơn VLC không (cho riêng trang Âm thanh)

| Lựa chọn | Hơn VLC ở đâu | Kém ở đâu | Hợp với HTE? |
|---|---|---|---|
| **VLC (libVLC 3)** — đang dùng | Đọc gần như mọi định dạng; đã nằm sẵn trong app cho video, YouTube; đã đóng gói Mac + Windows ổn | Đường lấy mẫu (`amem`) chỉ 16-bit, không có đồng hồ trễ, phải tự canh | **Có.** Giữ lại, chỉ thay phần ra loa |
| **FFmpeg giải mã trực tiếp** (libavformat/libavcodec) | Mẫu float đầy đủ, kiểm soát hoàn toàn từng khung, không có "hộp đen" | Phải tự viết: đọc file, tua, đổi tần số, xử lý lỗi file — khối lượng lớn; thêm thư viện cần đóng gói cho Mac Intel, Apple silicon, Windows | Chỉ nên làm nếu sau này cần 24-bit hoặc xử lý mẫu sâu |
| **libmpv** | Bộ ra loa của mpv rất tốt, đồng hồ tiếng chuẩn | API công khai của libmpv không có callback trả mẫu PCM cho app, nên vẽ phổ vẫn phải làm vòng; thêm một engine thứ hai bên cạnh VLC | Không |
| **Qt Multimedia (QMediaPlayer)** | Có sẵn | Không đưa mẫu ra để vẽ phổ trong lúc vẫn phát ra loa; dùng FFmpeg/hệ điều hành bên dưới, hành vi khác nhau giữa Mac và Windows | Không |
| **BASS** | Rất gọn: một lệnh lấy FFT "đúng đoạn đang nghe", hỗ trợ nhiều card | Không mã mở; miễn phí chỉ khi không kiếm tiền từ app. Bán hoặc dùng thương mại phải mua giấy phép (từ €125 shareware tới €950 một sản phẩm thương mại, tính theo từng nền tảng) | Chỉ khi chấp nhận trả phí giấy phép |
| **miniaudio** (bộ giải mã) | Nhẹ, một file | Chỉ đọc WAV/FLAC/MP3; không có AAC/M4A, OGG… mà show hay gặp | Không làm bộ giải mã; có thể làm bộ ra loa (mục 3) |

Kết luận: không có thư viện nào hơn VLC đủ để đáng thay ngay. Phần làm phổ lệch ở bản 0.7 không phải lỗi giải mã của VLC mà do chạy hai trình phát. Giữ VLC để giải mã là ít rủi ro nhất cho show; điểm có thể nâng cấp sau là bộ ra loa (miniaudio) hoặc chuyển sang FFmpeg nếu thật sự cần 24-bit.

## Nguồn

- Mixxx manual, Sound Hardware: https://manual.mixxx.org/2.6/gl/chapters/preferences/sound_hardware
- mpv, audio output drivers: https://git.tjdev.de/mirror/mpv/raw/commit/fcb320fd3fd3b1fc5549c009f23fc831bd37a495/DOCS/man/ao.rst
- mpv, audio filters: https://github.com/mpv-player/mpv/blob/222899fbbe523320e66ae1600fabe45b58d48686/DOCS/man/af.rst
- foo_vis_spectrum_analyzer: https://www.github.com/stuerp/foo_vis_spectrum_analyzer
- libVLC audio callback (pts = thời điểm phải phát): https://python-vlc.readthedocs.io/en/latest/api/vlc/AudioPlayCb.html
- Diễn đàn VideoLAN, đồng bộ A/V với output tự làm: https://forum.videolan.org/viewtopic.php?p=518379
- Mã nguồn VLC 3.0.21 (`modules/audio_output/amem.c`, `src/audio_output/dec.c`, `mmdevice.c`, `auhal.c`): https://github.com/videolan/vlc/tree/3.0.21
- BASS_ChannelGetData: https://www.un4seen.com/doc/bass/BASS_ChannelGetData.html
- BASS, giấy phép: https://www.un4seen.com/bass.html
- Resolume Preferences: https://resolume.com/support/en/6/preferences
- Qt 6.8 QAudioSink: https://doc.qt.io/qt-6.8/qaudiosink.html
- Qt bản mới, QAudioSink có callback: https://doc.qt.io/QT-6/qaudiosink.html
- Windows tự chuyển card (Win10 1607 trở lên): https://learn.microsoft.com/en-us/windows/win32/coreaudio/automatic-stream-routing
- miniaudio, crash khi WASAPI tự chuyển card: https://www.github.com/mackron/miniaudio/issues/758
