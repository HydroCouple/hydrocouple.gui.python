# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Removes the build machine's library search paths from a wheel's or a folder's binaries.

Usage: python -I strip_wheel_rpaths.py <wheel> <output folder> <work folder> [<patchelf>]
       python -I strip_wheel_rpaths.py --folder <folder> <patchelf>

The first form copies the wheel with every absolute LC_RPATH removed from its Mach-O files
(macOS) and, given patchelf, every RUNPATH or RPATH entry that does not start with $ORIGIN
removed from its ELF files (Linux). The second form does the same to the ELF files of a folder,
in place: python-build-standalone's Linux Tcl/Tk libraries carry its build's /tools/deps/lib.

Such a path names a folder of the machine that built the file, such as the engine install's lib/
or Homebrew's libomp. In SWMMVis the engine image and the libomp it links are loaded before any
module, so the modules need neither path. Each changed Mach-O file is signed again ad hoc, since
arm64 loads no binary with a broken signature. Recent install_name_tool versions re-sign
linker-signed files themselves; this does not rely on that. RECORD gets the new hashes and sizes.
The copy keeps the wheel's name, and each removed path is printed.
"""

import base64
import csv
import hashlib
import io
import pathlib
import re
import shutil
import subprocess
import sys
import zipfile

MACH_O = {b"\xcf\xfa\xed\xfe", b"\xfe\xed\xfa\xcf", b"\xce\xfa\xed\xfe", b"\xfe\xed\xfa\xce",
          b"\xca\xfe\xba\xbe"}
ELF = b"\x7fELF"
RPATH = re.compile(r"^\s*cmd LC_RPATH\n[^\n]*\n\s*path (.*) \(offset \d+\)$", re.MULTILINE)


def absolute_rpaths(path):
    commands = subprocess.run(["otool", "-l", str(path)], check=True, capture_output=True,
                              text=True).stdout
    return [rpath for rpath in RPATH.findall(commands) if rpath.startswith("/")]


def strip_mach_o(path):
    """@brief Delete path's absolute LC_RPATHs and sign it again; return them."""
    rpaths = absolute_rpaths(path)
    if rpaths:
        command = ["install_name_tool"]
        for rpath in rpaths:
            command += ["-delete_rpath", rpath]
        subprocess.run(command + [str(path)], check=True, capture_output=True)
        subprocess.run(["codesign", "--force", "--sign", "-", str(path)], check=True,
                       capture_output=True)
        if absolute_rpaths(path):
            sys.exit(f"{path} still has an absolute LC_RPATH")
    return rpaths


def elf_entries(patchelf, path):
    entries = subprocess.run([patchelf, "--print-rpath", str(path)], check=True,
                             capture_output=True, text=True).stdout.strip()
    return [entry for entry in entries.split(":") if entry]


def strip_elf(patchelf, path):
    """@brief Delete path's RUNPATH or RPATH entries that do not start with $ORIGIN; return them."""
    entries = elf_entries(patchelf, path)
    kept = [entry for entry in entries if entry.startswith(("$ORIGIN", "${ORIGIN}"))]
    removed = [entry for entry in entries if entry not in kept]
    if removed:
        command = [patchelf, "--set-rpath", ":".join(kept)] if kept else [patchelf, "--remove-rpath"]
        subprocess.run(command + [str(path)], check=True, capture_output=True)
        if elf_entries(patchelf, path) != kept:
            sys.exit(f"{path} still has a search path that does not start with $ORIGIN")
    return removed


def strip_folder(folder, patchelf):
    """@brief strip_elf every ELF file under folder, in place."""
    for path in sorted(pathlib.Path(folder).rglob("*")):
        if path.is_symlink() or not path.is_file():
            continue
        with path.open("rb") as file:
            if file.read(4) != ELF:
                continue
        removed = strip_elf(patchelf, path)
        if removed:
            print(f"{path}: removed {', '.join(removed)}")


def record_hash(content):
    digest = base64.urlsafe_b64encode(hashlib.sha256(content).digest()).rstrip(b"=")
    return "sha256=" + digest.decode()


def main(wheel, output, work, patchelf=None):
    wheel, output, work = pathlib.Path(wheel), pathlib.Path(output), pathlib.Path(work)
    shutil.rmtree(work, ignore_errors=True)
    work.mkdir(parents=True)
    output.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(wheel) as source:
        members = [(info, source.read(info)) for info in source.infolist()]

    changed = {}
    for info, content in members:
        if content[:4] not in MACH_O and content[:4] != ELF:
            continue
        if content[:4] == ELF and not patchelf:
            sys.exit(f"{info.filename} is an ELF file: pass patchelf")
        path = work / info.filename
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(content)
        rpaths = strip_mach_o(path) if content[:4] in MACH_O else strip_elf(patchelf, path)
        if not rpaths:
            continue
        changed[info.filename] = path.read_bytes()
        print(f"{info.filename}: removed {', '.join(rpaths)}")

    target = output / wheel.name
    with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED) as copy:
        for info, content in members:
            content = changed.get(info.filename, content)
            if info.filename.endswith(".dist-info/RECORD") and changed:
                rows = list(csv.reader(io.StringIO(content.decode())))
                for row in rows:
                    if row and row[0] in changed:
                        row[1] = record_hash(changed[row[0]])
                        row[2] = str(len(changed[row[0]]))
                text = io.StringIO()
                csv.writer(text, lineterminator="\n").writerows(rows)
                content = text.getvalue().encode()
            entry = zipfile.ZipInfo(info.filename, date_time=info.date_time)
            entry.external_attr = info.external_attr
            entry.compress_type = zipfile.ZIP_DEFLATED
            copy.writestr(entry, content)
    print(f"{len(changed)} files changed; {target}")


if __name__ == "__main__":
    if len(sys.argv) == 4 and sys.argv[1] == "--folder":
        strip_folder(*sys.argv[2:])
    elif len(sys.argv) in (4, 5) and sys.argv[1] != "--folder":
        main(*sys.argv[1:])
    else:
        sys.exit(__doc__)
