# pe.py: minimal PE32+ reader (sections, VA <-> file offset) for the H3EK executables.
import struct

class PE:
    def __init__(self, path):
        self.data = open(path, 'rb').read()
        d = self.data
        pe = struct.unpack_from('<I', d, 0x3C)[0]
        nsec = struct.unpack_from('<H', d, pe + 6)[0]
        optsize = struct.unpack_from('<H', d, pe + 20)[0]
        opt = pe + 24
        self.base = struct.unpack_from('<Q', d, opt + 24)[0]
        self.sections = []
        for i in range(nsec):
            s = pe + 24 + optsize + i * 40
            name = d[s:s + 8].rstrip(b'\0').decode()
            vsize, va, rawsize, raw = struct.unpack_from('<IIII', d, s + 8)
            self.sections.append((name, self.base + va, vsize, raw, rawsize))

    def off_to_va(self, off):
        for name, va, vsize, raw, rawsize in self.sections:
            if raw <= off < raw + rawsize:
                return va + off - raw
        return None

    def va_to_off(self, va):
        for name, sva, vsize, raw, rawsize in self.sections:
            if sva <= va < sva + rawsize:
                return raw + va - sva
        return None

    def u64(self, va):
        return struct.unpack_from('<Q', self.data, self.va_to_off(va))[0]

    def cstr(self, va, limit=256):
        o = self.va_to_off(va)
        if o is None:
            return None
        return self.data[o:o + limit].split(b'\0')[0].decode('latin1')
