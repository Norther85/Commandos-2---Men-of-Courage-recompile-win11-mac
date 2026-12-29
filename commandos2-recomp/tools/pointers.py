#!/usr/bin/env python3
"""Functions that only a pointer names, from the relocation table.

Borland C++ 4.5 puts texts between its functions, so a sweep of the code loses its place after
one, and a callback or a virtual method that nothing calls by address is not found. Every pointer
in these programs has a relocation, which makes the search exact:
  starts(image)   targets that begin with `push ebp; mov ebp, esp`: seeds for the catalog;
  others(image)   the remaining targets a pointer in the data names, or a single one in the code
                  (`push offset f`). A run of pointers in the code is a switch's table, whose arms
                  the lifter follows by itself. run_lift.py gives these an entry of their own.
"""
import pefile


def targets(path):
    pe = pefile.PE(path)
    base = pe.OPTIONAL_HEADER.ImageBase
    s = pe.sections[0]
    cs, ce = base + s.VirtualAddress, base + s.VirtualAddress + s.Misc_VirtualSize
    img = pe.get_memory_mapped_image()
    at = {}
    for blk in getattr(pe, 'DIRECTORY_ENTRY_BASERELOC', []):
        for e in blk.entries:
            if e.type == 3:
                v = int.from_bytes(img[e.rva:e.rva + 4], 'little')
                if cs <= v < ce:
                    at[base + e.rva] = v
    start, other = set(), set()
    for site, v in at.items():
        if img[v - base:v - base + 3] == b'\x55\x8b\xec':
            start.add(v)
        elif not cs <= site < ce or (site - 4 not in at and site + 4 not in at):
            other.add(v)
    return sorted(start), sorted(other - start)


def starts(path):
    return targets(path)[0]


def others(path):
    return targets(path)[1]


if __name__ == '__main__':
    import os
    from rebase import MODULES, ROOT
    for n in MODULES:
        a, b = targets(os.path.join(ROOT, 'work', 'rebased', n))
        print('%-12s %d functions, %d other pointed-to places' % (n, len(a), len(b)))
