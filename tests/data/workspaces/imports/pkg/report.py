# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""A script inside a package: relative imports work, as with `python -m pkg.report`."""
import json

import common
from swmmvis import current_run

from . import util
from .util import NAME

record = {"util": util.NAME, "name": NAME, "common": common.NAME, "module": __name__,
          "package": __package__}
print("package:", record)
(current_run().outputs / "package.json").write_text(json.dumps(record), encoding="utf-8")
