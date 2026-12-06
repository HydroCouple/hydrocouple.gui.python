# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""The editor's language server: ``python -I -B -m swmmvis._lsp --cache <folder>``.

Runs jedi-language-server over standard input and output with jedi's and parso's caches in
``<folder>`` instead of the user's cache folder. The editor runs it with the base runtime's Python
and points jedi at the workspace's environment through the ``workspace.environmentPath``
initialization option.
"""
import sys


def main(argv):
    if len(argv) != 2 or argv[0] != "--cache":
        print("usage: python -m swmmvis._lsp --cache <folder>", file=sys.stderr)
        return 2
    import jedi

    jedi.settings.cache_directory = argv[1]
    from jedi_language_server.cli import cli

    sys.argv = [sys.argv[0]]
    return cli()


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
