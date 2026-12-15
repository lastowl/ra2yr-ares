#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Reads Red Alert 2 / Yuri's Revenge MIX archives (pure Python, no packages): lists them and
extracts files by name, for reading a mod's rules. Unencrypted archives work (Mental Omega's); the
encrypted-index path does not decode correctly yet (an index whose entries fall outside the file is refused), (Mental Omega keeps RULESMO.INI in its
EXPANDMO*.MIX). The index of an encrypted MIX is Blowfish-encrypted, its key RSA-encrypted with
Westwood's public key, as XCC Utilities and OpenRA document.

    mixtool.py list <file.mix> [name ...]       ids, sizes, and the names given that are present
    mixtool.py get <file.mix> <name> [out]      one file, by name (any case)
    mixtool.py find <name> <file.mix> ...       which of the archives hold the name (nested MIX too)
"""
import base64, struct, sys, zlib

PUBLIC_KEY = 'AihRvNoIbTn85FZRYNZRcT+i6KpU+maCsEqr3Q5q+LDB5tH7Tz2qQ38V'


def _pi_words(count):
    """The first `count` 32-bit words of pi's fraction (Blowfish's P-array and S-boxes)."""
    bits = count * 32 + 64
    one = 1 << bits

    def atan_inv(x):
        total, term, n, sign = 0, one // x, 1, 1
        x2 = x * x
        while term:
            total += sign * (term // n)
            term //= x2
            n += 2
            sign = -sign
        return total
    pi = 16 * atan_inv(5) - 4 * atan_inv(239)
    frac = (pi - 3 * one) >> 64
    return [(frac >> (32 * (count - 1 - i))) & 0xFFFFFFFF for i in range(count)]


class Blowfish:
    _init = None

    def __init__(self, key):
        if Blowfish._init is None:
            Blowfish._init = _pi_words(18 + 1024)
        words = Blowfish._init
        self.p = list(words[:18])
        self.s = [list(words[18 + 256 * i:18 + 256 * (i + 1)]) for i in range(4)]
        j = 0
        for i in range(18):
            d = 0
            for _ in range(4):
                d = (d << 8) | key[j % len(key)]
                j += 1
            self.p[i] ^= d
        l = r = 0
        for i in range(0, 18, 2):
            l, r = self._enc(l, r)
            self.p[i], self.p[i + 1] = l, r
        for b in range(4):
            for i in range(0, 256, 2):
                l, r = self._enc(l, r)
                self.s[b][i], self.s[b][i + 1] = l, r

    def _f(self, x):
        s = self.s
        return ((((s[0][x >> 24] + s[1][(x >> 16) & 255]) & 0xFFFFFFFF) ^ s[2][(x >> 8) & 255]) + s[3][x & 255]) & 0xFFFFFFFF

    def _enc(self, l, r):
        for i in range(16):
            l ^= self.p[i]
            r ^= self._f(l)
            l, r = r, l
        l, r = r, l
        return l ^ self.p[17], r ^ self.p[16]

    def _dec(self, l, r):
        for i in range(17, 1, -1):
            l ^= self.p[i]
            r ^= self._f(l)
            l, r = r, l
        l, r = r, l
        return l ^ self.p[0], r ^ self.p[1]

    def decrypt(self, data):
        """Westwood's form: each 8-byte block as two little-endian words."""
        out = bytearray()
        for i in range(0, len(data) - len(data) % 8, 8):
            l, r = struct.unpack_from('<II', data, i)
            l, r = self._dec(l, r)
            out += struct.pack('<II', l, r)
        return bytes(out)


def _public_key():
    raw = base64.b64decode(PUBLIC_KEY)
    assert raw[0] == 2
    n_len = raw[1]
    n = int.from_bytes(raw[2:2 + n_len], 'big')
    rest = raw[2 + n_len:]
    e = int.from_bytes(rest[2:2 + rest[1]], 'big') if len(rest) > 2 and rest[0] == 2 else 0x10001
    return n, e


def _blowfish_key(key_source):
    n, e = _public_key()
    a = (n.bit_length() - 1) // 8           # bytes out per block (39)
    out = bytearray()
    for i in range(0, len(key_source), a + 1):
        block = int.from_bytes(key_source[i:i + a + 1], 'little')
        out += pow(block, e, n).to_bytes(a, 'little')
    return bytes(out[:56])


def file_id(name):
    """RA2/YR's id of a file name in a MIX: CRC-32 of the upper-case name, padded (OpenRA HashFilename)."""
    s = name.upper()
    l = len(s)
    a = l >> 2
    if l & 3:
        s += chr(l - (a << 2))
        for _ in range(3 - (l & 3)):
            s += s[a << 2]
    return zlib.crc32(s.encode('latin-1')) & 0xFFFFFFFF


class Mix:
    def __init__(self, data, label='mix'):
        self.data, self.label = data, label
        flags = struct.unpack_from('<I', data, 0)[0]
        pos = 0
        if flags & 0xFFFF == 0:                  # the newer form: flags first
            pos = 4
            if flags & 0x20000:                  # encrypted index
                key = _blowfish_key(data[4:84])
                bf = Blowfish(key)
                first = bf.decrypt(data[84:92])
                count, size = struct.unpack_from('<HI', first, 0)
                head_len = 6 + count * 12
                padded = (head_len + 7) & ~7
                head = bf.decrypt(data[84:84 + padded])
                self.body = 84 + padded
                self.entries = self._entries(head[6:], count)
                if any(self.body + o + sz > len(data) for o, sz in self.entries.values()):
                    raise ValueError('%s: the encrypted index did not decode (not supported yet)' % label)
                return
        count, size = struct.unpack_from('<HI', data, pos)
        self.entries = self._entries(data[pos + 6:], count)
        self.body = pos + 6 + count * 12

    @staticmethod
    def _entries(raw, count):
        out = {}
        for i in range(count):
            fid, off, size = struct.unpack_from('<III', raw, i * 12)
            out[fid] = (off, size)
        return out

    def get(self, name):
        e = self.entries.get(file_id(name))
        if not e:
            return None
        return self.data[self.body + e[0]:self.body + e[0] + e[1]]

    def nested(self):
        """The MIX files inside this one, by trying each entry (their names are not stored)."""
        for fid, (off, size) in self.entries.items():
            chunk = self.data[self.body + off:self.body + off + size]
            if size >= 10:
                try:
                    m = Mix(chunk, '%s/%08X' % (self.label, fid))
                    if m.entries and all(o + s <= len(chunk) - m.body for o, s in m.entries.values()):
                        yield m
                except Exception:
                    pass


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    cmd = sys.argv[1]
    if cmd == 'list':
        m = Mix(open(sys.argv[2], 'rb').read(), sys.argv[2])
        print('%s: %d entries' % (sys.argv[2], len(m.entries)))
        for name in sys.argv[3:]:
            print('  %-24s %s' % (name, 'present' if file_id(name) in m.entries else '-'))
    elif cmd == 'get':
        m = Mix(open(sys.argv[2], 'rb').read(), sys.argv[2])
        data = m.get(sys.argv[3])
        if data is None:
            sys.exit('%s: not in %s' % (sys.argv[3], sys.argv[2]))
        out = sys.argv[4] if len(sys.argv) > 4 else sys.argv[3]
        open(out, 'wb').write(data)
        print('%s: %d bytes -> %s' % (sys.argv[3], len(data), out))
    elif cmd == 'find':
        name = sys.argv[2]
        for path in sys.argv[3:]:
            stack = [Mix(open(path, 'rb').read(), path)]
            while stack:
                m = stack.pop()
                if file_id(name) in m.entries:
                    print('%s in %s (%d bytes)' % (name, m.label, m.entries[file_id(name)][1]))
                stack.extend(m.nested())
    else:
        sys.exit(__doc__)


if __name__ == '__main__':
    main()
