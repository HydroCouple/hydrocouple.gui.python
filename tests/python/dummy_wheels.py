# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Minimal pure-Python wheels for tests: a package with one ``__init__.py`` and its dist-info.

Also a command: ``python dummy_wheels.py <folder> <name> <version>`` prints the wheel's path.
"""
import base64
import hashlib
import zipfile
from pathlib import Path


def make_wheel(folder, name, version, module=None):
    """Write ``<name>-<version>-py3-none-any.whl`` into folder; return its path.

    ``module`` is the import name (default: name with dashes as underscores).
    """
    folder = Path(folder)
    folder.mkdir(parents=True, exist_ok=True)
    module = module or name.replace("-", "_")
    stem = name.replace("-", "_")
    info = f"{stem}-{version}.dist-info"
    files = {
        f"{module}/__init__.py": f"__version__ = {version!r}\n",
        f"{info}/METADATA": f"Metadata-Version: 2.1\nName: {name}\nVersion: {version}\n",
        f"{info}/WHEEL": "Wheel-Version: 1.0\nGenerator: dummy_wheels\nRoot-Is-Purelib: true\n"
                         "Tag: py3-none-any\n",
    }
    record = []
    for path, text in files.items():
        data = text.encode()
        digest = base64.urlsafe_b64encode(hashlib.sha256(data).digest()).rstrip(b"=").decode()
        record.append(f"{path},sha256={digest},{len(data)}")
    record.append(f"{info}/RECORD,,")
    files[f"{info}/RECORD"] = "\n".join(record) + "\n"
    wheel = folder / f"{stem}-{version}-py3-none-any.whl"
    with zipfile.ZipFile(wheel, "w") as archive:
        for path, text in files.items():
            archive.writestr(path, text)
    return wheel


if __name__ == "__main__":
    import sys

    print(make_wheel(*sys.argv[1:4]))
