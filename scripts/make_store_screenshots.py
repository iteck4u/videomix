from PIL import Image, ImageDraw, ImageFont, ImageFilter
import sys, os
F='/home/claude/videomix/resources/fonts/'
U='/mnt/user-data/uploads/'
OUT=sys.argv[1]; os.makedirs(OUT, exist_ok=True)
W,H=1920,1080
ACC=(79,209,217)
def bg():
    im=Image.new('RGB',(W,H))
    d=ImageDraw.Draw(im)
    for y in range(H):
        t=y/H
        c=tuple(int(a+(b-a)*t) for a,b in zip((16,28,40),(7,10,14)))
        d.line([(0,y),(W,y)],fill=c)
    glow=Image.new('L',(W,H),0); g=ImageDraw.Draw(glow)
    g.ellipse([W*0.55,-H*0.4,W*1.3,H*0.55],fill=90)
    glow=glow.filter(ImageFilter.GaussianBlur(160))
    tint=Image.new('RGB',(W,H),(20,90,100))
    im=Image.composite(tint,im,glow)
    return im
def paste_shot(im, shot, x, y):
    sh=Image.new('RGBA',(shot.width+80,shot.height+80),(0,0,0,0))
    ImageDraw.Draw(sh).rounded_rectangle([40,48,shot.width+40,shot.height+48],14,fill=(0,0,0,170))
    sh=sh.filter(ImageFilter.GaussianBlur(18))
    im.paste(sh,(x-40,y-40),sh)
    mask=Image.new('L',shot.size,0); ImageDraw.Draw(mask).rounded_rectangle([0,0,shot.width-1,shot.height-1],10,fill=255)
    im.paste(shot.convert('RGB'),(x,y),mask)
    ImageDraw.Draw(im).rounded_rectangle([x-1,y-1,x+shot.width,y+shot.height],11,outline=(60,80,95),width=1)
def text(d, xy, s, size, font='Inter-ExtraBold.ttf', fill=(255,255,255), anchor='la'):
    d.text(xy, s, font=ImageFont.truetype(F+font,size), fill=fill, anchor=anchor)
def wrap(d,s,size,font,maxw):
    f=ImageFont.truetype(F+font,size); lines=[]; cur=''
    for w in s.split():
        t=(cur+' '+w).strip()
        if d.textlength(t,font=f)<=maxw: cur=t
        else: lines.append(cur); cur=w
    lines.append(cur); return lines

s1=Image.open(U+'1aef6c5b-Screenshot_2026-12-12_231349.png').convert('RGB').crop((0,5,1236,785))
s3=Image.open(U+'ec561be7-image.png').convert('RGB')
s4=Image.open(U+'2f1f4281-image.png').convert('RGB')
TOP4=next(y for y in range(20) if sum(s4.getpixel((300,y)))<200)
s4=s4.crop((0,TOP4,s4.width,s4.height))
s2=Image.open(U+'c1ade61d-Screenshot_2026-12-12_231556.png').convert('RGB').crop((0,0,616,695))

T={
 'en':[('One key, the right song','Give every track its own hotkey. Waveform, countdown and VU meters show what is left.'),
       ('Name every track for your show','Rename tracks, watch a live spectrum with peak hold, and see the time left at a glance.'),
       ('Every setting, right on the card','Hotkey, fade, trim, and loop or stop at the end are shown on each track while the music plays.'),
       ('Set each track once','Trim start and end, fade in and out, and its own volume. It plays the same way every time.',
        ['Drag to set in and out points','Fade in / fade out per track','Per-track volume','Next, loop or stop at the end'])],
 'vi':[('Một phím, đúng bài','Mỗi bài một phím tắt riêng. Sóng âm, đếm ngược và đồng hồ VU cho biết còn bao lâu.'),
       ('Đặt tên bài theo chương trình','Đổi tên hiển thị từng bài, xem phổ tần có giữ đỉnh và thời gian còn lại trong một cái nhìn.'),
       ('Mọi thiết lập hiện ngay trên thẻ bài','Phím tắt, fade, cắt đoạn, lặp hay dừng khi hết bài đều thấy trên từng bài khi đang phát.'),
       ('Chỉnh mỗi bài một lần','Cắt đầu, cắt cuối, fade vào, fade ra, âm lượng riêng. Lần nào cũng phát đúng như vậy.',
        ['Kéo để đặt điểm đầu, điểm cuối','Fade vào, fade ra từng bài','Âm lượng riêng từng bài','Hết bài: sang bài kế, lặp hoặc dừng'])],
}
for lang,(a,c,e,b) in T.items():
    # Ảnh 1: chữ trên, ảnh dưới (giữ nguyên cỡ 1:1)
    im=bg(); d=ImageDraw.Draw(im)
    text(d,(W//2,92),a[0],72,anchor='mm')
    text(d,(W//2,162),a[1],30,'Inter-Regular.ttf',(185,205,215),anchor='mm')
    x=(W-s1.width)//2; y=232
    paste_shot(im,s1,x,y)
    im.save(f'{OUT}/{lang}_1_hotkeys.png')
    im=bg(); d=ImageDraw.Draw(im)
    text(d,(W//2,78),c[0],64,anchor='mm')
    text(d,(W//2,140),c[1],28,'Inter-Regular.ttf',(185,205,215),anchor='mm')
    paste_shot(im,s3,(W-s3.width)//2,198)
    im.save(f'{OUT}/{lang}_3_spectrum_rename.png')
    im=bg(); d=ImageDraw.Draw(im)
    text(d,(W//2,88),e[0],68,anchor='mm')
    text(d,(W//2,156),e[1],28,'Inter-Regular.ttf',(185,205,215),anchor='mm')
    paste_shot(im,s4,(W-s4.width)//2,222)
    im.save(f'{OUT}/{lang}_4_cards.png')
    # Ảnh 2: chữ trái, ảnh phải (1:1)
    im=bg(); d=ImageDraw.Draw(im)
    lx=150; y0=250
    text(d,(lx,y0),b[0],76)
    yy=y0+120
    for ln in wrap(d,b[1],32,'Inter-Regular.ttf',720):
        text(d,(lx,yy),ln,32,'Inter-Regular.ttf',(185,205,215)); yy+=46
    yy+=40
    for item in b[2]:
        d.ellipse([lx,yy+10,lx+16,yy+26],fill=ACC)
        text(d,(lx+36,yy),item,32,'Inter-SemiBold.ttf'); yy+=60
    x=W-150-s2.width; y=(H-s2.height)//2
    paste_shot(im,s2,x,y)
    im.save(f'{OUT}/{lang}_2_trim_fade.png')
print('ok')
