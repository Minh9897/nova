#!/usr/bin/env python3
"""Run the movie capture-window builder on both SD payloads. No live RAM dumps needed.
From developer/: python3 test/fw/emu_window.py (after building both release payloads).
"""
import os
import struct
from pathlib import Path

from unicorn import Uc, UC_ARCH_ARM, UC_HOOK_CODE, UC_MODE_THUMB
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_SP

MOD = Path(__file__).resolve().parents[2]
ROOT = Path(os.environ.get('GX80_ROOT', MOD.parent))
EXPECTED = (4320, 3240) if os.environ.get('OG4320') == '1' else (4128, 3096)


def run(version, out):
    images = ROOT / f'decrypted_v{version}'
    sym = {}
    for line in (out / 'nova_payload.sym').read_text().splitlines():
        fields = line.split()
        if len(fields) == 3:
            sym[fields[2]] = int(fields[0], 16)
    mu = Uc(UC_ARCH_ARM, UC_MODE_THUMB)
    mu.mem_map(0, 0x4000000)
    mu.mem_write(0x20000, (images / 'program.plaintext.bin').read_bytes())
    mu.mem_write(0xd20000, (images / 'postboot2.plaintext.bin').read_bytes())
    mu.mem_write(0x800000, (out / 'GX80LDR_nova.BIN').read_bytes())
    mu.mem_write(sym['__data_start'], bytes(mu.mem_read(sym['__data_load'], sym['__data_end'] - sym['__data_start'])))
    mu.mem_write(sym['__bss_start'], bytes(sym['_end'] - sym['__bss_start']))

    # Execute NOVA's patch stores; only interrupt and cache maintenance require hardware.
    def hardware(uc, pc, size, data):
        uc.reg_write(UC_ARM_REG_R0, 0)
        uc.reg_write(UC_ARM_REG_PC, uc.reg_read(UC_ARM_REG_LR))

    for addr in (0x31ccc, 0x31d60, 0x43413c if version == 12 else 0x43423c, sym['nv_icache_all']):
        mu.hook_add(UC_HOOK_CODE, hardware, begin=addr, end=addr)

    def call(fn, *args):
        stop = 0x3001000
        mu.reg_write(UC_ARM_REG_SP, 0x3000000)
        mu.reg_write(UC_ARM_REG_LR, stop | 1)
        for i, val in enumerate(args):
            mu.reg_write(UC_ARM_REG_R0 + i, val)
        mu.emu_start(fn | 1, stop, count=30000)
        assert mu.reg_read(UC_ARM_REG_PC) == stop
        return mu.reg_read(UC_ARM_REG_R0)

    def w32(addr, val):
        mu.mem_write(addr, struct.pack('<I', val))

    obj, result = 0x3100000, 0x3100100
    mu.mem_write(0x1f600c8 + 0x15c, b'\x05')  # MP4
    mu.mem_write(0x1f600c8 + 0x1db, b'\x28')  # 4K 24p
    mu.mem_write(0x1f5d0c8 + 0x34e, b'\x23\x01')  # still aspect 4:3
    mu.mem_write(0x20709b8 + 0x146, b'\x05')  # 4K family, rate class 0
    w32(obj, 1)
    row = 0x6b5a20 if version == 12 else 0x6b5b20
    descriptor = struct.unpack('<I', mu.mem_read(row + 16, 4))[0]
    rom = 0x7cd410 if version == 12 else 0x7cd518
    mu.mem_write(descriptor, bytes(mu.mem_read(rom, 20)))
    w32(obj + 0x30, descriptor)

    def window(movie=True):
        mu.mem_write(0x2070870 + 0xf0, bytes([2 if movie else 0]))
        index = call(0xfa7e0, 0x315 if movie else 0x123)
        call(0xf9696, obj, index, 11 if movie else 0, result)
        return struct.unpack('<II', mu.mem_read(result, 8))

    stock = bytes(mu.mem_read(0xf9696, 0x292))
    assert window() == (4128, 2322)
    for kind in (6, 7):
        w32(sym['og24_allow'], kind)
        assert call(sym['og_set'], 1) == 0
        mu.ctl_flush_tb()
        movie, still = window(), window(False)
        assert movie == still == EXPECTED, (version, kind, movie, still)
        mu.mem_write(0x20709b8 + 0x145, b'\x01')  # stock 30p id 0xa still uses the shortcut
        assert window() == (4128, 2322)
        mu.mem_write(0x20709b8 + 0x145, b'\x00')
        assert call(sym['og_set'], 0) == 0
        mu.ctl_flush_tb()
        assert mu.mem_read(0xf9696, len(stock)) == stock and window() == (4128, 2322)
        print(f'PASS v{version} kind {kind}: movie {movie}, still {still}, 30p and Off retain 16:9')

    for addr in (0xf97b0, 0xf97b4):
        original = bytes(mu.mem_read(addr, 1))
        mu.mem_write(addr, bytes([original[0] ^ 1]))
        assert call(sym['og_set'], 1) == 0xffffffff
        mu.mem_write(addr, original)
        assert mu.mem_read(0xf9696, len(stock)) == stock and window() == (4128, 2322)
    print(f'PASS v{version}: unexpected instruction at either movie site refuses Open gate')


if __name__ == '__main__':
    run(12, MOD / 'out')
    run(13, MOD / 'out/v13')
