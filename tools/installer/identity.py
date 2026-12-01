# SPDX-License-Identifier: BSD-2-Clause-Patent
"""This tablet's identity on the ESP: the ECID and Wi-Fi address the loader writes into the Apple device tree.

The build carries placeholders for both, so one bundle installs on any number of tablets. XNU derives the
hardware UUID (IOPlatformUUID) and the Bluetooth address from /chosen/unique-chip-id; the Wi-Fi drivers take
/chosen/mac-address-wifi0. The file layout, 32 bytes, read by firmware/ufs-loader/EspBundle.c:

  offset  bytes  field
       0      4  magic "DRID"
       4      2  version, little-endian: 1
       6      2  zero
       8      8  ECID: the property bytes of /chosen/unique-chip-id (a little-endian u64), not all zero
      16      6  Wi-Fi MAC, first byte first: unicast, not all zero
      22      6  zero
      28      4  CRC-32 (IEEE 802.3, as zlib.crc32) of bytes 0-27, little-endian
"""
import secrets
import struct
import zlib

FILE = 'EFI/DARWIN/IDENTITY.BIN'
MAGIC = b'DRID'
VERSION = 1
BYTES = 32


def pack(ecid, mac):
    if len(ecid) != 8 or not any(ecid):
        raise ValueError('The ECID must be 8 bytes, not all zero')
    if len(mac) != 6 or mac[0] & 1 or not any(mac):
        raise ValueError('The Wi-Fi MAC must be a 6-byte unicast address')
    body = MAGIC + struct.pack('<HH', VERSION, 0) + bytes(ecid) + bytes(mac) + bytes(6)
    return body + struct.pack('<I', zlib.crc32(body))


def unpack(data):
    """(ECID, MAC) of a valid file; ValueError otherwise."""
    if len(data) != BYTES or data[:4] != MAGIC or struct.unpack_from('<H', data, 4)[0] != VERSION:
        raise ValueError('Not a version 1 identity file')
    if struct.unpack_from('<I', data, 28)[0] != zlib.crc32(data[:28]):
        raise ValueError('Identity file checksum differs')
    ecid, mac = data[8:16], data[16:22]
    pack(ecid, mac)
    return ecid, mac


def generate():
    """A random identity. The ECID is random, not derived from the serial number: every process can read it. The
    MAC is a random locally administered unicast address."""
    ecid = bytes(8)
    while not any(ecid):
        ecid = secrets.token_bytes(8)
    mac = bytearray(secrets.token_bytes(6))
    mac[0] = (mac[0] | 0x02) & ~0x01
    return pack(ecid, bytes(mac))
