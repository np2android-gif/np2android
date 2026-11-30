# mkfd.py OUT.hdm FILE [FILE ...] : make a raw PC-98 2HD (1.25 MB, 1024-byte sectors, FAT12) image holding the files
import sys, os, struct, time
SEC = 1024; TOTAL = 1232; FATS = 2; FATSEC = 2; ROOT = 192; RES = 1
img = bytearray(SEC * TOTAL)
bs = bytearray(SEC)
bs[0:3] = b'\xeb\x3c\x90'
bs[3:11] = b'Q19FD   '
struct.pack_into('<HBHBHHBHHHI', bs, 11, SEC, 1, RES, FATS, ROOT, TOTAL, 0xFE, FATSEC, 8, 2, 0)
img[0:SEC] = bs
rootsec = RES + FATS * FATSEC
datasec = rootsec + ROOT * 32 // SEC
fat = bytearray(FATSEC * SEC)
def setfat(n, v):
    o = n * 3 // 2
    if n & 1:
        fat[o] = (fat[o] & 0x0F) | ((v << 4) & 0xF0); fat[o + 1] = (v >> 4) & 0xFF
    else:
        fat[o] = v & 0xFF; fat[o + 1] = (fat[o + 1] & 0xF0) | ((v >> 8) & 0x0F)
setfat(0, 0xFFE); setfat(1, 0xFFF)
clus = 2
t = time.localtime()
dtime = (t.tm_hour << 11) | (t.tm_min << 5) | (t.tm_sec // 2)
ddate = ((t.tm_year - 1980) << 9) | (t.tm_mon << 5) | t.tm_mday
for i, path in enumerate(sys.argv[2:]):
    data = open(path, 'rb').read()
    n = max(1, (len(data) + SEC - 1) // SEC)
    first = clus
    for k in range(n):
        setfat(clus, clus + 1 if k < n - 1 else 0xFFF)
        o = (datasec + clus - 2) * SEC
        img[o:o + SEC] = data[k * SEC:(k + 1) * SEC].ljust(SEC, b'\0')
        clus += 1
    name, ext = os.path.splitext(os.path.basename(path).upper())
    ent = (name.ljust(8)[:8] + ext[1:].ljust(3)[:3]).encode('ascii')
    ent += bytes([0x20]) + bytes(10) + struct.pack('<HHHI', dtime, ddate, first, len(data))
    o = rootsec * SEC + i * 32
    img[o:o + 32] = ent
for f in range(FATS):
    o = (RES + f * FATSEC) * SEC
    img[o:o + len(fat)] = fat
open(sys.argv[1], 'wb').write(img)
print('ok', sys.argv[1], clus - 2, 'clusters')
