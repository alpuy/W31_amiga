"""mkpaper.py DIR - the wallpapers: our own pictures, as 16-colour .BMP files"""
import struct, sys, math, os
VGA = [0,0x800000,0x8000,0x808000,0x80,0x800080,0x8080,0xC0C0C0,0x808080,0xFF0000,0xFF00,0xFFFF00,0xFF,0xFF00FF,0xFFFF,0xFFFFFF]
rgb = [(v>>16, v>>8&255, v&255) for v in VGA]
BAYER = [[0,8,2,10],[12,4,14,6],[3,11,1,9],[15,7,13,5]]
def near(c): return min(range(16), key=lambda i: sum((a-b)**2 for a, b in zip(rgb[i], c)))
memo = {}
def dith(x, y, c):
    t = (BAYER[y & 3][x & 3] / 15 - .5) * 110
    k = tuple(max(0, min(255, int(v + t))) >> 2 << 2 for v in c)
    if k not in memo: memo[k] = near(k)
    return memo[k]
def save(n, w, h, f):
    row = (w * 4 + 31) // 32 * 4; b = bytearray()
    for y in range(h - 1, -1, -1):
        l = [f(x, y) for x in range(w)] + [0]
        b += bytes(l[i] << 4 | l[i+1] for i in range(0, w, 2)).ljust(row, b'\0')
    pal = b''.join(bytes((c[2], c[1], c[0], 0)) for c in rgb)
    open(os.path.join(sys.argv[1], n), 'wb').write(b'BM' + struct.pack('<IHHI', 118 + len(b), 0, 0, 118) +
        struct.pack('<IiiHHIIiiII', 40, w, h, 1, 4, 0, len(b), 0, 0, 16, 0) + pal + b)
def bricks(x, y):
    r = y // 8; x = (x + (r & 1) * 16) % 32; y %= 8
    return 8 if y == 7 or x == 31 else 9 if y == 0 or x == 0 else 1
def weave(x, y):
    a = (x // 8 + y // 8) & 1; p = (y if a else x) % 8
    return 7 if p == 0 else 0 if p == 7 else 6 if p < 4 else 4
def blocks(x, y):
    x %= 32; y %= 32
    return 15 if x == 0 or y == 0 else 8 if x == 31 or y == 31 else 7 if (x + y) & 1 else 8 if 8 <= x < 24 and 8 <= y < 24 else 7
def hills(x, y):
    W, H = 640, 480
    if y > 380 + 30 * math.sin(x / 90) + 12 * math.sin(x / 37 + 1): return dith(x, y, (0, 70 + (y - 380) * .4, 40))
    if y > 330 + 40 * math.sin(x / 140 + 2) + 14 * math.sin(x / 51): return dith(x, y, (40, 60, 90))
    d = math.hypot(x - 440, y - 270)
    if d < 58: return dith(x, y, (255, 235 - (y - 212) * .9, 60))
    t = y / 350; g = max(0, 1 - d / 330) ** 2 * 90
    return dith(x, y, (40 + 200 * t + g, 20 + 90 * t * t + g, 110 + 20 * t - g * .3))
save('BRICKS.BMP', 32, 16, bricks); save('WEAVE.BMP', 16, 16, weave); save('BLOCKS.BMP', 32, 32, blocks); save('SUNSET.BMP', 640, 480, hills)
