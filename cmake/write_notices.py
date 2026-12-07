"""@file write_notices.py
@brief Write the runtime's licenses/ folder: the license texts of everything the runtime holds.
@details Usage: python -I write_notices.py <runtime dir> <site relative> <full archive python dir>
<plugin source dir>. StageRuntime.cmake runs it on the runtime's own Python once every package
is installed. <runtime dir>/licenses is written again from nothing:
- LICENSE, NOTICE and LICENSES/ from the plugin's source;
- python/: CPython's license and the licenses of the libraries linked into it, as PYTHON.json
  of the same build's full archive names them;
- packages/<name>-<version>/: the license files of each installed distribution's dist-info;
- THIRD_PARTY_NOTICES.txt: one entry per component, "== <title>", "License: ..." and a
  "File: <path>" line for each of its texts.
The plugin's own package, swmmvis, is covered by LICENSE. A third-party distribution without a
license file stops the build, unless USED_UNDER names the text it is used under.
@author Caleb Buahin <caleb.buahin@gmail.com>
@copyright Copyright (c) 2026 Caleb Buahin. All rights reserved.
SPDX-License-Identifier: GPL-3.0-or-later
"""

import email.parser
import json
import pathlib
import re
import shutil
import sys

# Distributions whose wheels carry no LGPL text: the texts, from this repository, they are used under.
USED_UNDER = {
    "pyside6-essentials": ("LGPL-3.0-only", ["LICENSES/LGPL-3.0-only.txt", "LICENSE"]),
    "shiboken6": ("LGPL-3.0-only", ["LICENSES/LGPL-3.0-only.txt", "LICENSE"]),
}
OWN = {"swmmvis"}
LICENSE_NAME = re.compile(r"^(LICEN[CS]E|COPYING|NOTICE|AUTHORS)", re.IGNORECASE)

HEADER = """SWMMVis Automation: third-party software in swmmvis_python/

The swmmvis_python folder beside the plugin holds a CPython runtime from
python-build-standalone and the Python packages listed below. Each is distributed under its own
license; its texts are in this folder, at the paths named by its "File:" lines. The plugin itself
is licensed under GPL-3.0-or-later (LICENSE and NOTICE).

PySide6_Essentials and shiboken6 are used under LGPL-3.0-only (LICENSES/LGPL-3.0-only.txt, with
the GPL-3.0 text in LICENSE). Their libraries are loaded at run time and can be replaced. Their
source is at https://code.qt.io/cgit/pyside/pyside-setup.git and
https://download.qt.io/official_releases/QtForPython/.
"""

SLEEPYCAT = """Clause 3 of the Sleepycat license asks that the complete source of Berkeley DB and of the
software that uses it be available. python-build-standalone
(https://github.com/astral-sh/python-build-standalone) builds Berkeley DB from the source release
its build scripts name; the _dbm module is part of CPython, whose source is at
https://www.python.org/downloads/source/."""


def normalized(name):
    """@brief The PEP 503 form of a distribution name."""
    return re.sub(r"[-_.]+", "-", name).lower()


def license_text(metadata):
    """@brief A distribution's license as its METADATA states it, on one line."""
    expression = metadata.get("License-Expression")
    if expression:
        return expression.strip()
    stated = (metadata.get("License") or "").strip()
    if stated and "\n" not in stated and len(stated) <= 100:
        return stated
    classifiers = [c.split(" :: ")[-1] for c in metadata.get_all("Classifier") or []
                   if c.startswith("License :: ")]
    return ", ".join(classifiers) or "see the files below"


def copy(source, target):
    """@brief Copy one file, making its folder."""
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, target)


def main(runtime, site_relative, full, source):
    """@brief Write runtime/licenses; return the number of entries."""
    out = runtime / "licenses"
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    copy(source / "LICENSE", out / "LICENSE")
    copy(source / "NOTICE", out / "NOTICE")
    for text in sorted((source / "LICENSES").iterdir()):
        copy(text, out / "LICENSES" / text.name)

    entries = []
    info = json.loads((full / "PYTHON.json").read_text(encoding="utf-8"))
    cpython = pathlib.Path(info["license_path"]).name
    copy(full / info["license_path"], out / "python" / cpython)
    title = (f"CPython {info['python_version']} (python-build-standalone, "
             f"{info['target_triple']})")
    entries.append((title, ", ".join(info["licenses"]), [f"python/{cpython}"], None))
    # The libraries each extension module links, grouped by the license texts they name.
    groups = {}
    for module, variants in sorted(info["build_info"]["extensions"].items()):
        for variant in variants:
            paths = tuple(variant.get("license_paths") or [])
            if not paths:
                continue
            licenses = ", ".join(variant.get("licenses") or [])
            if variant.get("license_public_domain"):
                licenses = ", ".join(filter(None, [licenses, "public domain"]))
            groups.setdefault((paths, licenses), []).append(module)
    for (paths, licenses), modules in sorted(groups.items(), key=lambda g: g[1]):
        files = []
        for path in paths:
            name = pathlib.PurePosixPath(path).name
            copy(full / path, out / "python" / name)
            files.append(f"python/{name}")
        libraries = ", ".join(re.sub(r"^LICENSE\.|\.txt$", "", f.split("/")[-1]) for f in files)
        entries.append((f"{libraries}, linked into CPython's {', '.join(modules)}", licenses,
                        files, SLEEPYCAT if "Sleepycat" in licenses else None))

    site = runtime / "python" / site_relative
    missing = []
    for dist in sorted(site.glob("*.dist-info"), key=lambda d: d.name.lower()):
        metadata = email.parser.Parser().parsestr(
            (dist / "METADATA").read_text(encoding="utf-8"), headersonly=True)
        name, version = metadata["Name"], metadata["Version"]
        key = normalized(name)
        if key in OWN:
            continue
        texts = [p for p in (dist / "licenses").rglob("*") if p.is_file()] \
            if (dist / "licenses").is_dir() else []
        texts += [p for p in dist.iterdir() if p.is_file() and LICENSE_NAME.match(p.name)]
        folder = f"packages/{key}-{version}"
        files = []
        for text in sorted(set(texts)):
            relative = text.relative_to(dist / "licenses" if text.is_relative_to(dist / "licenses")
                                        else dist).as_posix()
            copy(text, out / folder / relative)
            files.append(f"{folder}/{relative}")
        licenses = license_text(metadata)
        if key in USED_UNDER:
            licenses = f"{licenses} (used under {USED_UNDER[key][0]})"
            files += USED_UNDER[key][1]
        if not files:
            missing.append(f"{name} {version}")
        entries.append((f"{name} {version}", licenses, files, None))
    if missing:
        sys.exit("No license text for " + ", ".join(missing)
                 + "; add its texts and name them in USED_UNDER in write_notices.py")

    lines = [HEADER]
    for title, licenses, files, note in entries:
        lines.append(f"== {title}")
        lines.append(f"License: {licenses}")
        lines.extend(f"File: {f}" for f in files)
        if note:
            lines.append(note)
        lines.append("")
    (out / "THIRD_PARTY_NOTICES.txt").write_text("\n".join(lines), encoding="utf-8")
    return len(entries)


if __name__ == "__main__":
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    count = main(*(pathlib.Path(a) for a in sys.argv[1:]))
    print(f"Wrote {count} entries to {pathlib.Path(sys.argv[1]) / 'licenses'}")
