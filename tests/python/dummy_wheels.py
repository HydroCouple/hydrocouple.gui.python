# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Minimal pure-Python wheels for tests: a package with one ``__init__.py`` and its dist-info.

Also a command: ``python dummy_wheels.py <folder> <name> <version>`` prints the wheel's path, and
``python dummy_wheels.py --tool-package <folder>`` writes ``demo-tools`` 1.0, a package with one
Python tool in ``demo_tools/tools.py`` that it advertises as a ``swmmvis.tools`` entry point.
"""
import base64
import hashlib
import zipfile
from pathlib import Path


def make_wheel(folder, name, version, module=None, extra=None):
    """Write ``<name>-<version>-py3-none-any.whl`` into folder; return its path.

    ``module`` is the import name (default: name with dashes as underscores). ``extra`` maps more
    archive paths to their text; ``{info}`` in a path is the dist-info folder.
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
    for path, text in (extra or {}).items():
        files[path.format(info=info)] = text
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


TOOLS = """\
from swmmvis import params as p
from swmmvis import tool

from . import GREETING


@tool(id="greet", title="Greet from a package", toolset=["Demo"], tags=["demo"])
def greet(ctx, name: p.Text("world")):
    \"\"\"Says hello, with a word from its package.\"\"\"
    ctx.result_value("Greeting", f"{GREETING} {name}")
"""


def make_tool_wheel(folder):
    """``demo-tools`` 1.0: one tool in ``demo_tools/tools.py``, a ``swmmvis.tools`` entry point."""
    return make_wheel(folder, "demo-tools", "1.0", extra={
        "demo_tools/__init__.py": 'GREETING = "hello"\n',
        "demo_tools/tools.py": TOOLS,
        "{info}/entry_points.txt": "[swmmvis.tools]\ndemo = demo_tools.tools\n",
        "{info}/METADATA": "Metadata-Version: 2.1\nName: demo-tools\nVersion: 1.0\n"
                           "License: MIT\n",
    })


if __name__ == "__main__":
    import sys

    if sys.argv[1] == "--tool-package":
        print(make_tool_wheel(sys.argv[2]))
    else:
        print(make_wheel(*sys.argv[1:4]))
