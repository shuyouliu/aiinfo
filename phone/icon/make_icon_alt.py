"""阿三信息 图标 B 方案：以「阿」字为主标，下方一条琥珀色双向箭头作同步语义"""
import os
from PIL import Image, ImageDraw, ImageFont

S = 1024
HERE = os.path.dirname(os.path.abspath(__file__))
BUILD = os.path.join(HERE, "build")

bg = Image.open(os.path.join(BUILD, "background_1024.png")).convert("RGBA")

fg = Image.new("RGBA", (S, S), (0, 0, 0, 0))
f = ImageDraw.Draw(fg)

FONT = r"C:\Windows\Fonts\msyhbd.ttc"
font = ImageFont.truetype(FONT, 520)

glyph = "阿"
bbox = f.textbbox((0, 0), glyph, font=font)
gw, gh = bbox[2] - bbox[0], bbox[3] - bbox[1]
tx = (S - gw) // 2 - bbox[0]
ty = (S - gh) // 2 - bbox[1] - 30

# 极轻的投影，避免在深色顶部发飘
shadow = Image.new("RGBA", (S, S), (0, 0, 0, 0))
ImageDraw.Draw(shadow).text((tx + 4, ty + 12), glyph, font=font, fill=(3, 10, 26, 70))
from PIL import ImageFilter
fg = Image.alpha_composite(fg, shadow.filter(ImageFilter.GaussianBlur(16)))
f = ImageDraw.Draw(fg)

f.text((tx, ty), glyph, font=font, fill=(255, 255, 255, 255))

# 同步箭头：短而粗，压在字标下方作下划线
AMBER = (255, 196, 75, 255)
AY = ty + gh + 96
x0, x1 = 396, 628
shaft = [x0, AY - 11, x1, AY + 11]
f.rounded_rectangle(shaft, 11, fill=AMBER)
head_len, head_half = 26, 30
f.polygon([(x0 - head_len, AY), (x0 + 4, AY - head_half), (x0 + 4, AY + head_half)], fill=AMBER)
f.polygon([(x1 + head_len, AY), (x1 - 4, AY - head_half), (x1 - 4, AY + head_half)], fill=AMBER)

fg.save(os.path.join(BUILD, "alt_foreground_1024.png"))
alt = Image.alpha_composite(bg, fg).convert("RGB")
alt.save(os.path.join(BUILD, "alt_app_icon_1024.png"))

# 对照图：A 与 B 各 4 个尺寸
a = Image.open(os.path.join(BUILD, "app_icon_1024.png")).convert("RGB")
sizes = [256, 96, 48]
pad = 26
cell = 256 + pad
sheet_w = cell * len(sizes)
sheet = Image.new("RGB", (sheet_w, cell * 2 + pad * 2), (255, 255, 255))
for row, img in enumerate([a, alt]):
    y = pad + row * cell
    strip = Image.new("RGB", (sheet_w, cell), (255, 255, 255))
    sheet.paste(strip, (0, y))
    x = pad
    for sz in sizes:
        im = img.resize((sz, sz), Image.LANCZOS)
        sheet.paste(im, (x, y + (cell - pad - sz) // 2))
        x += cell
sheet.save(os.path.join(BUILD, "compare_sheet.png"))
print("ok")
