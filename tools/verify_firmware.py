#!/usr/bin/env python3
"""Read-only verifier for the known Hichi ESP32-C3 dump; no credential output."""
import argparse
import hashlib
import struct
from pathlib import Path

EXPECTED = '48423ba04b5c67a4a8fdf3440709b0c0d3fa6148e6f60a038ba0a487e30e9ba3'

def check(condition, message):
    if not condition:
        raise SystemExit('FAIL: ' + message)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('firmware', type=Path)
    parser.add_argument('--app', type=Path)
    parser.add_argument('--html-dir', type=Path)
    args = parser.parse_args()
    b = args.firmware.read_bytes()
    digest = hashlib.sha256(b).hexdigest()
    check(len(b) == 0x400000, 'expected 4 MiB')
    check(digest == EXPECTED, 'not the known reference dump (do not assume same layout)')
    print('Reference SHA-256:', digest)
    parts = {}
    for off in range(0x8000, 0x9000, 32):
        entry = b[off:off+32]
        magic, typ, sub, start, size, label, flags = struct.unpack('<HBBII16sI', entry)
        if magic == 0xebeb:
            check(hashlib.md5(b[0x8000:off]).digest() == entry[16:], 'partition MD5')
            print('Partition MD5 verified')
            break
        check(magic == 0x50aa, 'partition magic')
        name = label.split(b'\0')[0].decode('ascii')
        check(start + size <= len(b), 'partition bounds')
        parts[name] = (start, size)
        print(f'{name:9} offset=0x{start:06X} size=0x{size:06X} flags=0x{flags:X}')
    else:
        raise SystemExit('FAIL: missing partition MD5')
    start, size = parts['app0']
    a = b[start:start+size]
    check(a[0] == 0xe9 and a[1] == 7 and a[23] == 1, 'image header')
    print(f'Entry: 0x{struct.unpack_from("<I", a, 4)[0]:08X}')
    pos, checksum = 24, 0xef
    for i in range(a[1]):
        addr, length = struct.unpack_from('<II', a, pos)
        pos += 8
        check(pos + length <= len(a), 'segment bounds')
        print(f'Segment {i}: addr=0x{addr:08X} size=0x{length:X} app_offset=0x{pos:X}')
        for byte in a[pos:pos+length]:
            checksum ^= byte
        pos += length
    end = (pos + 16) // 16 * 16
    check(a[end-1] == checksum, 'ESP image XOR checksum')
    check(hashlib.sha256(a[:end]).digest() == a[end:end+32], 'appended SHA-256')
    image = a[:end+32]
    print(f'Image integrity verified; length={len(image)}; SHA-256={hashlib.sha256(image).hexdigest()}')
    if args.app:
        check(args.app.read_bytes() == image, 'extracted application differs')
        print('Extracted app matches')
    if args.html_dir:
        for name, off, length in [('hichi-control-panel.html', 0x541, 8246), ('hichi-image-upload.html', 0x1c135, 7707)]:
            html = (args.html_dir / name).read_bytes()
            check(len(html) == length and image[off:off+length] == html, name + ' differs')
            print(f'{name}: exact match at 0x{off:X}')
    print('PASS')

if __name__ == '__main__':
    main()
