# SPDX-License-Identifier: MIT
"""usage: emu.py ROM.bin FIRMWARE.bin [INSTRUCTIONS]  - runs a firmware with the boot ROM in an emulator and prints every access to hardware registers, up to the first wait"""
import struct, sys
from unicorn import *
from unicorn.arm_const import *
rom, fw = open(sys.argv[1], 'rb').read(), open(sys.argv[2], 'rb').read(); limit = int(sys.argv[3]) if len(sys.argv) > 3 else 3000000
u = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
u.mem_map(0, 0x10000); u.mem_write(0, rom[:0x10000]); u.mem_map(0x200000, 0x60000); u.mem_write(0x200000, fw); u.mem_map(0x60000000, 0x40000); u.mem_map(0x50000000, 0x400000); u.mem_map(0xc0000000, 0x100000)
state = {0x8001 << 16 | 0x10: 0x03440411, 0x80040018: 0x40001, 0x80040028: 0x3ff, 0x8004001c: 0x20080, 0x80060010: 0, 0x80010050: 0}; n = 0; last = None; rep = 0; out = []
def rd(uc, off, size, base):
    global last, rep
    a = base + off; pc = uc.reg_read(UC_ARM_REG_PC)
    if a == 0x80040008: v = (rd.t // 40) & 0xffffffff; rd.t += 1; return v
    if a == 0x8004000c: return 0
    if a == 0x80060030: return 0xffffffff
    if a == 0x80060000: return state.get(a, 0) & ~0x7f
    if 0x80060014 <= a < 0x80060030: rd.p += 400; return rd.p & 0xffffffff
    v = state.get(a & ~3, 0)
    if a == 0x80040030: v = 0x3ff
    if a == 0x8004002c and v & 0x18: v &= ~0x18; state[a] = v
    if a == 0xa0020004: v = 1
    if a == 0xe000e200: v = 0xffffffff
    if a == 0x4057002c: v = 0xffff
    k = ('r', a, v, pc)
    if k != last: print(f'r {a:08x} {v:08x}  pc {pc:x}')
    last = k; return v
rd.t = 0; rd.p = 0
def wr(uc, off, size, val, base):
    global last
    a = base + off; pc = uc.reg_read(UC_ARM_REG_PC); state[a & ~3] = val; last = None; print(f'W {a:08x} {val:08x}  pc {pc:x}' + ('  ROM' if pc < 0x10000 else ''))
for b, s in ((0x40000000, 0x1000000), (0x80000000, 0x1000000), (0xa0000000, 0x1000000), (0xe0000000, 0x1000000)): u.mmio_map(b, s, rd, b, wr, b)
sp = struct.unpack_from('<I', rom, 0)[0]; u.reg_write(UC_ARM_REG_SP, sp if 0x60000000 <= sp <= 0x60040000 else 0x60020000)
def intr(uc, no, d): print('exception', no, 'at', hex(uc.reg_read(UC_ARM_REG_PC))); uc.emu_stop()
u.hook_add(UC_HOOK_INTR, intr)
try: u.emu_start(0x200000 | 1, 0xffffffff, count=limit)
except UcError as e: print('stopped:', e, 'pc', hex(u.reg_read(UC_ARM_REG_PC)), 'lr', hex(u.reg_read(UC_ARM_REG_LR)))
print('pc', hex(u.reg_read(UC_ARM_REG_PC)))
