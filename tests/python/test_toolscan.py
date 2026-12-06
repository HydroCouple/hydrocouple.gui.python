# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""Tests of the tool catalog (``python -m swmmvis._toolscan``) on the bundled base runtime.

Run with the base runtime: ``python3 -I -B test_toolscan.py --evidence <folder>``. Each run gets a
new folder with one sub-folder per test holding the tool files it scanned and the scanner's answer.
The scanner must read tools from the syntax tree only: a file whose import would write a marker is
cataloged and the marker never appears. The base runtime must be unchanged afterwards.
"""
import argparse
import datetime
import inspect
import json
import subprocess
import sys
import textwrap
import unittest
from pathlib import Path

from swmmvis import _toolscan, params

ARGS = None
BASE = Path(sys.base_prefix)


def listing(root):
    """Every file under root with its size and modification time."""
    return sorted((str(p), p.stat().st_size, p.stat().st_mtime_ns)
                  for p in Path(root).rglob("*") if p.is_file())


class ToolScanTest(unittest.TestCase):
    """The catalog: what a tool file declares, read without running it."""

    @classmethod
    def setUpClass(cls):
        cls.before = listing(BASE)

    @classmethod
    def tearDownClass(cls):
        after = listing(BASE)
        if after != cls.before:
            changed = sorted(set(after) ^ set(cls.before))[:20]
            raise AssertionError(f"The base runtime changed: {changed}")

    def setUp(self):
        self.folder = Path(ARGS.run) / self.id().rpartition(".")[2]
        self.folder.mkdir(parents=True)

    def write(self, name, text):
        path = self.folder / name
        path.write_text(textwrap.dedent(text), encoding="utf-8")
        return path

    def scan(self, *paths):
        """Run the scanner as SWMMVis does: the base Python, a child process, JSON in and out."""
        request = json.dumps({"files": [str(p) for p in paths]})
        done = subprocess.run([sys.executable, "-I", "-B", "-m", "swmmvis._toolscan"],
                              input=request, capture_output=True, text=True, timeout=60,
                              check=False)
        (self.folder / "answer.json").write_text(done.stdout, encoding="utf-8")
        (self.folder / "stderr.log").write_text(done.stderr, encoding="utf-8")
        self.assertEqual(done.returncode, 0, done.stderr)
        return json.loads(done.stdout)["files"]

    def test_reads_a_tool_without_importing_it(self):
        marker = self.folder / "imported.txt"
        path = self.write("peak.py", f'''\
            """Tools for peaks."""
            from swmmvis import tool, params as p

            open({str(marker)!r}, "w").write("imported")


            @tool(id="peak-flow-summary", title="Peak flow summary…",
                  toolset=["Results"], tags=["results", "statistics"])
            def run(ctx, results: p.Results1D(), nodes: p.Objects("node", multiple=True),
                    threshold: p.Float(0.5, unit="flow")):
                """Summarize peak flows.

                Longer text that is not the description.
                """
                ctx.result_value("Peak", "1")
            ''')
        answer = self.scan(path)[str(path)]
        self.assertFalse(marker.exists(), "the scanner ran the file's code")
        self.assertEqual(answer["errors"], [])
        (tool,) = answer["tools"]
        self.assertEqual(tool["id"], "peak-flow-summary")
        self.assertEqual(tool["function"], "run")
        self.assertEqual(tool["line"], 7)
        self.assertEqual(tool["title"], "Peak flow summary…")
        self.assertEqual(tool["description"], "Summarize peak flows.")
        self.assertEqual(tool["toolset"], ["Results"])
        self.assertEqual(tool["tags"], ["results", "statistics"])
        self.assertFalse(tool["isolated"])
        self.assertIsNone(tool["validate"])
        names = [p["name"] for p in tool["parameters"]]
        self.assertEqual(names, ["results", "nodes", "threshold"])
        results, nodes, threshold = tool["parameters"]
        self.assertEqual(results["type"], "Results1D")
        self.assertEqual(nodes["type"], "Objects")
        self.assertEqual(nodes["category"], "node")
        self.assertTrue(nodes["multiple"])
        self.assertEqual(threshold["type"], "Float")
        self.assertEqual(threshold["default"], 0.5)
        self.assertEqual(threshold["unit"], "flow")
        self.assertEqual(threshold["label"], "threshold")

    def test_defaults_aliases_and_plain_types(self):
        path = self.write("aliases.py", '''\
            import swmmvis as sv
            from swmmvis import tool as make_tool
            from swmmvis.params import Choice, Integer as Count
            import swmmvis.params as kinds


            @make_tool
            def count_things(context, n: Count(3, minimum=1), mode: Choice(["a", "b"]),
                             scale: float = 2.5, name: str = "x", on: bool = True):
                pass


            @sv.tool(tags=["export"], isolated=True, validate=check)
            def write_file(ctx, target: kinds.FileOut("CSV (*.csv)", "out.csv"),
                           when: sv.params.DateTimeRange("2026-01-01T00:00", "2026-01-02T00:00")):
                pass


            def check(values):
                return None


            def not_a_tool(ctx):
                pass
            ''')
        answer = self.scan(path)[str(path)]
        self.assertEqual(answer["errors"], [])
        first, second = answer["tools"]
        self.assertEqual(first["id"], "count-things")
        self.assertEqual(first["title"], "Count things")
        self.assertEqual(first["tags"], ["python"])
        types = {p["name"]: p for p in first["parameters"]}
        self.assertEqual(types["n"]["type"], "Integer")
        self.assertEqual(types["n"]["default"], 3)
        self.assertEqual(types["n"]["minimum"], 1)
        self.assertEqual(types["mode"]["options"], ["a", "b"])
        self.assertEqual(types["mode"]["default"], "a")
        self.assertEqual((types["scale"]["type"], types["scale"]["default"]), ("Float", 2.5))
        self.assertEqual((types["name"]["type"], types["name"]["default"]), ("Text", "x"))
        self.assertEqual((types["on"]["type"], types["on"]["default"]), ("Boolean", True))
        self.assertEqual(second["id"], "write-file")
        self.assertTrue(second["isolated"])
        self.assertEqual(second["validate"], "check")
        target, when = second["parameters"]
        self.assertEqual((target["filter"], target["default"]), ("CSV (*.csv)", "out.csv"))
        self.assertEqual((when["start"], when["end"]), ("2026-01-01T00:00", "2026-01-02T00:00"))

    def test_errors_are_located_and_skip_only_their_tool(self):
        path = self.write("broken.py", '''\
            from swmmvis import tool, params as p

            LIMIT = 3


            @tool(title=LIMIT)
            def computed_title(ctx):
                pass


            @tool()
            def unknown_type(ctx, x: p.Wobble()):
                pass


            @tool()
            def missing_annotation(ctx, x):
                pass


            @tool(tags=["Bad Tag"])
            def bad_tag(ctx):
                pass


            @tool(id="bad.id")
            def bad_id(ctx):
                pass


            @tool()
            def no_context():
                pass


            @tool()
            def good(ctx):
                pass


            @tool(id="good")
            def duplicate(ctx):
                pass


            @tool()
            def bad_category(ctx, x: p.Objects("pipe")):
                pass
            ''')
        answer = self.scan(path)[str(path)]
        self.assertEqual([t["id"] for t in answer["tools"]], ["good"])
        errors = {e["function"]: e for e in answer["errors"]}
        self.assertEqual(sorted(errors), sorted(["computed_title", "unknown_type",
                                                 "missing_annotation", "bad_tag", "bad_id",
                                                 "no_context", "duplicate", "bad_category"]))
        self.assertEqual(errors["computed_title"]["line"], 6)
        self.assertIn("literal", errors["computed_title"]["message"])
        self.assertIn("Wobble", errors["unknown_type"]["message"])
        self.assertIn("x", errors["missing_annotation"]["message"])
        self.assertIn("Bad Tag", errors["bad_tag"]["message"])
        self.assertIn("bad.id", errors["bad_id"]["message"])
        self.assertIn("context", errors["no_context"]["message"])
        self.assertIn("good", errors["duplicate"]["message"])
        self.assertIn("pipe", errors["bad_category"]["message"])

    def test_syntax_error_and_missing_file(self):
        path = self.write("syntax.py", "def broken(:\n")
        missing = self.folder / "missing.py"
        answer = self.scan(path, missing)
        (error,) = answer[str(path)]["errors"]
        self.assertEqual(error["line"], 1)
        self.assertIsNone(error["function"])
        self.assertEqual(answer[str(path)]["tools"], [])
        (error,) = answer[str(missing)]["errors"]
        self.assertIn("cannot be read", error["message"])

    def test_signatures_match_swmmvis_params(self):
        """The scanner's table of types is the one swmmvis.params defines."""
        defined = {name for name, value in vars(params).items()
                   if inspect.isclass(value) and issubclass(value, params.Parameter)
                   and value is not params.Parameter}
        self.assertEqual(defined, set(_toolscan.SIGNATURES))
        for name, positional in _toolscan.SIGNATURES.items():
            signature = inspect.signature(getattr(params, name))
            expected = [(k, v.default) for k, v in signature.parameters.items()
                        if v.kind is inspect.Parameter.POSITIONAL_OR_KEYWORD]
            self.assertEqual(expected, positional, name)
            keywords = [(k, v.default) for k, v in signature.parameters.items()
                        if v.kind is inspect.Parameter.KEYWORD_ONLY]
            self.assertEqual(keywords, _toolscan.COMMON, name)

    def test_decorator_keeps_the_function_callable(self):
        from swmmvis import tool

        @tool(id="twice", tags=["math"])
        def twice(ctx, x: params.Float(1.0)):
            return 2 * x

        self.assertEqual(twice(None, 4.0), 8.0)
        info = twice.__swmmvis_tool__
        self.assertEqual((info.id, info.tags), ("twice", ("math",)))


def main():
    global ARGS
    parser = argparse.ArgumentParser()
    parser.add_argument("--evidence", required=True)
    ARGS, rest = parser.parse_known_args()
    stamp = datetime.datetime.now(datetime.UTC).strftime("%Y%m%dT%H%M%S.%fZ")
    ARGS.run = str(Path(ARGS.evidence) / "runs" / stamp)
    Path(ARGS.run).mkdir(parents=True)
    with open(Path(ARGS.run) / "unittest.log", "w", encoding="utf-8") as log:
        runner = unittest.TextTestRunner(stream=_Tee(log, sys.stderr), verbosity=2)
        result = unittest.main(argv=[sys.argv[0], *rest], testRunner=runner, exit=False).result
    print(f"Evidence: {ARGS.run}")
    sys.exit(0 if result.wasSuccessful() else 1)


class _Tee:
    """Writes to the run's log and to stderr."""

    def __init__(self, *streams):
        self.streams = streams

    def write(self, text):
        for stream in self.streams:
            stream.write(text)

    def flush(self):
        for stream in self.streams:
            stream.flush()


if __name__ == "__main__":
    main()
