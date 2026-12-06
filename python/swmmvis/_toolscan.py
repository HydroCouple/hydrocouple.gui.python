# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Caleb Buahin. All rights reserved.
"""The tool catalog: what tool files declare, read from their syntax tree without running them.

``python -I -B -m swmmvis._toolscan`` reads ``{"files": [path, ...]}`` as JSON from standard input
and writes ``{"files": {path: {"tools": [...], "errors": [...]}}}``. A tool is a module-level
function decorated with :func:`swmmvis.tool`; its arguments and its parameters'
:mod:`swmmvis.params` annotations are read with :func:`ast.literal_eval`. Nothing in a scanned
file is imported or run, so tool discovery runs no code from a workspace or an environment.

Each tool is a JSON object: ``function``, ``line`` (its decorator's line), ``id``, ``title``,
``description``, ``toolset``, ``tags``, ``isolated``, ``validate`` (a function name or null) and
``parameters`` (``name``, ``type``, ``label``, ``help`` and the type's own options). Each error has
``line``, ``function`` (null for the whole file) and ``message``; a tool with an error is left out.
Uses the standard library only.
"""
import ast
import datetime
import json
import re
import sys

CATEGORIES = ("node", "link", "subcatchment", "gage")
# Keyword-only arguments every parameter type takes, with their defaults.
COMMON = [("label", None), ("help", "")]
# Each type's positional-or-keyword arguments with their defaults, as in swmmvis.params.
SIGNATURES = {
    "Session": [],
    "Objects": [("category", "node"), ("multiple", False)],
    "Layer": [],
    "Results1D": [],
    "Results2D": [],
    "FileIn": [("filter", "")],
    "FileOut": [("filter", ""), ("default", "")],
    "FolderIn": [],
    "FolderOut": [("default", "")],
    "Float": [("default", 0.0), ("minimum", None), ("maximum", None), ("unit", ""),
              ("decimals", 3)],
    "Integer": [("default", 0), ("minimum", None), ("maximum", None)],
    "Boolean": [("default", False)],
    "Text": [("default", "")],
    "Choice": [("options", ()), ("default", None)],
    "DateTimeRange": [("start", None), ("end", None)],
    "TimeSeriesName": [("default", "")],
}
# Plain annotations with a literal default.
PLAIN = {"float": "Float", "int": "Integer", "bool": "Boolean", "str": "Text"}
TOOL_ARGUMENTS = ("id", "title", "description", "toolset", "tags", "isolated", "validate")
ID = re.compile(r"^[A-Za-z0-9][A-Za-z0-9_-]{0,63}$")
TAG = re.compile(r"^[a-z][a-z0-9]*(-[a-z0-9]+)*$")


class Refusal(Exception):
    """A tool that cannot be cataloged; the message says why."""


def literal(node, what):
    try:
        return ast.literal_eval(node)
    except (ValueError, TypeError, SyntaxError, RecursionError):
        raise Refusal(f"{what} must be a literal (a number, string, list, True, False or "
                      f"None), not {ast.unparse(node)!r}") from None


class Names:
    """What the module's top-level imports call swmmvis, its tool decorator and its types."""

    def __init__(self, module):
        self.swmmvis = set()  # names bound to the swmmvis package
        self.tool = set()     # names bound to swmmvis.tool
        self.params = set()   # names bound to swmmvis.params
        self.types = {}       # local name -> type name, from `from swmmvis.params import X`
        for node in module.body:
            if isinstance(node, ast.Import):
                for alias in node.names:
                    if alias.name == "swmmvis":
                        self.swmmvis.add(alias.asname or "swmmvis")
                    elif alias.name == "swmmvis.params":
                        (self.params if alias.asname else self.swmmvis).add(
                            alias.asname or "swmmvis")
            elif isinstance(node, ast.ImportFrom) and node.level == 0:
                for alias in node.names:
                    local = alias.asname or alias.name
                    if node.module == "swmmvis" and alias.name == "tool":
                        self.tool.add(local)
                    elif node.module == "swmmvis" and alias.name == "params":
                        self.params.add(local)
                    elif node.module == "swmmvis.params":
                        self.types[local] = alias.name

    def is_tool(self, node):
        """Whether a decorator expression (without its call) is swmmvis.tool."""
        if isinstance(node, ast.Name):
            return node.id in self.tool
        return (isinstance(node, ast.Attribute) and node.attr == "tool"
                and isinstance(node.value, ast.Name) and node.value.id in self.swmmvis)

    def type_of(self, node):
        """The swmmvis.params type an annotation's callee names, or None."""
        if isinstance(node, ast.Name):
            return self.types.get(node.id)
        if not isinstance(node, ast.Attribute):
            return None
        owner = node.value
        if isinstance(owner, ast.Name) and owner.id in self.params:
            return node.attr
        if (isinstance(owner, ast.Attribute) and owner.attr == "params"
                and isinstance(owner.value, ast.Name) and owner.value.id in self.swmmvis):
            return node.attr
        return None


def first_paragraph(text):
    paragraph = []
    for line in (text or "").strip().splitlines():
        if not line.strip():
            break
        paragraph.append(line.strip())
    return " ".join(paragraph)


def number(value):
    return isinstance(value, (int, float)) and not isinstance(value, bool)


def check_parameter(entry):
    """Refuse options that cannot make a field."""
    kind, name = entry["type"], entry["name"]

    def refuse(text):
        raise Refusal(f"parameter {name}: {text}")

    if not (entry["label"] is None or isinstance(entry["label"], str)):
        refuse("label must be a string")
    if not isinstance(entry["help"], str):
        refuse("help must be a string")
    if kind == "Objects":
        if entry["category"] not in CATEGORIES:
            refuse(f"category {entry['category']!r} is not one of {', '.join(CATEGORIES)}")
        if not isinstance(entry["multiple"], bool):
            refuse("multiple must be True or False")
    elif kind in ("Float", "Integer"):
        valid = number if kind == "Float" else (
            lambda v: isinstance(v, int) and not isinstance(v, bool))
        for key in ("default", "minimum", "maximum"):
            if entry[key] is not None and not valid(entry[key]):
                refuse(f"{key} must be {'a number' if kind == 'Float' else 'a whole number'}")
        if entry["default"] is None:
            refuse("default must be given")
        low, high = entry["minimum"], entry["maximum"]
        if (low is not None and entry["default"] < low) or (
                high is not None and entry["default"] > high):
            refuse("default is outside minimum and maximum")
        if kind == "Float":
            if not isinstance(entry["unit"], str):
                refuse("unit must be a string")
            if not (isinstance(entry["decimals"], int) and 0 <= entry["decimals"] <= 10):
                refuse("decimals must be a whole number from 0 to 10")
    elif kind == "Boolean":
        if not isinstance(entry["default"], bool):
            refuse("default must be True or False")
    elif kind == "Choice":
        options = entry["options"]
        if not (isinstance(options, (list, tuple)) and options
                and all(isinstance(o, str) for o in options)):
            refuse("options must be a non-empty list of strings")
        entry["options"] = list(options)
        if entry["default"] is None:
            entry["default"] = options[0]
        elif entry["default"] not in options:
            refuse(f"default {entry['default']!r} is not one of the options")
    elif kind == "DateTimeRange":
        times = []
        for key in ("start", "end"):
            if entry[key] is None:
                continue
            try:
                times.append(datetime.datetime.fromisoformat(entry[key]))
            except (TypeError, ValueError):
                refuse(f"{key} must be an ISO date-time such as '2026-01-01T00:00'")
        if len(times) == 2 and times[0] >= times[1]:
            refuse("start must be before end")
    else:
        for key, default in SIGNATURES[kind]:
            if isinstance(default, str) and not isinstance(entry[key], str):
                refuse(f"{key} must be a string")


def parameter(names, argument, python_default):
    """The catalog entry of one annotated parameter."""
    name = argument.arg
    annotation = argument.annotation
    if annotation is None:
        raise Refusal(f"parameter {name} needs a swmmvis.params annotation")
    if isinstance(annotation, ast.Name) and annotation.id in PLAIN and annotation.id not in \
            names.types:
        kind = PLAIN[annotation.id]
        entry = {"name": name, "type": kind, "label": name, "help": ""}
        entry.update(SIGNATURES[kind])
        if python_default is not None:
            entry["default"] = literal(python_default, f"the default of {name}")
        check_parameter(entry)
        return entry
    call = annotation if isinstance(annotation, ast.Call) else None
    kind = names.type_of(call.func if call else annotation)
    if kind is None:
        raise Refusal(f"parameter {name} needs a swmmvis.params annotation, not "
                      f"{ast.unparse(annotation)!r}")
    if kind not in SIGNATURES:
        raise Refusal(f"parameter {name}: swmmvis.params has no type {kind}")
    positional = SIGNATURES[kind]
    values = dict(positional)
    values.update(COMMON)
    if call:
        if len(call.args) > len(positional):
            raise Refusal(f"parameter {name}: {kind} takes at most {len(positional)} "
                          f"positional argument(s)")
        for (key, _), node in zip(positional, call.args):
            values[key] = literal(node, f"parameter {name}: {key}")
        for keyword in call.keywords:
            if keyword.arg not in values:
                raise Refusal(f"parameter {name}: {kind} has no argument "
                              f"{keyword.arg or '**'}")
            values[keyword.arg] = literal(keyword.value, f"parameter {name}: {keyword.arg}")
    entry = {"name": name, "type": kind}
    entry.update(values)
    if isinstance(entry.get("options"), tuple):
        entry["options"] = list(entry["options"])
    check_parameter(entry)
    if entry["label"] is None:
        entry["label"] = name
    return entry


def tool_entry(names, function, decorator):
    """The catalog entry of one decorated function."""
    arguments = {}
    if isinstance(decorator, ast.Call):
        if decorator.args:
            raise Refusal("tool() takes keyword arguments only")
        for keyword in decorator.keywords:
            if keyword.arg not in TOOL_ARGUMENTS:
                raise Refusal(f"tool() has no argument {keyword.arg or '**'}")
            if keyword.arg == "validate":
                if not isinstance(keyword.value, ast.Name):
                    raise Refusal("validate must name a function of this file")
                arguments["validate"] = keyword.value.id
            else:
                arguments[keyword.arg] = literal(keyword.value, f"tool() argument "
                                                                f"{keyword.arg}")
    name = function.name
    tool_id = arguments.get("id", name.replace("_", "-"))
    if not (isinstance(tool_id, str) and ID.match(tool_id)):
        raise Refusal(f"id {tool_id!r} must be letters, digits, '-' and '_' (at most 64), "
                      f"starting with a letter or digit")
    title = arguments.get("title", name.replace("_", " ").strip().capitalize())
    if not (isinstance(title, str) and title.strip()):
        raise Refusal("title must be a non-empty string")
    description = arguments.get("description", first_paragraph(ast.get_docstring(function)))
    if not isinstance(description, str):
        raise Refusal("description must be a string")
    toolset = arguments.get("toolset", [])
    if isinstance(toolset, str):
        toolset = [toolset]
    if not (isinstance(toolset, (list, tuple)) and all(isinstance(t, str) and t.strip()
                                                       for t in toolset) and len(toolset) <= 7):
        raise Refusal("toolset must be a folder name or a list of at most 7 folder names")
    tags = arguments.get("tags", ["python"])
    if not (isinstance(tags, (list, tuple)) and 1 <= len(tags) <= 64):
        raise Refusal("tags must be a list of 1 to 64 tags")
    for tag in tags:
        if not (isinstance(tag, str) and TAG.match(tag) and len(tag) <= 64):
            raise Refusal(f"tag {tag!r} must be lowercase words joined by '-', such as "
                          f"'peak-flow'")
    isolated = arguments.get("isolated", False)
    if not isinstance(isolated, bool):
        raise Refusal("isolated must be True or False")
    args = function.args
    if args.vararg or args.kwarg:
        raise Refusal("a tool cannot take *args or **kwargs")
    positional = args.posonlyargs + args.args
    if not positional:
        raise Refusal("a tool's first parameter is its context (ctx)")
    defaults = [None] * (len(positional) - len(args.defaults)) + list(args.defaults)
    parameters = [parameter(names, a, d) for a, d in zip(positional[1:], defaults[1:])]
    parameters += [parameter(names, a, d) for a, d in zip(args.kwonlyargs, args.kw_defaults)]
    return {"function": name, "line": decorator.lineno, "id": tool_id, "title": title,
            "description": description, "toolset": list(toolset), "tags": list(tags),
            "isolated": isolated, "validate": arguments.get("validate"),
            "parameters": parameters}


def scan_source(source, path):
    """Catalog the tools of one file's text (bytes or str)."""
    try:
        module = ast.parse(source, filename=path)
    except SyntaxError as error:
        return {"tools": [], "errors": [{"line": error.lineno or 0, "function": None,
                                         "message": f"syntax error: {error.msg}"}]}
    names = Names(module)
    tools, errors, ids = [], [], {}
    for node in module.body:
        if not isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef)):
            continue
        decorator = next((d for d in node.decorator_list
                          if names.is_tool(d.func if isinstance(d, ast.Call) else d)), None)
        if decorator is None:
            continue
        try:
            if isinstance(node, ast.AsyncFunctionDef):
                raise Refusal("a tool cannot be an async function")
            entry = tool_entry(names, node, decorator)
            if entry["id"] in ids:
                raise Refusal(f"id {entry['id']!r} is already used by {ids[entry['id']][0]} at "
                              f"line {ids[entry['id']][1]}")
            ids[entry["id"]] = (node.name, decorator.lineno)
            tools.append(entry)
        except Refusal as refusal:
            errors.append({"line": decorator.lineno, "function": node.name,
                           "message": str(refusal)})
    return {"tools": tools, "errors": errors}


def scan_file(path):
    """Catalog the tools of one file."""
    try:
        with open(path, "rb") as file:
            source = file.read()
    except OSError as error:
        return {"tools": [], "errors": [{"line": 0, "function": None,
                                         "message": f"cannot be read: {error.strerror}"}]}
    return scan_source(source, path)


def main():
    request = json.load(sys.stdin)
    answer = {"files": {path: scan_file(path) for path in request.get("files", [])}}
    json.dump(answer, sys.stdout)
    return 0


if __name__ == "__main__":
    sys.exit(main())
