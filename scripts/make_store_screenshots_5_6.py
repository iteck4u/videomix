# Ảnh Store số 5: điều khiển một chạm (MC nói, Fade out, Điệp khúc...). Chạy:
#   python3 scripts/make_store_screenshots_5_6.py <ảnh-5.png> <ảnh-6.png> <thư-mục-ra> [ảnh-5-EN.png] [ảnh-6-EN.png]
# (ảnh tiếng Việt dùng cho cả bản EN nếu không có ảnh EN)
# ảnh 5: chụp app 1238x780 (hàng Một chạm). ảnh 6: chụp cả cửa sổ đang mở menu Phím điều khiển
# (bỏ thanh tiêu đề có chữ HTE, chỉ lấy nội dung app + menu).
# Cùng kiểu với scripts/make_store_screenshots.py (nền, bóng, chữ trên, ảnh dưới 1:1).
from PIL import Image, ImageDraw, ImageFont, ImageFilter
import sys, os
F = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'resources', 'fonts') + '/'
SHOT, SHOT6, OUT = sys.argv[1], sys.argv[2], sys.argv[3]
SHOT_EN = sys.argv[4] if len(sys.argv) > 4 else None
SHOT6_EN = sys.argv[5] if len(sys.argv) > 5 else None  # ảnh 5 giao diện tiếng Anh (cả cửa sổ, có thanh tiêu đề)
os.makedirs(OUT, exist_ok=True)
W, H = 1920, 1080
ACC = (79, 209, 217)

def bg():
    im = Image.new('RGB', (W, H)); d = ImageDraw.Draw(im)
    for y in range(H):
        t = y / H
        d.line([(0, y), (W, y)], fill=tuple(int(a + (b - a) * t) for a, b in zip((16, 28, 40), (7, 10, 14))))
    glow = Image.new('L', (W, H), 0)
    ImageDraw.Draw(glow).ellipse([W * 0.55, -H * 0.4, W * 1.3, H * 0.55], fill=90)
    glow = glow.filter(ImageFilter.GaussianBlur(160))
    return Image.composite(Image.new('RGB', (W, H), (20, 90, 100)), im, glow)

def paste_shot(im, shot, x, y):
    sh = Image.new('RGBA', (shot.width + 80, shot.height + 80), (0, 0, 0, 0))
    ImageDraw.Draw(sh).rounded_rectangle([40, 48, shot.width + 40, shot.height + 48], 14, fill=(0, 0, 0, 170))
    sh = sh.filter(ImageFilter.GaussianBlur(18))
    im.paste(sh, (x - 40, y - 40), sh)
    mask = Image.new('L', shot.size, 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, shot.width - 1, shot.height - 1], 10, fill=255)
    im.paste(shot.convert('RGB'), (x, y), mask)
    ImageDraw.Draw(im).rounded_rectangle([x - 1, y - 1, x + shot.width, y + shot.height], 11, outline=(60, 80, 95), width=1)

def text(d, xy, s, size, font='Inter-ExtraBold.ttf', fill=(255, 255, 255), anchor='la'):
    d.text(xy, s, font=ImageFont.truetype(F + font, size), fill=fill, anchor=anchor)

T = {
    'vi': ('Điều khiển nhạc một chạm khi dẫn',
           'MC nói, Fade out, vào thẳng điệp khúc, lặp và trộn bài, chuyển bài mượt. Nút nào cũng gán được phím.'),
    'en': ('One-touch music control for live hosting',
           'Duck for the MC, fade out, jump to the chorus, loop or shuffle, smooth track changes. Every button takes a hotkey.'),
}
vi_shot = Image.open(SHOT).convert('RGB')
# Hàng "Một chạm" trong ảnh chụp 1238x780 (bản 13/12): y ~ 668..708
SHOTS = {'vi': (vi_shot, (3, 666, vi_shot.width - 4, 709))}
if SHOT_EN:
    en = Image.open(SHOT_EN).convert('RGB')
    en = en.crop((0, 30, en.width, en.height))  # bỏ thanh tiêu đề có chữ HTE
    SHOTS['en'] = (en, (3, 664, en.width - 4, 704))
for lang, (h1, h2) in T.items():
    shot, ROW = SHOTS.get(lang, SHOTS['vi'])
    im = bg(); d = ImageDraw.Draw(im)
    text(d, (W // 2, 88), h1, 68, anchor='mm')
    text(d, (W // 2, 156), h2, 28, 'Inter-Regular.ttf', (185, 205, 215), anchor='mm')
    x, y = (W - shot.width) // 2, 222
    paste_shot(im, shot, x, y)
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([x + ROW[0], y + ROW[1], x + ROW[2], y + ROW[3]], 10, outline=ACC, width=3)
    im.save(f'{OUT}/{lang}_5_one_touch.png')

# Ảnh 6: menu Phím điều khiển. Cắt nội dung app (không lấy thanh tiêu đề), menu nổi dán đè.
T6 = {
    'vi': ('Gán phím cho mọi nút',
           'MC nói F2, Fade out F3, Điệp khúc F4. Bài kế, bài trước, dừng, lặp, trộn bài đều gán được phím riêng.'),
    'en': ('A hotkey for every control',
           'MC duck F2, fade out F3, chorus F4. Next, previous, stop, loop and shuffle can each get their own key.'),
}
def cut6(path, appbox, menubox):
    raw = Image.open(path).convert('RGB')
    return raw.crop(appbox), raw.crop(menubox), menubox[0] - appbox[0], menubox[1] - appbox[1]
S6 = {'vi': cut6(SHOT6, (6, 36, 1246, 816), (1072, 364, 1398, 700))}
if SHOT6_EN:  # ảnh EN 13/12: cửa sổ 1238 rộng, menu Control keys mở
    S6['en'] = cut6(SHOT6_EN, (6, 30, 1244, 808), (1093, 358, 1408, 694))
for lang, (h1, h2) in T6.items():
    app, menu, mx, my = S6.get(lang, S6['vi'])
    im = bg(); d = ImageDraw.Draw(im)
    text(d, (W // 2, 88), h1, 68, anchor='mm')
    text(d, (W // 2, 156), h2, 28, 'Inter-Regular.ttf', (185, 205, 215), anchor='mm')
    total = mx + menu.width
    x, y = (W - total) // 2, 222
    paste_shot(im, app, x, y)
    paste_shot(im, menu, x + mx, y + my)
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([x + mx - 3, y + my - 3, x + mx + menu.width + 2, y + my + menu.height + 2], 10, outline=ACC, width=3)
    im.save(f'{OUT}/{lang}_6_hotkeys_menu.png')
print('ok')
