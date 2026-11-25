#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Check the compiled selector against rotated, damaged, invalid and consumed pmsg data."""
import ctypes
from pathlib import Path
import random
import runpy
import struct
import subprocess
import tempfile
import tomllib
import zlib

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
BOARD = tomllib.loads((REPO / 'boards/erhai/board.toml').read_text())['boot']['selector']
SIZE = BOARD['pmsg_size']
HEADER = 12
CAPACITY = SIZE - HEADER
WINDOW = 18 * 64 - 1
rng = random.Random(709)
encode = runpy.run_path(str(REPO / 'tools/reboot-macos'))['payload']


def full_record(record):
    pair = record + bytes(n ^ 0xff for n in record)
    return (pair * ((CAPACITY + len(pair) - 1) // len(pair)))[:CAPACITY]


def run():
    with tempfile.TemporaryDirectory() as name:
        work = Path(name)
        flush = work / 'flush.c'
        flush.write_text('''
#include <stdint.h>
#include <stddef.h>
int fail, calls;
void selector_flush(volatile uint8_t *p, size_t n) {
    ++calls;
    if (fail) p[n-1] = 1;
}
''')
        lib = work / 'request.so'
        subprocess.run(['cc', '-shared', '-fPIC', '-O2', '-Wall', '-Wextra', '-Werror', '-DPMSG_BASE=0',
                        f'-DPMSG_SIZE={SIZE}', HERE / 'Request.c', flush, '-o', lib], check=True)
        obj = ctypes.CDLL(str(lib))
        array = ctypes.c_ubyte * SIZE
        obj.consume_request.argtypes = [ctypes.POINTER(ctypes.c_ubyte), ctypes.c_size_t]
        obj.consume_request.restype = ctypes.c_int
        calls = ctypes.c_int.in_dll(obj, 'calls')
        fail = ctypes.c_int.in_dll(obj, 'fail')

        def check(ring, requested, damaged=False, fault=False):
            # Model a reset with arbitrary producer indices and signature.
            raw = bytearray(rng.randbytes(HEADER) + ring)
            if damaged:
                for start in (HEADER, HEADER + CAPACITY // 2):
                    for bit in rng.sample(range(8 * WINDOW), round(.04 * 8 * WINDOW)):
                        raw[start + bit // 8] ^= 1 << (bit % 8)
            before = bytes(raw)
            buf = array.from_buffer(raw)
            calls.value = 0
            fail.value = int(fault)
            assert bool(obj.consume_request(buf, SIZE)) == (requested and not fault)
            assert calls.value == int(requested)
            if requested and not fault:
                assert raw[:4] == before[:4] and not any(raw[4:])
                assert obj.consume_request(buf, SIZE) == 0 and calls.value == 1
            elif not requested:
                assert raw == before

        valid = encode(CAPACITY, bytes(range(16)))
        for offset in (0, CAPACITY // 2, CAPACITY - WINDOW, CAPACITY - 64):
            for phase in range(64):
                pos = (offset + phase) % CAPACITY
                ring = valid[pos:] + valid[:pos]
                check(ring, True)
                check(ring, True, damaged=True)
        original = valid[:32]
        check(bytes(CAPACITY), False)
        check(rng.randbytes(CAPACITY), False)
        check(full_record(original[:-1] + bytes([original[-1] ^ 1])), False)
        for pos in (8, 9):
            altered = bytearray(original[:-4])
            altered[pos] += 1
            check(full_record(bytes(altered) + struct.pack('<I', zlib.crc32(altered))), False)
        other = encode(CAPACITY, b'x' * 16)
        check(valid[:CAPACITY // 2] + other[CAPACITY // 2:], False)
        check(valid, True, fault=True)
        print('256 rotations, clean and with 4% bit flips; invalid, conflicting, failed-clear and second-boot cases passed')


if __name__ == '__main__':
    run()
