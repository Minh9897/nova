#!/usr/bin/env python3
"""Run the FHDPLAY=1 payload against both firmware versions, without live dumps.
From developer/: python3 test/fw/emu_fhd.py [directory containing v12/ and v13/]
"""
import os
import struct
import sys
from pathlib import Path

from unicorn import Uc, UC_ARCH_ARM, UC_HOOK_CODE, UC_MODE_THUMB
from unicorn.arm_const import (UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0,
                               UC_ARM_REG_R4, UC_ARM_REG_R10, UC_ARM_REG_SP)

MOD = Path(__file__).resolve().parents[2]
ROOT = Path(os.environ.get('GX80_ROOT', MOD.parent))
# Menu id -> actual movie key, consumer FHD equivalent (NTSC/PAL share the key).
MODES = {0x2a: (0x97, 0x77), 0x2b: (0x99, 0x77), 0x2c: (0x9a, 0x77),
         0x2d: (0x9b, 0x6d), 0x2e: (0x9d, 0x6d), 0x2f: (0x9e, 0x6d),
         0x34: (0xa3, 0x6f), 0x35: (0xa5, 0x6f)}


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
    pro = 0x2d7340 if version == 12 else 0x2d73ec
    movie = 0x32b394 if version == 12 else 0x32b474
    writer, reader = 0xd361d0, 0xd367ca
    stack, stop, buf = 0x3000000, 0x3001000, 0x3100000

    # Only IRQ/cache operations require hardware. The muxer, tag writer, memory
    # functions and Panasonic's reverse tag lookup run from the firmware itself.
    def hardware(uc, pc, size, data):
        uc.reg_write(UC_ARM_REG_R0, 0)
        uc.reg_write(UC_ARM_REG_PC, uc.reg_read(UC_ARM_REG_LR))

    for addr in (0x31ccc, 0x31d60, 0x43413c if version == 12 else 0x43423c, sym['nv_icache_all']):
        mu.hook_add(UC_HOOK_CODE, hardware, begin=addr, end=addr)

    def call(fn, *args, end=stop):
        mu.reg_write(UC_ARM_REG_SP, stack)
        mu.reg_write(UC_ARM_REG_LR, stop | 1)
        for i, val in enumerate(args):
            mu.reg_write(UC_ARM_REG_R0 + i, val)
        mu.emu_start(fn | 1, end, count=100000)
        assert mu.reg_read(UC_ARM_REG_PC) == end and mu.reg_read(UC_ARM_REG_SP) == stack
        return mu.reg_read(UC_ARM_REG_R0)

    def audio(key):
        mu.mem_write(buf, struct.pack('<I', key))
        mu.reg_write(UC_ARM_REG_R4, buf)
        mu.reg_write(UC_ARM_REG_R10, 2)
        call(0xd21f4c, end=0xd21f8c)
        return struct.unpack('<III', mu.mem_read(stack + 0x80, 12))

    def tag(key):
        mu.mem_write(buf, bytes(12))
        call(writer, key, buf, buf + 4)
        return bytes(mu.mem_read(buf, 8))

    def modes(key):
        return tuple(call(0xd4be3c, key, region) for region in (0, 1))

    def switch(on):
        result = call(sym['fhd_playback_set'], on)
        mu.ctl_flush_tb()
        return result

    stock = {a: bytes(mu.mem_read(a, 4)) for a in (pro, writer)}
    classes = [call(pro, k) for k in range(0x260)]
    tags = {k: tag(k) for k in range(0x6d, 0xa7)}
    engines = {k: modes(k) for k, _ in MODES.values()}
    for k, consumer in MODES.values():
        assert audio(k) == (2, 48000, 1536000) and tags[k] != tags[consumer]
        assert audio(consumer) == (3, 48000, 128000)

    # No hooks without warm-restart recovery, including when only one slot remains.
    journal, magic = 0x90a800, 0x314a564e
    assert switch(1) != 0
    mu.mem_write(sym['nj_on'], bytes([1]))
    capacity = (0x90ff00 - journal - 32) // 24
    mu.mem_write(journal, struct.pack('<III', magic, magic ^ 0xffffffff, capacity - 1))
    assert switch(1) != 0 and all(mu.mem_read(a, 4) == v for a, v in stock.items())
    mu.mem_write(journal + 8, bytes(24))
    for site, original in stock.items():
        mu.mem_write(site, bytes([original[0] ^ 1]))
        assert switch(1) != 0
        mu.mem_write(site, original)
        assert all(mu.mem_read(a, 4) == v for a, v in stock.items())
    rec = 0x1f5d0c8 + 0x3d1
    mu.mem_write(rec, b'\1')
    assert switch(1) != 0 and all(mu.mem_read(a, 4) == v for a, v in stock.items())
    mu.mem_write(rec, b'\0')
    assert switch(1) == switch(1) == 0
    assert struct.unpack('<I', mu.mem_read(journal + 8, 4))[0] == 2
    for i in range(2):
        a, length, orig, mine = struct.unpack('<IB3x4s4x4s4x', mu.mem_read(journal + 32 + i * 24, 24))
        assert length == 4 and orig == stock[a] and mine == mu.mem_read(a, 4)
    for qid, (key, consumer) in MODES.items():
        assert call(movie, qid, 0, 0, 0) == call(movie, qid | 0x80, 0, 0, 0) == key
        assert modes(key) == engines[key] and audio(key) == audio(consumer)
        assert tag(key) == tags[consumer]
        call(reader, buf, buf + 8)
        assert struct.unpack('<I', mu.mem_read(buf + 8, 4))[0] == consumer, (key, tags[consumer])
    assert all(call(pro, k) == (0 if k in engines else c) for k, c in enumerate(classes))
    assert all(tag(k) == v for k, v in tags.items() if k not in engines)
    mu.mem_write(rec, b'\1')
    assert switch(0) != 0 and audio(0x9d) == audio(0x6d)
    mu.mem_write(rec, b'\0')
    assert switch(0) == switch(0) == 0
    assert all(mu.mem_read(a, 4) == v for a, v in stock.items())
    print(f'PASS v{version}: 8 hidden qualities, AAC, native tag round trip, both engine columns, unrelated keys, refusal and restore')


if __name__ == '__main__':
    base = Path(sys.argv[1]) if len(sys.argv) > 1 else MOD / 'out/fhdplay'
    for v in (12, 13):
        run(v, base / f'v{v}')
