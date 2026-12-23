#!/usr/bin/env python3
"""prof.py: run build/armprof/armprof.elf (the engine as the E63 runs it) in an ARM emulator and say where the time goes.
   prof.py [-level n] [-frames n] [-from n] [-r3 w] [-tex n] [-keys "f:KEYS ..."] [-data dir]
   Cost model, in E63 cycles (369 MHz): 1 per ARM instruction, and for the float helpers that Symbian calls in
   dfpaeabi.dll the times measured by the phone's own bench (mul-add 242 ns, divide 377 ns). Memory stalls are not
   counted (a random read costs 362 ns on the E63), so the pixel loops come out cheaper than they are."""
import struct, sys, os, bisect, argparse, math
from unicorn import *
from unicorn.arm_const import *

ap = argparse.ArgumentParser()
ap.add_argument('-level', type=int, default=1); ap.add_argument('-frames', type=int, default=60)
ap.add_argument('-from', dest='frm', type=int, default=50); ap.add_argument('-r3', type=int, default=160)
ap.add_argument('-tex', type=int, default=1024); ap.add_argument('-keys', default='10:U')
ap.add_argument('-data', default=os.path.join(os.path.dirname(__file__), '../../data'))
ap.add_argument('-elf', default=os.path.join(os.path.dirname(__file__), '../../build/armprof/armprof.elf'))
ap.add_argument('-top', type=int, default=30)
ap.add_argument('-rand', type=int, default=0, help='random keys from this seed (changed every 6 frames), instead of -keys')
ap.add_argument('-dt', type=int, default=0, help='ms per game step (default 66)')
ap.add_argument('-stack', type=int, default=80, help='stack size in KB, as the phone (EPOCSTACKSIZE); below it nothing is mapped')
a = ap.parse_args()

MHZ = 369.0
COST = {'fmul': 45, 'fadd': 45, 'fsub': 45, 'fdiv': 139, 'fcmpgt': 30, 'fcmplt': 30, 'fcmple': 30, 'fcmpge': 30, 'fcmpeq': 30,
        'i2f': 30, 'f2iz': 30, 'f2uiz': 30, 'uidivmod': 40, 'idivmod': 45, 'dadd': 80, 'dsub': 80, 'dmul': 80, 'i2d': 40,
        'f2d': 30, 'd2uiz': 40, 'dcmplt': 40, 'dcmpgt': 40}

# ---- ELF ----
elf = open(a.elf, 'rb').read()
entry = struct.unpack_from('<I', elf, 24)[0]
phoff, = struct.unpack_from('<I', elf, 28); phnum, = struct.unpack_from('<H', elf, 44)
HEAP1 = 0x6000000; HEAP0 = 0
uc = Uc(UC_ARCH_ARM, UC_MODE_ARM)
# only what the program owns is mapped (no page 0, a stack of the phone's size with nothing below), so a stray
# pointer stops the emulator at the instruction that used it
segs = []
for i in range(phnum):
    t, off, va, pa, fs, ms, fl, al = struct.unpack_from('<8I', elf, phoff + i * 32)
    if t == 1: segs.append((va, off, fs, ms)); HEAP0 = max(HEAP0, (va + ms + 4095) & ~4095)
LO = min(s[0] for s in segs) & ~4095
uc.mem_map(LO, HEAP1 - LO)
for va, off, fs, ms in segs: uc.mem_write(va, elf[off:off + fs])
STK = a.stack * 1024
uc.mem_map(0x6100000 - STK, STK + 0x1000); uc.mem_write(0x6100000 - STK, b'\xa5' * STK)

syms = []
for l in open(a.elf.replace('.elf', '.sym'), encoding='latin1'):
    p = l.rstrip('\n').split(' ', 2)
    if len(p) == 3 and p[1] in 'TtWw': syms.append((int(p[0], 16), p[2]))
syms.sort(); starts = [s[0] for s in syms]
def fn(addr):
    i = bisect.bisect_right(starts, addr) - 1
    return syms[i][1] if i >= 0 else '?'
helpers = {}
for ad, n in syms:
    if n.startswith('__aeabi_') and n[8:] in COST: helpers[ad] = n[8:]

# ---- key script, as pc/run ----
KEYS = {'U': 1, 'D': 2, 'L': 4, 'R': 8, 'F': 16, 'a': 32, 'b': 64, 'c': 128, 'd': 256, 'M': 512, 'B': 1024, 'P': 2048}
script = []
for part in a.keys.split():
    f, _, k = part.partition(':'); m = 0
    for ch in k: m |= KEYS.get(ch, 0)
    script.append((int(f), m))
import random
def keys_at(f):
    if a.rand:
        r = random.Random(a.rand * 100003 + f // 6); k = 0
        for m in (1, 2, 4, 8, 16, 32, 64, 128, 256):
            if r.random() < 0.25: k |= m
        return k
    k = 0
    for at, m in script:
        if f >= at: k = m
    return k

def rd_str(p):
    b = bytes(uc.mem_read(p, 512)); return b[:b.index(0)].decode('latin1')
def f32(x): return struct.unpack('<f', struct.pack('<I', x & 0xffffffff))[0]
def u32f(v):
    try: return struct.unpack('<I', struct.pack('<f', v))[0]
    except OverflowError: return 0x7f800000 if v > 0 else 0xff800000
def f64(lo, hi): return struct.unpack('<d', struct.pack('<II', lo, hi))[0]
def u64d(v): return struct.unpack('<II', struct.pack('<d', v))
def toint(v, lo, hi):
    if v != v: return 0
    return max(lo, min(hi, int(v)))

minsp = [0x6100000]
prof = {'on': False}; restart = [False]
self_ins = {}; flt = {}; fltby = {}; frame_no = [0]; nframes = [0]

def R(r): return uc.reg_read(r)
def helper(name):
    r0, r1, r2, r3 = R(UC_ARM_REG_R0), R(UC_ARM_REG_R1), R(UC_ARM_REG_R2), R(UC_ARM_REG_R3)
    res = None; res2 = None
    if name in ('fmul', 'fadd', 'fsub', 'fdiv'):
        x, y = f32(r0), f32(r1)
        try:
            v = x * y if name == 'fmul' else x + y if name == 'fadd' else x - y if name == 'fsub' else (x / y if y != 0 else (math.copysign(math.inf, x) * math.copysign(1, y) if x != 0 else math.nan))
        except OverflowError: v = math.inf
        res = u32f(v)
    elif name.startswith('fcmp'):
        x, y = f32(r0), f32(r1)
        res = int({'gt': x > y, 'lt': x < y, 'le': x <= y, 'ge': x >= y, 'eq': x == y}[name[4:]])
    elif name == 'i2f': res = u32f(float(struct.unpack('<i', struct.pack('<I', r0))[0]))
    elif name == 'f2iz': res = toint(f32(r0), -2**31, 2**31 - 1) & 0xffffffff
    elif name == 'f2uiz': res = toint(f32(r0), 0, 2**32 - 1)
    elif name == 'uidivmod':
        if r1 == 0: res, res2 = 0, 0
        else: res, res2 = r0 // r1, r0 % r1
    elif name == 'idivmod':
        x = struct.unpack('<i', struct.pack('<I', r0))[0]; y = struct.unpack('<i', struct.pack('<I', r1))[0]
        if y == 0: q = 0
        else: q = abs(x) // abs(y) * (1 if (x < 0) == (y < 0) else -1)
        res, res2 = q & 0xffffffff, (x - q * y) & 0xffffffff
    elif name in ('dadd', 'dsub', 'dmul'):
        x, y = f64(r0, r1), f64(r2, r3); v = x + y if name == 'dadd' else x - y if name == 'dsub' else x * y
        res, res2 = u64d(v)
    elif name == 'i2d': res, res2 = u64d(float(struct.unpack('<i', struct.pack('<I', r0))[0]))
    elif name == 'f2d': res, res2 = u64d(f32(r0))
    elif name == 'd2uiz': res = toint(f64(r0, r1), 0, 2**32 - 1)
    elif name in ('dcmplt', 'dcmpgt'):
        x, y = f64(r0, r1), f64(r2, r3); res = int(x < y if name == 'dcmplt' else x > y)
    uc.reg_write(UC_ARM_REG_R0, res)
    if res2 is not None: uc.reg_write(UC_ARM_REG_R1, res2)
    lr = R(UC_ARM_REG_LR)
    if prof['on']:
        c = fn(lr - 4)
        flt[name] = flt.get(name, 0) + 1
        fltby[c] = fltby.get(c, 0) + COST[name]
    uc.reg_write(UC_ARM_REG_PC, lr)

def on_code(uc_, addr, size, ud):
    n = helpers.get(addr)
    if n: helper(n)
for ad in helpers: uc.hook_add(UC_HOOK_CODE, on_code, begin=ad, end=ad)

def on_block(uc_, addr, size, ud):
    if not prof['on']: return
    c = fn(addr); self_ins[c] = self_ins.get(c, 0) + (size >> 2)
blockhook = [None]

def on_svc(uc_, intno, ud):
    n = R(UC_ARM_REG_R7); r0, r1 = R(UC_ARM_REG_R0), R(UC_ARM_REG_R1); ret = 0
    if n == 1: print(rd_str(r0))
    elif n == 2:
        p = os.path.join(a.data, rd_str(r0)); ret = os.path.getsize(p) if os.path.exists(p) else -1
    elif n == 3: uc.mem_write(r1, open(os.path.join(a.data, rd_str(r0)), 'rb').read())
    elif n == 4:
        frame_no[0] = r0
        on = a.frm <= r0 < a.frames
        if on: nframes[0] += 1
        if on != prof['on']: restart[0] = True
        prof['on'] = on
        if r0 % 100 == 0:
            m = bytes(uc.mem_read(0x6100000 - STK, STK)); i = 0
            while i < STK and m[i] == 0xA5: i += 1
            print('frame', r0, 'stack used %d bytes' % (STK - i), file=sys.stderr)
    elif n == 5: uc.emu_stop(); return
    elif n == 6: ret = keys_at(r0)
    elif n == 7: ret = [a.level, a.frames, a.r3, a.tex, HEAP0, HEAP1, a.dt][r0]
    uc.reg_write(UC_ARM_REG_R0, ret & 0xffffffff)
    if restart[0]: uc.emu_stop()
uc.hook_add(UC_HOOK_INTR, on_svc)
uc.reg_write(UC_ARM_REG_SP, 0x6100000)
pc = entry; done = [False]
def on_exit(): done[0] = True
while True:
    restart[0] = False
    try: uc.emu_start(pc, 0xffffffff)
    except UcError as e:
        pc = R(UC_ARM_REG_PC); sp = R(UC_ARM_REG_SP)
        print("emulator stopped at frame %d:" % frame_no[0], e, "pc %x (%s) lr %x (%s) sp %x" % (pc, fn(pc), R(UC_ARM_REG_LR), fn(R(UC_ARM_REG_LR)), sp))
        print(' '.join('r%d %x' % (i, R(UC_ARM_REG_R0 + i)) for i in range(13)))
        print('stack, code addresses:')
        try:
            top = 0x6100000; p = max(sp, top - STK)
            for q in range(p, top, 4):
                v, = struct.unpack('<I', uc.mem_read(q, 4))
                if LO <= v < HEAP0 and fn(v) != '?' and v < segs[0][0] + segs[0][3]: print('  %x %x %s' % (q, v, fn(v)))
        except UcError: pass
        sys.exit(1)
    if not restart[0]: break
    pc = R(UC_ARM_REG_PC)
    if blockhook[0] is not None: uc.hook_del(blockhook[0]); blockhook[0] = None
    if prof["on"]: blockhook[0] = uc.hook_add(UC_HOOK_BLOCK, on_block)
    uc.ctl_flush_tb()
nf = max(1, nframes[0])
tot = {}
for k, v in self_ins.items(): tot[k] = tot.get(k, 0) + v
for k, v in fltby.items(): tot[k] = tot.get(k, 0) + v
allc = sum(tot.values())
print('\n%d frames profiled (level %d, 3D %dx%d, textures max %d): %.1f M cycles per frame = %.1f ms on the E63 (memory stalls not counted)' % (nf, a.level, a.r3, a.r3 * 3 // 4, a.tex, allc / nf / 1e6, allc / nf / MHZ / 1000))
print('float helpers: %.1f ms per frame' % (sum(fltby.values()) / nf / MHZ / 1000))
print('%8s %8s %8s  %s' % ('ms', 'ins ms', 'float ms', 'function'))
for k in sorted(tot, key=lambda k: -tot[k])[:a.top]:
    print('%8.2f %8.2f %8.2f  %s' % (tot[k] / nf / MHZ / 1000, self_ins.get(k, 0) / nf / MHZ / 1000, fltby.get(k, 0) / nf / MHZ / 1000, k[:110]))
print('helper calls per frame:', ', '.join('%s %d' % (k, v // nf) for k, v in sorted(flt.items(), key=lambda x: -x[1])))
