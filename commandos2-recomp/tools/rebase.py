#!/usr/bin/env python3
"""Put the game's exe at its fixed address, in work/rebased/.

comm2.exe (Pyro Studios, GOG 1.20 (23265), linked 2001-10-02, Visual C++ 6 with a
static CRT, incremental link) is the only module, and it stays at its linked base,
0x00400000. The step is kept (and named) as in the other projects: it is where byte
patches go, and catalog.py and run_lift.py read MODULES from here. It has relocations,
which tools/pointers.py uses to find the functions only a pointer names.

    py -3 tools/rebase.py            # game/ -> work/rebased/
"""
import hashlib
import os
import sys
import pefile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

# module -> base. Keep in step with src/runtime/host.c.
MODULES = {
    'comm2.exe': 0x00400000,   # linked base: unchanged
}
# The exe this project was made with: the GOG release 1.20 (23265), game id 1207662213.
KNOWN = {'comm2.exe': 'f4ca330c86ad3fad293a26ba2d3425dbb69002494e6fb524e13936fcb60253be'}
# Byte patches applied to the images, before lifting: (module, VA, the
# original bytes, the new ones). Each is checked against the original.
PATCHES = [
    ('comm2.exe', 0x009522CE, b'\xB8\x18\0\0\0', b'\xB8\xC8\0\0\0'),   # mov eax, 24 -> 200, see TILE_ROW
]

# Wide pictures (--size, host.c). The software renderer lists the 64-pixel map tiles it is about to
# draw in arrays made for 1280x1024 at most; a wider picture writes past them and the game crashes:
# - TILE_ROW: the tiles of one row, 32 pointers. Moved to the start of .reloc, which nothing reads
#   (the image is never moved), with room for 1024.
# - ZOOMED: the two functions that draw a zoomed map keep 24 columns (12 bytes each) and 24 rows
#   (16 bytes each) in their stack frame. Their frame grows to hold 200 columns and 64 rows, enough for
#   6400x2048 at the smallest zoom step; it stays below 4096 bytes, so no stack probe is needed.
# - PATCHES 0x009522CE: the store of loaded tiles has as many places as the view has tiles, but never
#   more than 24 columns. A wider view left the map black from the tile on where the places ran out.
TILE_ROW = (0x00BA7B98, 0x00BDD000, 39)             # old address, new one, places that name it
ZOOMED = ((0x0095EF80, 0x0095F7F0, 0x2F0), (0x0095F7F0, 0x00960150, 0x2F4))  # start, end, frame
COLUMNS, ROWS = 200, 64


def widen(img, pe, base):
    """Longer tile lists for the map renderer, see above."""
    import capstone
    import re
    old, new, places = TILE_ROW
    text = pe.sections[0]
    lo, hi = text.PointerToRawData, text.PointerToRawData + text.SizeOfRawData
    at = [m.start() for m in re.finditer(re.escape(old.to_bytes(4, 'little')), bytes(img[lo:hi]))]
    if len(at) != places:
        sys.exit('widen: the tile row is named %d times, not %d' % (len(at), places))
    for a in at:
        img[lo + a:lo + a + 4] = new.to_bytes(4, 'little')
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    md.detail = True
    more_cols, more_rows = (COLUMNS - 24) * 12, (ROWS - 24) * 16
    for start, end, frame in ZOOMED:
        rows, cols = -frame, -frame + 24 * 16        # the rows lie below the columns
        locals_ = cols + 24 * 12
        off, n = pe.get_offset_from_rva(start - base), 0
        for i in md.disasm(bytes(img[off:off + end - start]), start):
            o = off + i.address - start
            if i.mnemonic == 'sub' and i.op_str == 'esp, 0x%x' % frame:
                img[o + i.imm_offset:o + i.imm_offset + 4] = (frame + more_cols + more_rows).to_bytes(4, 'little')
                n += 1
                continue
            for op in i.operands:
                if op.type == capstone.x86.X86_OP_MEM and i.reg_name(op.mem.base) == 'ebp' and op.mem.disp < locals_:
                    if i.disp_size != 4:
                        sys.exit('widen: 0x%08X has no room for the new offset' % i.address)
                    d = op.mem.disp - more_cols - (more_rows if op.mem.disp < cols else 0)
                    img[o + i.disp_offset:o + i.disp_offset + 4] = (d & 0xFFFFFFFF).to_bytes(4, 'little')
                    n += 1
        print('  0x%08X: frame 0x%X -> 0x%X, %d places' % (start, frame, frame + more_cols + more_rows, n))


def rebase(raw, base):
    """The file's bytes with every HIGHLOW fixup applied for `base`."""
    pe = pefile.PE(data=raw)
    data = bytearray(pe.__data__)
    delta = (base - pe.OPTIONAL_HEADER.ImageBase) & 0xFFFFFFFF
    if delta:
        if not hasattr(pe, 'DIRECTORY_ENTRY_BASERELOC'):
            sys.exit('no relocations, cannot move to 0x%08X' % base)
        for blk in pe.DIRECTORY_ENTRY_BASERELOC:
            for e in blk.entries:
                if e.type == 3:                         # IMAGE_REL_BASED_HIGHLOW
                    off = pe.get_offset_from_rva(e.rva)
                    v = int.from_bytes(data[off:off + 4], 'little')
                    data[off:off + 4] = ((v + delta) & 0xFFFFFFFF).to_bytes(4, 'little')
                elif e.type != 0:
                    sys.exit('relocation type %d not handled' % e.type)
        off = pe.OPTIONAL_HEADER.get_file_offset() + 28  # ImageBase
        data[off:off + 4] = base.to_bytes(4, 'little')
    return bytes(data)


def find(game, name):
    for f in os.listdir(game):
        if f.lower() == name.lower():
            return os.path.join(game, f)
    sys.exit('%s not found in %s' % (name, game))


def main():
    game = os.environ.get('COMM2_GAME') or os.path.join(ROOT, 'game')
    out = os.path.join(ROOT, 'work', 'rebased')
    os.makedirs(out, exist_ok=True)
    for name, base in MODULES.items():
        # An installed recomp: the original exe is kept beside it (build.ps1).
        orig = os.path.join(game, os.path.splitext(name)[0] + '.original.exe')
        src = orig if os.path.exists(orig) else find(game, name)
        raw = open(src, 'rb').read()
        digest = hashlib.sha256(raw).hexdigest()
        if KNOWN.get(name) and digest != KNOWN[name]:
            print('warning: %s is not the known GOG exe (sha256 %s); addresses may differ' % (name, digest))
        img = bytearray(rebase(raw, base))
        pe = pefile.PE(data=bytes(img))
        for mod, va, old, new in PATCHES:
            if mod != name:
                continue
            off = pe.get_offset_from_rva(va - base)
            if img[off:off + len(old)] != old:
                sys.exit('%s 0x%08X: expected %s, found %s' % (mod, va, old.hex(), img[off:off + len(old)].hex()))
            img[off:off + len(new)] = new
        if digest == KNOWN.get(name):
            widen(img, pe, base)
        open(os.path.join(out, name), 'wb').write(img)
        size = pefile.PE(data=bytes(img)).OPTIONAL_HEADER.SizeOfImage
        print('%-14s 0x%08X-0x%08X' % (name, base, base + size))


if __name__ == '__main__':
    main()
