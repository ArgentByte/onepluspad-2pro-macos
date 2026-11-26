#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Assemble the signed Qualcomm split images using their original ELF offsets."""
from pathlib import Path
import hashlib
import struct
import sys
import tomllib

repo = Path(__file__).resolve().parents[3]
stock = repo / 'firmware/vendor/erhai/audio'
lock = tomllib.loads((repo / 'pins/audio.lock.toml').read_text())
out = Path(sys.argv[1])
out.mkdir(parents=True, exist_ok=True)
members = {}
for pin in lock['file']:
    data = (stock / pin['name']).read_bytes()
    if len(data) != pin['size'] or hashlib.sha256(data).hexdigest() != pin['sha256']:
        raise ValueError(f"firmware hash mismatch: {pin['name']}")
    members[pin['name']] = data
for image in ('adsp', 'adsp_dtb'):
    hdr = members[f'{image}.b00']
    if hdr[:6] != b'\x7fELF\x01\x01':
        raise ValueError(f'{image}: expected a little-endian ELF32')
    phoff, = struct.unpack_from('<I', hdr, 28)
    phsize, phnum = struct.unpack_from('<HH', hdr, 42)
    if phsize != 32 or phoff + phnum * phsize > len(hdr):
        raise ValueError(f'{image}: invalid program headers')
    chunk = []
    metadata = None
    for i in range(phnum):
        _, offset, _, _, size, _, flags, _ = struct.unpack_from('<8I', hdr, phoff + i * phsize)
        if not size:
            continue
        data = members[f'{image}.b{i:02}']
        if size != len(data):
            raise ValueError(f'{image}: invalid size of segment {i}')
        if (flags >> 24) & 7 == 2:
            metadata = hdr + data
        chunk.append((offset, data))
    if metadata != members[f'{image}.mdt']:
        raise ValueError(f'{image}: PAS metadata differs from stock MDT')
    final = bytearray()
    for offset, data in sorted(chunk):
        if offset < len(final):
            raise ValueError(f'{image}: overlapping image segments')
        final.extend(bytes(offset - len(final)))
        final.extend(data)
    (out / f'{image}.mbn').write_bytes(final)
acf_name = 'aw88261_acf.bin'
(out / acf_name).write_bytes(members[acf_name])
