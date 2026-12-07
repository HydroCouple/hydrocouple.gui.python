# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Copies a wheel with every absolute LC_RPATH removed from its Mach-O files (macOS).

Usage: python -I strip_wheel_rpaths.py <wheel> <output folder> <work folder>

An absolute LC_RPATH names a folder of the machine that built the wheel, such as the engine
install's lib/ or Homebrew's libomp. In SWMMVis the engine image and the libomp it links are
loaded before any module, so the modules need neither path. Each changed file is signed again
ad hoc, since arm64 loads no binary with a broken signature. Recent install_name_tool versions
re-sign linker-signed files themselves; this does not rely on that. RECORD gets the new hashes
and sizes. The copy keeps the wheel's name, and each removed path is printed.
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
RPATH = re.compile(r"^\s*cmd LC_RPATH\n[^\n]*\n\s*path (.*) \(offset \d+\)$", re.MULTILINE)


def absolute_rpaths(path):
    commands = subprocess.run(["otool", "-l", str(path)], check=True, capture_output=True,
                              text=True).stdout
    return [rpath for rpath in RPATH.findall(commands) if rpath.startswith("/")]


def record_hash(content):
    digest = base64.urlsafe_b64encode(hashlib.sha256(content).digest()).rstrip(b"=")
    return "sha256=" + digest.decode()


def main(wheel, output, work):
    wheel, output, work = pathlib.Path(wheel), pathlib.Path(output), pathlib.Path(work)
    shutil.rmtree(work, ignore_errors=True)
    work.mkdir(parents=True)
    output.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(wheel) as source:
        members = [(info, source.read(info)) for info in source.infolist()]

    changed = {}
    for info, content in members:
        if content[:4] not in MACH_O:
            continue
        path = work / info.filename
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(content)
        rpaths = absolute_rpaths(path)
        if not rpaths:
            continue
        command = ["install_name_tool"]
        for rpath in rpaths:
            command += ["-delete_rpath", rpath]
        subprocess.run(command + [str(path)], check=True, capture_output=True)
        subprocess.run(["codesign", "--force", "--sign", "-", str(path)], check=True,
                       capture_output=True)
        if absolute_rpaths(path):
            sys.exit(f"{info.filename} still has an absolute LC_RPATH")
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
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:])
