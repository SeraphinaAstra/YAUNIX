#!/usr/bin/env python3
"""Pack a directory into a cpio archive in "newc" format, for the RAM disk.

    mkinitrd.py ROOT OUT.cpio

The result is the same for the same input (sorted names, no times, no owners),
so a rebuild only changes the image when the files change. docs/USER.md section 7.
"""
import os
import stat
import sys


def entry(ino, name, mode, data):
    nm = name.encode() + b"\0"
    fields = [ino, mode, 0, 0, 2 if stat.S_ISDIR(mode) else 1, 0, len(data), 0, 0, 0, 0, len(nm), 0]
    head = b"070701" + b"".join(b"%08X" % f for f in fields)
    out = head + nm
    out += b"\0" * (-len(out) % 4)
    out += data
    out += b"\0" * (-len(out) % 4)
    return out


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    root, dest = sys.argv[1], sys.argv[2]
    items = []
    for base, dirs, files in os.walk(root):
        dirs.sort()
        rel = os.path.relpath(base, root)
        if rel != ".":
            items.append((rel, None))
        for f in sorted(files):
            items.append((os.path.normpath(os.path.join(rel, f)), os.path.join(base, f)))
    items.sort(key=lambda it: it[0])
    out = b""
    for ino, (name, path) in enumerate(items, 1):
        if path is None:
            out += entry(ino, name, stat.S_IFDIR | 0o755, b"")
        else:
            with open(path, "rb") as f:
                data = f.read()
            mode = stat.S_IFREG | (0o755 if os.access(path, os.X_OK) else 0o644)
            out += entry(ino, name, mode, data)
    out += entry(0, "TRAILER!!!", 0, b"")
    with open(dest, "wb") as f:
        f.write(out)


main()
