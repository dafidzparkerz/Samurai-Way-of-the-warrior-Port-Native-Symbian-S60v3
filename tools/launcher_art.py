# Backgrounds of the phone launcher, made from the game's own menu picture (your copy of the game):
#   python3 tools/launcher_art.py     -> data/ui0.bin (main page), data/ui1.bin (key page), data/menu_bg.bin (beside the game's menu); 320 x 240 RGB565, little endian
# Needs work/tex/sharedassets0_2_menu01.png, written by tools/textures.py.
import os, sys
from PIL import Image, ImageFilter, ImageEnhance
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
src = Image.open(os.path.join(R, 'work/tex/sharedassets0_2_menu01.png')).convert('RGB')
page = src.crop((0, 0, 330, 490))                       # the portrait title page of the atlas

def rgb565(im, name):
    px = im.load(); out = bytearray()
    for y in range(240):
        for x in range(320):
            r, g, b = px[x, y][:3]; v = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3); out += bytes((v & 255, v >> 8))
    open(os.path.join(R, 'data', name), 'wb').write(out)

def dark_back(k, tint):
    # the fighters zoomed to the whole screen, blurred and darkened: a quiet ground for text
    z = page.crop((0, 150, 330, 150 + 330 * 3 // 4)).resize((320, 240), Image.LANCZOS)
    z = z.filter(ImageFilter.GaussianBlur(5)); z = ImageEnhance.Brightness(z).enhance(k)
    return Image.blend(z, Image.new('RGB', z.size, tint), 0.35)

# main page: the title picture on the left, a dark panel on the right for the menu
im = dark_back(0.30, (40, 6, 6))
art = page.resize((int(330 * 240 / 490 + 0.5), 240), Image.LANCZOS).crop((6, 0, 156, 240))
im.paste(art, (0, 0))
px = im.load(); dp = dark_back(0.30, (40, 6, 6)).load()
for x in range(118, 158):                               # soft edge between picture and panel
    t = (x - 118) / 40.0
    for y in range(240):
        a = art.getpixel((x, y)) if x < 150 else dp[x, y]; b = dp[x, y]
        px[x, y] = tuple(int(a[i] * (1 - t) + b[i] * t) for i in range(3))
for y in range(240):                                    # thin gold rule at the panel's left side
    px[158, y] = (150, 110, 50) if 30 <= y <= 222 else px[158, y]
rgb565(im, 'ui0.bin')
# key page: the whole screen quiet
rgb565(dark_back(0.22, (30, 4, 4)), 'ui1.bin')
# beside the menu page in the game: the title picture filling the screen, blurred, darker towards the page
z = page.resize((320, int(490 * 320 / 330)), Image.LANCZOS)
z = z.crop((0, 60, 320, 300)).filter(ImageFilter.GaussianBlur(4))
z = ImageEnhance.Brightness(z).enhance(0.62)
zp = z.load()
for x in range(320):
    d = abs(x - 159.5) - 80                              # distance from the page edge (page 160 wide in the middle)
    k = 1.0 if d > 40 else 0.45 + 0.55 * max(d, 0) / 40.0
    for y in range(240):
        r, g, b = zp[x, y]; zp[x, y] = (int(r * k), int(g * k), int(b * k))
rgb565(z, 'menu_bg.bin')
z.save(os.path.join(R, 'work', 'menu_bg_preview.png'))
im.save(os.path.join(R, 'work', 'launcher_preview.png'))
print('data/ui0.bin data/ui1.bin data/menu_bg.bin written')
