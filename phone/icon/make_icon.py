"""阿三信息 应用图标生成器（Pillow 直绘，分层输出 HarmonyOS 图标素材）

输出：
  build/app_icon_1024.png     合成整图（RGB）
  build/background_1024.png   背景层（RGB）
  build/foreground_1024.png   前景层（RGBA，透明底，内容在安全圆内）
  build/startIcon_216.png     启动图标（RGB）
  build/preview_sheet.png     多尺寸观感检查图（明暗底对照）
"""
import os
from PIL import Image, ImageDraw, ImageFilter

S = 1024
BUILD = os.path.join(os.path.dirname(os.path.abspath(__file__)), "build")
os.makedirs(BUILD, exist_ok=True)

# ---------- 背景层：深海军蓝到品牌蓝的竖向渐变 + 左上柔光 ----------
TOP = (16, 37, 77, 255)
BOTTOM = (47, 111, 237, 255)

bg = Image.new("RGB", (S, S), BOTTOM[:3])
d = ImageDraw.Draw(bg)
for y in range(S):
    t = y / (S - 1)
    # 轻微缓入，让上方深色区更厚
    tt = t ** 0.85
    c = tuple(round(TOP[i] + (BOTTOM[i] - TOP[i]) * tt) for i in range(3))
    d.line([(0, y), (S, y)], fill=c)

# 左上柔光
glow = Image.new("L", (S, S), 0)
gd = ImageDraw.Draw(glow)
gd.ellipse([-260, -300, 640, 520], fill=70)
glow = glow.filter(ImageFilter.GaussianBlur(140))
light = Image.new("RGB", (S, S), (120, 170, 255))
bg = Image.composite(light, bg, glow.point(lambda v: int(v * 0.9)))

# 底部压暗一点，避免下半部发飘
shade = Image.new("L", (S, S), 0)
sd = ImageDraw.Draw(shade)
sd.rectangle([0, 700, S, S], fill=40)
shade = shade.filter(ImageFilter.GaussianBlur(120))
bg = Image.composite(Image.new("RGB", (S, S), (8, 18, 40)), bg, shade.point(lambda v: int(v * 0.7)))
bg.save(os.path.join(BUILD, "background_1024.png"))

# ---------- 前景层：两张白色卡片 + 双向箭头 ----------
fg = Image.new("RGBA", (S, S), (0, 0, 0, 0))
f = ImageDraw.Draw(fg)

WHITE = (255, 255, 255, 255)
BLUE = (47, 111, 237, 255)
AMBER = (255, 196, 75, 255)

CARD_W, CARD_H, CARD_R = 260, 340, 38
LEFT_CX, RIGHT_CX, CY = 318, 706, 528


def card(cx, cy):
    box = [cx - CARD_W // 2, cy - CARD_H // 2, cx + CARD_W // 2, cy + CARD_H // 2]
    shadow = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    sh = ImageDraw.Draw(shadow)
    sh.rounded_rectangle([box[0] + 2, box[1] + 12, box[2] + 2, box[3] + 12], CARD_R, fill=(3, 10, 26, 80))
    return shadow, box


for cx in (LEFT_CX, RIGHT_CX):
    shadow, box = card(cx, CY)
    fg = Image.alpha_composite(fg, shadow.filter(ImageFilter.GaussianBlur(14)))
    f = ImageDraw.Draw(fg)
    f.rounded_rectangle(box, CARD_R, fill=WHITE)

# 卡片内的文字行：细窄的浅蓝横条，近看是“资料”，远看只是一点纹理
LINE = (176, 203, 246, 255)
rows = [(160, 18), (178, 18), (140, 18)]
for cx in (LEFT_CX, RIGHT_CX):
    y = CY - 122
    for i, (w, hgt) in enumerate(rows):
        x0 = cx - CARD_W // 2 + 38
        f.rounded_rectangle([x0, y, x0 + w, y + hgt], hgt // 2, fill=LINE)
        y += 48

# 双向箭头：横跨两张卡片之间，指向左右
ay = CY
shaft = [LEFT_CX + CARD_W // 2 + 8, ay - 14, RIGHT_CX - CARD_W // 2 - 8, ay + 14]
f.rounded_rectangle(shaft, 14, fill=AMBER)
head_len, head_half = 34, 38
tip_x = shaft[0] - head_len
f.polygon([(tip_x, ay), (shaft[0] + 4, ay - head_half), (shaft[0] + 4, ay + head_half)], fill=AMBER)
tip_x = shaft[2] + head_len
f.polygon([(tip_x, ay), (shaft[2] - 4, ay - head_half), (shaft[2] - 4, ay + head_half)], fill=AMBER)

# 双向箭头：横跨两张卡片之间，指向左右
ay = CY
shaft = [LEFT_CX + CARD_W // 2 + 6, ay - 13, RIGHT_CX - CARD_W // 2 - 6, ay + 13]
f.rounded_rectangle(shaft, 13, fill=AMBER)
head_len, head_half = 30, 34
# 左箭头尖
tip_x = shaft[0] - head_len
f.polygon([(tip_x, ay), (shaft[0] + 2, ay - head_half), (shaft[0] + 2, ay + head_half)], fill=AMBER)
# 右箭头尖
tip_x = shaft[2] + head_len
f.polygon([(tip_x, ay), (shaft[2] - 2, ay - head_half), (shaft[2] - 2, ay + head_half)], fill=AMBER)

fg.save(os.path.join(BUILD, "foreground_1024.png"))

# ---------- 合成整图 ----------
app_icon = Image.alpha_composite(bg.convert("RGBA"), fg).convert("RGB")
app_icon.save(os.path.join(BUILD, "app_icon_1024.png"))

start = app_icon.resize((216, 216), Image.LANCZOS)
start.save(os.path.join(BUILD, "startIcon_216.png"))

# ---------- 多尺寸观感检查 ----------
sizes = [256, 128, 64, 48]
pad = 28
cell_w = max(sizes) + pad
sheet_w = cell_w * len(sizes) + pad
sheet = Image.new("RGB", (sheet_w, cell_w * 2 + pad), (238, 240, 245))
for row, back in enumerate([(255, 255, 255), (14, 17, 22)]):
    strip = Image.new("RGB", (sheet_w, cell_w), back)
    y0 = pad // 2 + row * cell_w
    sheet.paste(strip, (0, y0))
    x = pad
    for sz in sizes:
        im = app_icon.resize((sz, sz), Image.LANCZOS)
        # 双圆角预览，模拟系统裁切
        m = Image.new("L", (sz, sz), 0)
        ImageDraw.Draw(m).rounded_rectangle([0, 0, sz - 1, sz - 1], int(sz * 0.22), fill=255)
        cell = Image.new("RGB", (sz, sz), back)
        tmp = Image.new("RGB", (sz, sz), back)
        tmp.paste(im, (0, 0))
        cell.paste(tmp, (0, 0), m)
        sheet.paste(cell, (x, y0 + (cell_w - sz) // 2))
        x += cell_w
sheet.save(os.path.join(BUILD, "preview_sheet.png"))

print("ok", os.listdir(BUILD))
