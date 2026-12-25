# SPDX-License-Identifier: MIT
"""usage: build.py ORIGINAL.bin OUT.bin [BLOCK...]  - adds the recorder; BLOCK: upper 16 bits of the addresses to record, hex"""
import glob, os, struct, subprocess, sys
here = os.path.dirname(os.path.abspath(__file__)); fw = bytearray(open(sys.argv[1], 'rb').read())
blocks = {int(x, 16) for x in sys.argv[3:]} if sys.argv[3:] else {0x4057, 0x8000, 0x8001, 0xa000, 0xa001, 0xa002, 0xa003, 0xa005}
B = glob.glob((os.environ.get('NDK') or '/opt/android-ndk') + '/toolchains/llvm/prebuilt/*/bin')[0]; AT = 0x22f400
h1, h2 = struct.unpack_from('<HH', fw); S = h1 >> 10 & 1; i1 = 1 - ((h2 >> 13 & 1) ^ S); i2 = 1 - ((h2 >> 11 & 1) ^ S)
entry = 0x200004 + (S << 24 | i1 << 23 | i2 << 22 | (h1 & 0x3ff) << 12 | (h2 & 0x7ff) << 1) - (S << 25)
C = [f'{B}/clang', '--target=thumbv6m-none-eabi', '-mcpu=cortex-m0plus', '-Os', '-ffreestanding', '-fno-builtin', '-fno-delete-null-pointer-checks', f'-DORIGINAL={entry | 1:#x}'] + ([f'-DSNAPSHOT={os.environ["SNAPSHOT"]}'] if os.environ.get('SNAPSHOT') else []) + [f'-D{k}={os.environ[k]}' for k in ('SNAPADDR', 'SNAPSTORE', 'SNAPFROM', 'CHANMEM', 'SNAPNORADIO', 'ONLY', 'ONLYEND') if os.environ.get(k)]; o = here + '/../out/tracer'
ld = o + '.ld'; open(ld, 'w').write('SECTIONS { . = %#x; .text : { *(.start) *(.text*) *(.rodata*) } .data : { *(.data*) } .bss : { *(.vec) *(.bss*) *(COMMON) } /DISCARD/ : { *(.ARM.*) *(.comment) *(.note*) } }' % AT)
for s in ('entry.S', 'tracer.c'): subprocess.run(C + ['-c', f'{here}/{s}', '-o', f'{o}-{s}.o'], check=True)
subprocess.run([f'{B}/ld.lld', '-T', ld, f'{o}-entry.S.o', f'{o}-tracer.c.o', '-o', o + '.elf'], check=True); subprocess.run([f'{B}/llvm-objcopy', '-O', 'binary', o + '.elf', o + '.bin'], check=True)
# parts that hand addresses to other hardware, where the added 1 does harm: EXCLUDE=203a00-20ae00,...
skip = [tuple(int(x, 16) for x in r.split('-')) for r in os.environ.get('EXCLUDE', '203600-204000,208000-20b200').split(',') if r]
pools = set()
for a in range(0x204, len(fw) - 1, 2):
    h = struct.unpack_from('<H', fw, a)[0]
    if h >> 11 == 9:
        p = (a + 4 & ~3) + 4 * (h & 255)
        if p + 4 <= len(fw):
            v = struct.unpack_from('<I', fw, p)[0]
            if v >> 16 in blocks and v & 3 == 0 and not any(lo <= 0x200000 + p < hi for lo, hi in skip): pools.add(p)
for p in pools: struct.pack_into('<I', fw, p, struct.unpack_from('<I', fw, p)[0] | 1)
off = AT - 0x200004; struct.pack_into('<HH', fw, 0, 0xf000 | off >> 12 & 0x3ff, 0xf800 | off >> 1 & 0x7ff)
if off >> 22: raise SystemExit('too far')
out = fw + bytes(AT - 0x200000 - len(fw)) + open(o + '.bin', 'rb').read(); open(sys.argv[2], 'wb').write(out); print(len(pools), 'constants changed, original entry', hex(entry), len(out), 'bytes')
