# SWMMVis Automation

Python scripting for SWMMVis, as a plugin built against the installed SWMMVis GUI SDK only.

- Plugin ID: `org.hydrocouple.swmmvis.python`
- Python import name: `swmmvis`; the built-in host module is `_swmmvis`
- License: GPL-3.0-or-later

SWMMVis's installers include the plugin and its Python (see [Installed with SWMMVis](#installed-with-swmmvis)).
The SWMMVis manual's chapter "27 — Automation (Python)" is the user guide; this README is the
reference.

## What it does today

The plugin adds an **Automation** ribbon tab with three groups: **Python** (**Check Python**),
**Scripts and tools** (**Open Script**, **New Tool**, **New Coupling Run**) and **Panels**
(**Workspace**, **Python Console**, **Analysis Toolbox**, each showing and raising its dock). The run
commands (**Run Script**, **Run Interactive**, **Run Isolated**, **Debug**, **Debug Isolated**,
**Stop**) are in the editor's toolbar and the Workspace dock, and stay registered commands. The plugin also adds a **Python
Console** dock (at the bottom, in the tabs of Output), a **Workspace** dock (on the right), editor
tabs and a **Debug** dock (see [Editor](#editor)), Python tools in the Analysis Toolbox
(see [Python tools](#python-tools)) and a **Python** page in Preferences for environments (see
[Environments](#environments)). The docks start hidden until **Panels** shows them; SWMMVis then keeps
where they are. Loading the plugin loads no Python. The first use of a command or of the console:

1. loads the bundled `libpython` and the bridge library beside the plugin;
2. starts the interpreter, isolated from the user's environment, in the default environment,
   never in the base (see [Environments](#environments));
3. reads `ENGINE_ABI_TAG` from `openswmm/_external_engine.py` without importing `openswmm`;
   only if it equals the engine ABI tag in the application's manifest does it import
   `openswmm.engine`;
4. runs the preflight: the marker and `openswmm.engine.abi_tag()` must both equal the manifest's
   tag, and the process must hold exactly one engine image and at most one OpenMP runtime. Engine
   images are counted as the SWMMVis extension conformance test counts them: loaded files whose
   name starts with `libopenswmm.engine.`;
5. has Python call `_swmmvis.write()` to print `openswmm.engine.abi_tag()` to the plugin's Output.

If the preflight fails, Python stays disabled for the session and Output names both values. The
interpreter starts once and is never finalized; later uses reuse it. Python never writes bytecode
into the bundled runtime, which may be signed or read-only: the embedded interpreter has
`write_bytecode` off and isolated runs use `python3 -B`.

Scripts run in one of three modes, one run at a time. Each run prints to its own channel of the
Python Console and to its `stdout.log`; a traceback also goes to the plugin's Output, located at
the script line it came from (Stop's `KeyboardInterrupt` is not):

| Command | Mode | Where it runs | Stop |
|---|---|---|---|
| Run Interactive | `interactive` | the GUI thread, in process | cannot be stopped |
| Run Script | `job` | a worker listed in Simulation Status, in process | `KeyboardInterrupt` at the next bytecode |
| Run Isolated | `isolated` | the bundled `python3` in a child process, on a snapshot of the active model | terminated, killed after 2 s |
| Debug | `job` | as Run Script, under debugpy, pausing at the editor's breakpoints | the pause is released, then `KeyboardInterrupt` |
| Debug Isolated | `isolated` | as Run Isolated, under debugpy, pausing at the editor's breakpoints | terminated, killed after 2 s |

Every run keeps a record in `<workspace>/.swmmvis/runs/<UTC time>-<script name>/` (beside the script when no workspace holds it): `run.json`
(script and its SHA-256, mode, start and end times, status, exit, Python and package versions,
engine ABI tag, application and plugin versions, autosaves, snapshot, last progress),
`stdout.log`, `outputs/` for the script's own files and, for isolated runs, `snapshot/`. Before an
interactive or job run, every project with an open model is autosaved. While a run is active,
`RUNNING` in its folder and the plugin setting `activeRun` mark it; if SWMMVis ends mid-run, the
next start marks the run `crashed` and says so in Output. A script reaches its run with
`swmmvis.current_run()`: `.folder`, `.outputs`, `.mode`, `.snapshot` and `.progress(fraction,
text)`.

The **Python Console** dock shows its channels as tabs: **REPL** first, then one per run,
**Problems (N)** with the open files' problem count, `env:<name>` per environment and
`language-server`. The REPL (`code.InteractiveConsole`, on the GUI thread): type a statement and
press Return; a statement that needs more lines shows the `... ` prompt, and Up and Down walk the
input history. REPL input keeps no run record.

Scripts use `swmmvis`:

```python
from swmmvis import app
inst = app.active_instance()

with inst.solver(read=True) as s:                  # read lease; a guarded openswmm.engine.Solver
    crest = s.links["W1"].weir.crest_height

with inst.native_edit("Raise weir crests") as s:   # one undo step; map, properties and tables refresh
    for name in inst.selection.links:
        s.links[name].weir.crest_height = 1.2

snap = inst.snapshot()                             # reviewable .inp
with snap.solver() as s:                           # an ordinary private Solver
    for _ in s.steps(): ...

run = inst.run(interactive=False)                  # shows in Simulation Status
run.wait()
res = run.results()                                # openswmm.engine.Results
app.plots.time_series(inst, "node", "J1", "depth")
```

- `inst.solver(read=True)` lends the live engine for the `with` block. The bindings' catalog
  (`openswmm/engine/catalog.json`) guards it: setting anything, methods whose catalog effect is
  `write`, `structural` or `file`, uncatalogued public methods and private members raise
  `swmmvis.ReadOnlyError`. The guard prevents mistakes; it is not a sandbox.
- `inst.native_edit(label)` lends the engine for one edit: a clean exit commits it as one undo
  step named `label`; an exception rolls it back.
- Inside either block, do not wait for runs or events; `run.wait()` refuses there.
- Every call reaches SWMMVis through `_swmmvis.call(method, arguments)` (JSON in and out) and runs
  on the GUI thread; a job's call waits while the GUI thread answers it.
- A job cannot borrow the live engine: `inst.solver()` and `inst.native_edit()` raise
  `swmmvis.GuiThreadError` there. A job changes the model with `inst.apply(label, fn)`, which
  calls `fn(solver)` on the GUI thread inside `native_edit(label)` and returns its result.
- An isolated run has no `swmmvis.app`; it opens `current_run().snapshot` with an ordinary
  `openswmm.engine.Solver`.
- The bundled `openswmm` is the external-engine build: it uses SWMMVis's engine and has no legacy
  packages. Importing `openswmm.output`, `openswmm.solver` or `openswmm.legacy` raises an
  ImportError that names `openswmm.engine.Results` and `openswmm.engine.Solver` instead.

## Layout of a build

```
<build>/plugins/gui/
  libswmmvis_python.so              the plugin (SDK and Qt only; no Python link)
  swmmvis_python/
    libswmmvis_python_bridge.dylib  the only code that links CPython
    python/                         the base runtime: CPython 3.13, NumPy, PySide6, ruff, debugpy, jedi-language-server, openswmm, swmmvis
    licenses/                       the license texts of everything in the runtime (see Base runtime)
    constraints.txt                 the protected packages, pinned to the base's versions
    wheels/                         the protected wheels, for environments installing offline
```

`swmmvis` is pure Python (`python/swmmvis/`); the build copies it into the runtime's
site-packages with a minimal dist-info and compiles its bytecode, so running scripts never writes
into the runtime.

The host scans plugin folders without descending into subfolders, so it never probes the
runtime's libraries.

### Installed with SWMMVis

SWMMVis's own build fetches and builds this plugin against its SDK (`SWMMVIS_BUNDLE_PYTHON_PLUGIN`
and `cmake/FetchSwmmvisAutomation.cmake` in openswmm.gui), and its installers carry it:

| Platform | Plugin | Runtime | Licenses |
|---|---|---|---|
| macOS | `SWMMVis.app/Contents/MacOS/plugins/gui/` | `SWMMVis.app/Contents/Resources/swmmvis_python` | `SWMMVis.app/Contents/Resources/licenses/openswmm.gui.python` |
| Windows, Linux | `plugins/gui/` beside the executable | `plugins/gui/swmmvis_python` | `share/licenses/openswmm.gui.python` under the installation |

The plugin looks for its runtime beside itself first, then, in a macOS application bundle, in
`Contents/Resources/swmmvis_python`: in `Contents/MacOS`, `codesign --deep` takes the runtime's
dotted folders (`python3.13`, `tk9.0`) for bundles and refuses to sign. SWMMVis signs each of the
runtime's Mach-O files before it signs the bundle. With a real signing identity, SWMMVis and the
runtime's executables get an entitlement that disables library validation, so that Python modules
users install into their environments load.

## Environments

An environment is a `venv` made from the base that sees the base's packages and adds the user's
own. `python3 -I -B -m swmmvis._envtool` (run by the base interpreter) creates, checks, repairs,
clones and removes environments and runs pip in them (`list`, `pip`, `sync`, `export`):

- Each environment's `pip.conf` (`pip.ini` on Windows) applies `constraints.txt` and looks in
  `wheels/`, so pip cannot replace `openswmm`, `swmmvis`, `numpy`, `pip`, `ruff`, `debugpy` or
  `jedi-language-server`, from SWMMVis or from a terminal. `--offline` gives pip `--no-index`. Creating an environment never uses the network.
- `status` prints JSON: **Ready**, **Needs sync** (a line of the given requirements file is not
  satisfied), **Incompatible** (a protected package is shadowed in the environment, openswmm names
  another engine ABI, or a foreign Qt binding is importable) or **Broken** (not made from this
  base, or its Python does not start), with the reasons. The check runs the environment's Python
  with `-S` and reads dist-info and the openswmm marker as text: no package code runs.

**Python never runs in the base.** The base is the read-only template environments are made from:
running scripts, the console or tools in it could write into the shipped, signed runtime (a script
that runs `pip` with `sys.executable`, for example). The base's interpreter runs only SWMMVis's own
tooling (`_envtool`, the tool scan and the language server), always with `-I -B`, so it writes
nothing; jedi analyzes in the environment. When nothing else is chosen, the first use makes the
environment `default` from the base (a `venv` without pip, well under a second) and starts there.

In SWMMVis, **Preferences ▸ Python** lists the base and the environments by name, status (green,
amber or red), reason and folder; the default and the one Python runs in carry "default" and
"running" chips. It makes
(**Create…**), clones, checks, repairs and removes environments (removing deletes the folder, after
a question) and, under **Packages**, installs, upgrades, uninstalls or lists packages. New environments go to
`<application data>/python/envs/<name>` unless another empty folder is chosen. On Windows they go
to `%LOCALAPPDATA%\SWMMVis\envs\<name>`, a shorter folder, because a Windows path stops at 260
characters unless long paths are turned on; there the Create dialog also shows the folder's
length, and says how to turn long paths on while they are off. The environment
variable `SWMMVIS_PYTHON_ENVIRONMENTS` moves that folder (the in-app tests use their run folder). Each operation is a
job that runs `_envtool` in the base interpreter; its output goes to the environment's Python
Console channel (`env:<name>`) and, when it ends, to
`<environment>/.swmmvis/logs/<UTC time>-<operation>.log`.
One operation runs at a time. When SWMMVis works offline, pip gets `--offline`. pip gets the
proxy SWMMVis itself uses for the package index (`HTTP_PROXY` and `HTTPS_PROXY`, or `ALL_PROXY`
for SOCKS5, from the SDK's `IProcessNetworkSettings`; never a password); with an older SWMMVis it
keeps the proxy variables SWMMVis started with. Each operation's first line says which. pip reads
the environment's own configuration: `PIP_CONFIG_FILE` is not passed on. Opening the page checks the
environments not checked in this session.

**Start Python in** on the same page (applied by OK or Apply) chooses the default environment:
`default` (listed first, made on first use) or a registered one, never the base;
once Python has started, a note says that a new choice takes effect after a restart.
Python starts at first use in the environment the first open project's workspace names, else in
the default, else in `default`: the embedded interpreter's executable is the environment's
`python`, so `sys.prefix`, `sys.path` (the environment's packages first, then the base's) and
`sys.executable` are the environment's, and `multiprocessing` starts the environment's `python`.
Isolated runs use the same `python`, except that a workspace's scripts use the workspace's
environment; `run.json` records `environment` (name and folder). If the chosen environment's folder
is not an environment made from this base, Python starts in `default` and Output says why; if
`default` cannot be made either, Python does not start (it is disabled with the reason). A
workspace cannot be bound to the base. Python starts once per session: choosing another default after it has started shows a
**Restart SWMMVis** message and an Output warning, and the change takes effect at the next start.
The registry and the default are the plugin settings `environments` and `defaultEnvironment`.

The status bar shows **Python 3.13 · environment `<name>`**, before Engine: before Python starts,
the environment it will start in, with a tooltip saying it has not started; once it runs, the
environment it runs in. When a new default needs a restart, the tooltip says so and names it. The
item needs SDK 1.13's `IStatusBarItems`; an older SWMMVis shows no item.

## Workspaces

A workspace is a folder of scripts. The **Workspace** dock lists:
- each open project's workspace, `<project folder>/scripts` unless the project names another;
- the user's own, `<application data>/python/workspace`;
- folders added with **Add Folder…**.

For the chosen workspace it shows, top to bottom:
- whether it is trusted, with **Add Folder…**, **Stop Trusting** and **More** (Remove, Refresh);
- its environment with a status chip (Ready, Needs sync, …); below it the details with **Check**
  and **Sync** (Sync installs the workspace's `requirements.txt`, and is the accent button while
  a check has found packages missing);
- **FILES**: the folder's files, without `__pycache__` and names starting with a dot. **Open**, or
  a double-click, opens a file by its kind: a text file (`.py .txt .json .toml .cfg .ini .yaml
  .yml .md .csv`) in the editor, a model (`.inp`) or project (`.oswp`) in SWMMVis as File ›
  Open does, any other file with the system's usual application. **Run**, **Run Interactive**,
  **Run Isolated** and **Debug** (as a job) are for Python files. The context menu adds **Debug
  Isolated**, **New File…**, **New Folder…**,
  **Rename…**, **Delete…** (to the Trash, after asking; never deleted outright), **Copy Path** and
  **Reveal in Finder** (Show in Explorer, Open Containing Folder). These stay inside the
  workspace: a name cannot contain `/` or `\`;
- **RUN CONFIGURATIONS**: a row per configuration, with its own **Run** (**Attach** or **Detach**
  for a participant).

A workspace's optional `swmmvis-workspace.json` holds:
- a `name`;
- an `environment`;
- `runs`, a list of `{"name", "script", "mode", "arguments"}`. `script` is relative to the folder, `mode` is `job`, `interactive` or `isolated`, and `arguments` become `sys.argv[1:]` and are recorded in `run.json`.

**Binding.** A workspace uses the environment it is bound to, else the json's `environment`, else the default:
- A project workspace's binding is saved in the `.oswp` as `{"folder", "environment"}`.
- The user workspace's and added folders' bindings are the plugin setting `workspaceEnvironments`.

**Trust.** A workspace's scripts run, and its requirements install, only after the user trusts it with the dock's banner:
- Until then, a run of one of its scripts is refused before Python starts, and Output says why. Sync is refused too.
- Trust is the plugin setting `trustedWorkspaces`, a list of canonical folder paths. It is kept by the user, never by the project, so a project from elsewhere arrives untrusted.
- The user workspace is always trusted.
- A script outside every workspace runs as before, because the user chose that file.

**Imports.** During every run (a job, an interactive or isolated run, a cell or selection, a tool, a
coupling or participant driver), `sys.path` starts with the script's folder, then, for a script in a
package, the folder that holds the package, then the workspace's folder. The earlier `sys.path`
comes back when the run ends. So:
- a script imports the modules beside it (`import helper`) and those at the workspace's top
  (`import common`);
- a script in a package runs as that package's module, as `python -m pkg.script` would, so
  `from . import util` works. A package is a folder with `__init__.py`, as is each folder above it
  up to the workspace's folder. The workspace's folder is never part of a package, and a folder
  whose name is not a Python name makes no package;
- a relative import in a script outside a package fails as in plain Python, and Output says to import
  by name or add `__init__.py`;
- the workspace's modules are read again for each run, so an edit to a helper counts in the next run.
  Modules of SWMMVis's Python and of environments are not.

A participant driver gets this path while it loads. Imports inside its step calls see `sys.path` as
it is then, so import at the top of the driver.

## Editor

A Python file opens in an editor tab from **Open Script**, the Workspace dock, or a double-click on
a located line in Output (it opens at that line). The tab belongs to the model of the project
whose workspace holds the file, else to the active model. The project saves the tab with the
file, the cursor and the scroll, and the tab returns when the project opens. A file already open
shows its tab. If a model closes with unsaved changes in a tab, Output says so, and opening the
file again shows the unsaved text.

The editor has line numbers, the current line, bracket matching, auto-indent, Tab as four spaces,
comment toggle (Ctrl+/), find and replace (Ctrl+F) and go to line (Ctrl+L). Highlighting covers
keywords, builtins, strings, comments, numbers, decorators and `# %%` cell markers. Its colors
follow the SWMMVis theme. A status line under the text shows the cursor's line and column and what
Save does ("Ln 4, Col 2 · formats and lints on save").

**Save** (Ctrl+S in the editor):
1. formats the file with `ruff format`, as one undo step;
2. writes the file;
3. checks it with `ruff check`. Problems are underlined, marked in the margin, and listed in the
   Python Console's **Problems** channel.

ruff is the base runtime's own binary, run in the file's folder, so the workspace's
`ruff.toml` or `pyproject.toml` applies. **Format on save** and **Lint on save** in
Preferences ▸ Python editor turn them off (plugin settings `formatOnSave` and `lintOnSave`).

The editor's toolbar runs code:
- **Run** (F5), **Run Interactive** and **Run Isolated** save the file first, then run it as the
  ribbon's commands do.
- **Debug** runs the file as a job under the debugger, **Debug Isolated** isolated (below).
- **Run Cell** (Ctrl+Return) runs the `# %%` cell around the cursor.
- **Run Selection** (Ctrl+Shift+Return) runs the selected lines, or the cursor's line.

Cells and selections run on the GUI thread in the Python Console's namespace, so they share names
with each other and with the REPL. A traceback gives the file's line numbers. Each one has a run
record like a script's, with the code in `cell.py` and `cell` (`origin`, `firstLine`, `sha256`) in
`run.json`. The record is kept in the file's workspace, or in the user workspace for a file outside
every workspace. A file of an untrusted workspace does not run.

**Debugging.** A click in the margin sets a breakpoint on that line (a red dot), and another
click clears it. Breakpoints are the user's, kept in the plugin setting `breakpoints` by file,
and every tab of a file shows them. **Debug** (in the editor's toolbar, the Workspace dock and the
`debug-job` command) runs the file as a job, as Run Script does, with debugpy inside SWMMVis's own
interpreter; **Debug Isolated** (the toolbar, the Workspace dock's context menu and the
`debug-isolated` command) runs it isolated, as Run Isolated does. Either way the plugin starts
debugpy's adapter from SWMMVis's own Python, and the job's worker or the child connects to it
before the script runs, so a breakpoint on the first line holds. While the run is paused, the file
is opened at the paused line, which is marked with an arrow and highlighted, and the toolbar shows
**Continue** (F9), **Step Over** (F8), **Step Into** (F7) and **Step Out** (Shift+F8). A
breakpoint debugpy could not bind is drawn hollow while the session lasts. **Stop** ends a paused
run as it ends any run of its mode; a paused job is released first, then interrupted. The record's
`run.json` gains `debug` (`transport` `adapter` and the `port`). The debugger's own messages go to
the Python Console's `debugger` channel. Setting `debugJustMyCode` (default on) keeps stepping out
of library code. One debug session runs at a time. A debugged job's thread is named Job in the
dock. The GUI thread is never traced, so a breakpoint inside a callable the script sends there
with `inst.apply` does not pause: the callable runs, and the run's console and Output say so once
per function. Interactive runs cannot be debugged: they hold the window, which a pause would
freeze. When a debugged job ends the plugin disconnects, debugpy is disposed in SWMMVis's
interpreter, and the next debugged job attaches afresh; a plain job runs through, breakpoints or
not.

The **Debug** dock sits behind the Workspace on the left, hidden until a session pauses, and
hides again when the session ends (View ▸ Debug shows it at any time). It has the state line
("Paused in compute, line 9 of debug_probe.py (thread MainThread)"), **CALL STACK** (the paused
thread's frames, top first: Function, Line, File; choosing a frame shows its variables and opens
its line in the editor while the paused mark stays where execution is), **VARIABLES** (the
selected frame's scopes, Locals expanded; a value's children are fetched from debugpy once, when
it is expanded; debugpy's groups such as "special variables" and "function variables" appear as
it sends them) and **EVALUATE** (an expression evaluated in the selected frame in the REPL's
context, so it may have effects; answers above the line, history on Up and Down; an error is one
line, "error: NameError: …").

**Language features** come from jedi-language-server, one server per workspace:
- completion (on `.`, or Ctrl+Space; Control+Space on macOS);
- hover documentation in the tooltip;
- signature help on `(` and `,`;
- **Go to Definition** (F12). A file inside SWMMVis's own Python opens read-only.
- **Rename** (F2). It is applied only when every change is inside the file's workspace.
- **Organize Imports** (Alt+Shift+O), by `ruff check --select I --fix`.

The server runs in SWMMVis's own Python, so packages installed in an environment cannot break it.
jedi analyzes in the workspace's environment, so completion offers that environment's packages
and the base's, and nothing installed elsewhere. An untrusted workspace gets no language server.
jedi's caches are in `<application cache>/python/jedi`, and its log is the Python Console's
`language-server` channel.

Closing SWMMVis while a script has unsaved changes asks first, naming the files:
- **Save All** saves them (as Save does) and closes. If one cannot be saved, SWMMVis stays open
  and Output says why.
- **Discard** closes without saving.
- **Cancel** keeps SWMMVis open.

The SDK has no close hook, so the plugin watches the main window's close request.

Run Interactive runs on the GUI thread: SWMMVis waits for it, and Stop cannot interrupt it. Use
Run (a job) for anything long.

Before an in-process run, the editor compares environments. When the file's workspace uses another
environment than the one Python runs in, a message box offers:
- **Run Isolated**, in the workspace's environment (whole files only);
- running in Python's environment;
- Cancel.

## Python tools

A Python tool is a function in a file in a workspace's `tools/` folder:

```python
from swmmvis import tool, params as p

@tool(title="Peak flow summary", toolset=["Results"], tags=["results", "statistics"])
def run(ctx, nodes: p.Objects("node", multiple=True), threshold: p.Float(0.5, unit="cms")):
    """Summarize peak flows at nodes."""
    ...
```

- **Where it appears.** The tool is listed in the Analysis Toolbox under **Python tools** › the
  workspace's name › its toolset, with its tags.
- **Defaults.**
  - The id is the function's name, so `run` here, with `-` for `_`; the toolbox's id is
    `py.<workspace>.<id>`.
  - The title is the function's name in words.
  - The description is the docstring's first paragraph.
  - The tags are `["python"]`.
- **Parameter types.** Every parameter after the first (the run's context) has a type from
  `swmmvis.params`: `Session`, `Objects`, `Layer`, `Results1D`, `Results2D`, `FileIn`, `FileOut`,
  `FolderIn`, `FolderOut`, `Float`, `Integer`, `Boolean`, `Text`, `Choice`, `DateTimeRange` and
  `TimeSeriesName`. A plain `float`, `int`, `bool` or `str` with a default also works.
- **Read, not imported.** SWMMVis reads tools from the file's syntax tree, in a child process of
  its own Python (`python -I -B -m swmmvis._toolscan`), and imports nothing. So the decorator's and
  types' arguments must be literals. Finding tools runs no code from the file and starts no Python
  in SWMMVis.
- **Errors.** A tool that cannot be read is left out, and Output names its file and line.
- **Trust.** Only trusted workspaces have tools. Distrusting a workspace removes its tools.
- **Tool packages.** An installed distribution can add tools: its `entry_points.txt` names modules
  under `[swmmvis.tools]`. The packages are found in the environment Python runs in (or will
  start in) and in SWMMVis's own Python, by reading their dist-info text; nothing is imported.
  - Their tools appear under **Python tools** › the distribution's name, with ids
    `py.<distribution>.<id>`.
  - They run by importing the module, so relative imports work.
  - Their runs record in the trusted workspace of the model's project, else in the user
    workspace; never beside the package.
  - Packages found when SWMMVis starts are listed under SWMMVis Automation in Tools ▸ Plugins.
    One installed later shows its tools at once, and in the Plugins dialog after a restart.
- **Edits.** Saving a tool file updates its tools within a moment; new files add tools and deleted
  files remove them.
- **Panels.** A tool's panel is made only when the tool is first opened (listing tools makes
  none). Under the tool's description it has one field per parameter, each under its label and
  with the parameter's `help` below it:
  - Session: a list of the open models;
  - Objects: names separated by commas, filled from the selection (its help says so), with
    **Use Selection**;
  - Layer: the project's layers;
  - Results1D and Results2D: the model's loaded results, or Browse;
  - files and folders: a path with Browse;
  - numbers: spin boxes with the tool's limits and unit;
  - Boolean: a check box; Choice: a list; DateTimeRange: two UTC date-times;
  - Text and TimeSeriesName: a line.

  Then **Run isolated (separate process)**, checked when the tool says `isolated=True`, chooses
  how the panel runs it; the panel also has **Run**, **Cancel** and **Edit Source**, which opens
  the file at the tool.

### Making tools

- **New Tool** (Automation ribbon) asks for a title. It writes `tools/<title>.py` from a template
  into the open project's trusted workspace (else the user workspace) and opens it. The tool
  appears as soon as the file is written.
- **Save Script as Tool** (in the editor's context menu) writes `tools/<script>_tool.py`. That tool
  runs the script with `runpy`, so the script's `current_run()` is the tool's run.

### Using tools from scripts

`app.tools.run(tool_id, **values)` runs a tool's function in the calling thread and returns its
results, a list of dicts with `kind`, `title` and `value` or `path`.
- **Defaults.** A missing value gets its default: the active model, the selection, or the
  declared default.
- **Where results go.** Inside a tool's run, the results also go to that run's History entry;
  inside a script's run, they only come back to the caller.
- **Outputs.** The tool writes into the caller's outputs folder. Outside any run, it writes into
  the user workspace's `outputs`.
- **Isolated tools.** `isolated=True` applies to the toolbox only; here the tool runs in this
  thread. `app.tools.run` needs SWMMVis, so an isolated run cannot call it.

`app.tools.list()` lists the tools' ids, titles, files and modules.

### Running a tool

**Run** first checks the values the tool cannot do without: an open model, objects that are in
the model, a layer, existing input files and folders, and where to write. Then it runs the tool
as a job, or in its own process when **Run isolated** is checked (as it is for a tool that says
`isolated=True`).

- **Record.** Each run is also an Analysis Toolbox run, with a record in the workspace's
  `.swmmvis/runs/<UTC>-<id>/`. `run.json` gains `tool` (id, file, function, line, parameters) and
  `results`.
- **Loading.** The tool's file is loaded fresh on every run, so edits apply.
- **The context.** The tool's first argument, `ctx`, has:
  - `progress(fraction, text)`;
  - `message(level, text)`;
  - `result_value(title, value)`;
  - `result_file(title, path)` (relative to `ctx.outputs`);
  - `result_layer(title, path)` (added to the model's project);
  - `cancelled`.

  A returned value other than None is published as **Result**.
- **History.** The toolbox's **History** shows each run as a card, newest first: its state,
  progress, results and messages. The tool's panel shows its latest run under **Results** and
  **Messages**. A running card's **Cancel** stops the run: a job gets KeyboardInterrupt, an
  isolated run is ended. Results published before the cancel stay.
- **Outcomes.**
  - A tool's `validate(values)` that returns a reason fails the run with "Invalid input: <reason>".
  - An error fails it with the error, and Output shows the traceback at the tool's line.
  - A posted warning makes the run "Completed with warnings".
- **Isolated runs.** These get `None` for a Session parameter, because no live model is there;
  `ctx.snapshot` is a snapshot of the model instead.

## Coupling runs

A coupling run drives two or more engines in step from a Python script, the driver. It is a run
configuration in `swmmvis-workspace.json`:

```json
{"name": "Exchange", "kind": "coupling", "driver": "coupling/exchange.py",
 "models": {"upstream": "../weir_model.inp", "downstream": "models/receiver.inp"},
 "interval": 300, "parameters": {"outfall": "O1", "cell": 0}, "mode": "isolated"}
```

- **Where to start it.** Each configuration of a trusted workspace is in the Analysis Toolbox
  under **Python tools** › **Coupling**, and in the Workspace dock's run configurations. Either
  one starts it.
- **What it runs on.** Each role's model goes into the run folder's `models/<role>/`: a snapshot
  when the model is open in SWMMVis (unsaved edits included), else a copy of its file.
  `coupling.json` names the roles' files, the interval and the parameters.
- **How it runs.** The driver runs as `__main__`, in its own process by default (`"mode":
  "isolated"`) or as a job. Its current run publishes results as a tool's does. Progress,
  results and Cancel are in History, and `run.json` `progressEvents` keeps each progress update
  as SWMMVis received it.
- **Results.** When the run succeeds, every role's output is a File result in History. The
  `.out` of a role whose model is open in SWMMVis goes onto that model's map, as a finished
  run's results do, so its plots and tables show it. `run.json` `attached` lists them, and
  `attachFailures` says why one was not shown.
- **`swmmvis.coupling`, for drivers.**
  - `config()` gives the roles (`inp`, `rpt`, `out`), `interval` and `parameters`.
  - `solver(role)` makes an ordinary, unopened `openswmm.engine.Solver` on a role's files.
  - `windows(until)` yields the exchange windows and reports progress.

  The driver exchanges through the engine's own API (`advance_to`, `coupling`, `forcing`,
  `split`).
- **New Coupling Run** (Automation ribbon) offers the templates SWMMVis ships:
  - you pick a template and a name;
  - it copies the template to the workspace's `coupling/<name>.py` and adds a configuration with
    the active model as its first role;
  - it opens the driver.

  Fill in the other roles and the parameters in `swmmvis-workspace.json`.
- **The templates** (`swmmvis/templates/coupling/`, listed in its `templates.json`):
  - `external_inflow.py`: a linear reservoir in Python adds its outflow to a node each window
    (`forcing.node_lat_inflow`);
  - `control_loop.py`: each window, a link's setting follows a node's depth
    (`forcing.link_setting`);
  - `split_peers.py`: the engine's native network and surface peers on one 2D model. Their
    receipts need the engine's reviewed-source profile, so this template checks none;
  - `runtime_2d.py`: sources into a model's 2D surface and groundwater, with their receipts (it
    needs the CPU surface solver and an active aquifer);
  - `two_engine_exchange.py`, described below.
- **The template `two_engine_exchange.py`:**
  - an upstream model's outfall (`outfall`) flows onto a downstream 2D surface at cell `cell`;
  - each window, the outfall's net export (its documented `export_receipt`) becomes the surface
    source (its documented `source_receipt`) for the same window;
  - it writes `outputs/receipts.json` and publishes the exported, requested, applied and
    rejected volumes;
  - it fails unless requested equals exported, and requested equals applied plus rejected, to
    1e-9 relative.
  The downstream surface must accept runtime sources: the CPU LOCAL_INERTIAL or DIFFUSIVE_WAVE
  solver.

## Base runtime

`cmake/RuntimePins.cmake` pins every download by URL and SHA-256 for macOS arm64 and x86_64,
Linux x86_64 and Windows x64, with where each platform's runtime keeps `libpython`, its headers,
the interpreter and `site-packages`; `cmake/BaseRuntime.cmake` takes the build's platform:

- CPython 3.13.18 from python-build-standalone release 20261201, `install_only` (relocatable,
  with a shared `libpython` for embedding);
- NumPy 2.5.5: on macOS the `macosx_14_0` wheels, which use Apple's Accelerate and bundle no
  BLAS; on Linux (`manylinux_2_27_x86_64`) and Windows (`win_amd64`) the wheels that bundle
  OpenBLAS (`scipy-openblas64`);
- ruff 0.17.6 (MIT), the platform's wheel: the editor's formatter and linter, a static binary;
- debugpy 1.8.22 (MIT), the pure-Python wheel on every platform: the editor's debugger. Its
  platform wheels need macOS 15 and glibc 2.34, above the runtime's floors, and pydevd runs on
  `sys.monitoring` on 3.12+, so the C speedups are not needed. The wheel's attach-by-pid
  injection helpers (three platforms' binaries, 19 MB) and its cp39 Windows modules are removed
  at staging: the debuggee connects, it is never attached by pid, so the install is pure Python;
- jedi-language-server 0.47.0 (MIT) and the 11 pure-Python wheels pip resolves for it: the
  editor's completion. jedi 0.20.1, parso 0.8.7, lsprotocol 2025.0.0, cattrs 26.2.1, attrs 26.1.0
  and zipp 4.1.2 are MIT; pygls 2.1.1, importlib_metadata 10.2.0 and lazy-importer 0.1.0 are
  Apache-2.0; typing_extensions 4.16.0 is PSF-2.0; docstring-to-markdown 0.17 is
  LGPL-2.1-or-later;
- the engine's external-engine `openswmm` wheel, given with `SWMMVIS_OPENSWMM_WHEEL`. It links
  the engine image the application loads and ships none (`python/scripts/build_external_engine_wheel.py`
  in openswmm.engine).

The build installs the wheels offline into the runtime and fails if the `openswmm` wheel names a
different engine ABI than the SDK. On macOS and Linux it first copies the `openswmm` wheel
without the build machine's library paths (`cmake/strip_wheel_rpaths.py`): absolute `LC_RPATH`s
on macOS, and on Linux `RUNPATH` entries that do not start with `$ORIGIN`, which needs `patchelf`.
The base and `wheels/` get that copy: inside SWMMVis the engine image and its libomp are loaded
before any module needs them. On Linux the runtime's own Tcl/Tk libraries lose
python-build-standalone's `/tools/deps/lib` the same way.
`automation_runtime_pins` checks that every platform's table is complete. CI builds and tests
macOS arm64 and x86_64 and Linux x86_64. On Windows x64 the external-engine wheel does not build
yet: openswmm.engine's `build_external_engine_wheel.py` needs a fix for Windows line endings.

The runtime's `licenses/` folder holds the license texts of everything in it
(`cmake/write_notices.py`):
- the plugin's `LICENSE` and `NOTICE`;
- `LICENSES/LGPL-3.0-only.txt`, which PySide6 and shiboken6 are used under; their wheels carry
  no LGPL text;
- `python/`: CPython's license and those of the libraries linked into it (OpenSSL, Tcl/Tk,
  SQLite and others). The `install_only` archive leaves these out, so the build also downloads
  the same build's full archive (pinned) and reads only `python/PYTHON.json` and
  `python/licenses` from it;
- `packages/<name>-<version>/`: each installed package's license files;
- `THIRD_PARTY_NOTICES.txt`, which names each component, its license and its texts.

The build fails if a third-party package has no license text.

## Build

Requirements: the installed SWMMVis GUI SDK 1.13 with its engine component, the same Qt minor
and compiler as that SDK, and the external-engine `openswmm` wheel for the SDK's engine.

```sh
cmake -S . -B build/release -G Ninja \
  -DCMAKE_PREFIX_PATH="<sdk prefix>;<Qt prefix>" \
  -DSWMMVIS_OPENSWMM_WHEEL=<openswmm-…+abi….whl> \
  -DSWMMVIS_APP=<SWMMVis.app>/Contents/MacOS/SWMMVis \
  -DSWMMVIS_QT_PLATFORM_PLUGINS=<Qt prefix>/plugins/platforms
cmake --build build/release
ctest --test-dir build/release --output-on-failure
```

Point SWMMVis at `build/release/plugins/gui` (Plugins dialog, or `SWMMVIS_GUI_EXTENSION_PATH`).

Each test has one ctest label, its tier:
- `unit`: the plugin's models and controllers without the application or Python, against the fake
  host in `tests/unit/fakes/` (`automation_preflight` and `automation_unit_*`). Seconds;
  `ctest -L unit`.
- `offline`: Python on the base runtime and checks of the sources, without the application:
  `automation_includes`, `automation_runtime_pins`, `automation_runtime_notices`,
  `automation_runtime_rpaths` (macOS and Linux),
  `automation_environments`, `automation_toolscan`,
  `automation_coupling_templates`, `automation_qtguard`, `automation_imports`, and
  `automation_read_guard` when `-DSWMMVIS_ENGINE_IMAGE=<engine library>` names the engine image
  (with the application, it defaults to the application's own).
- `in_app`: the real SWMMVis with this plugin and the test driver (`*_in_app`); registered only
  with `SWMMVIS_APP`.

Without `SWMMVIS_APP`, ctest runs the `unit` and `offline` tiers, as CI does.

## Tests

| Test | What it checks |
|---|---|
| `automation_preflight` | The preflight's marker, tag and image-count rules, image-name matching, the runtime layout. |
| `automation_unit_environment_model` | The default environment is never the base and is `default`, made on first use, when nothing else can be used; the base cannot be chosen or started in. |
| `automation_unit_automation_icons` | Every ribbon and tab glyph draws, in the palette's text and accent, Disabled and Selected as SWMMVis's own icons; a palette change needs no refresh. |
| `automation_unit_console_model` | The REPL channel, channels per run with their titles and lines, the prompt; a worker's lines arrive on the GUI thread in order, and nothing changes before. |
| `automation_unit_workspace_model` | Projects' workspaces, then the user's, then added folders, following projects opening and closing; bindings kept by the project (`.oswp`) or the settings, never the base; trust kept by the user only; run configurations (script, coupling, participant) and their tool ids; new, renamed and trashed files stay inside a workspace. |
| `automation_unit_tool_catalog` | With a scanner answering as `swmmvis._toolscan`: a trusted workspace's tools register as `py.<workspace>.<tool>` with their command and toolset; an untrusted one is not read; reading again renames in place, registers again on new tags and drops a removed tool; errors reach Output once at their line; coupling and participant tools survive a reading; a host without a toolbox is told once. |
| `automation_unit_breakpoints` | `BreakpointModel`: toggle sets and clears lines, persisted in the plugin settings under clean absolute paths and removed when empty; the debugger's verification of lines is transient and separately signaled; a click in a `CodeEdit`'s margin asks for that line and nothing below the text; the breakpoint, unverified-breakpoint and paused-line properties. |
| `automation_unit_debug_adapter` | `DebugAdapter` and `DebugSession` against a fake debugpy over a local socket: replies match requests in any order, `Content-Length` framing survives split and joined reads, errors and the device's end reach the replies; a session initializes, attaches with the listen port and `justMyCode`, sends each file's breakpoints when debugpy is `initialized`, then `configurationDone`, marks unverified lines, follows `stopped` to the paused file and line through `stackTrace`, steps (`next`, `stepIn`, `stepOut`, `continue`), re-sends a file's breakpoints when one is toggled, ends on `terminated` with `disconnect` and goes idle; at a pause the whole stack, the thread's name (`threads`) and the top frame's scopes are read, variables are fetched through the adapter when a node is expanded, `evaluate` runs in the selected frame in the `repl` context (refused at once while nothing is paused), choosing a frame announces its location and replaces the scopes, and resuming forgets all of it; a session destroyed mid-run leaves nothing dangling; an adapter that dies ends the session with the reason in the `debugger` channel; `listening` says when debugpy's adapter has opened its port (`debugpyWaitingForServer`), false before and after the session; a `continued` the session did not ask for ends the pause it shows. |
| `automation_unit_debug_variables` | `DebugVariables`: scopes become the roots with Name, Value and Type columns; a node with a `variablesReference` has children, asked for once when a view expands it and inserted under it, never asked for again; a plain value has none; a failed fetch leaves an empty node; `clear` drops everything and an answer to an earlier request arriving afterwards changes nothing. |
| `automation_unit_python_status` | The status bar's Python item: the base's version as pinned (Windows's `Lib/site-packages` names none), the environment Python will start in (the project's, else the default) or runs in, the restart reason while it runs, why it cannot start. |
| `automation_includes` | Code includes only the SDK, Qt, CPython, engine public C headers, the standard library, loader headers and this repository's headers. |
| `automation_runtime_pins` | Every platform's table in `cmake/RuntimePins.cmake` has every key, https URLs, SHA-256 sums, and a runtime and wheels built for that platform and the pinned Python version; each platform has PySide6 and shiboken6 for every Qt version SWMMVis builds with (6.9.3 and 6.11.1); the debugpy pin is the pure-Python wheel of the pinned version; the PySide6 trim (`cmake/PySide6Keep.cmake`) keeps the same modules and the library they link from each pinned wheel (`tests/data/pyside6-<version>`), never the wheel's own Qt. |
| `automation_runtime_notices` | The runtime's `licenses/` holds `LICENSE`, `NOTICE`, the LGPL-3.0 text and `THIRD_PARTY_NOTICES.txt`. There, every installed package but `swmmvis` has an entry, as do CPython and debugpy, CPython's and OpenSSL's texts are named, and every entry names license files that exist. |
| `automation_runtime_rpaths` | macOS and Linux: no Mach-O or ELF file of the staged runtime, or of the `openswmm` wheel in `wheels/` that environments install, names a build machine's folder, such as the engine install's `lib/` or Homebrew's libomp: no absolute `LC_RPATH`, and no `RUNPATH` or `RPATH` entry that does not start with `$ORIGIN` (read with `readelf`). |
| `automation_first_use_in_app` | The real SWMMVis (`SWMMVIS_APP`) with this plugin and a test driver: no Python before first use; first use starts it, reads the marker, passes the preflight and prints the tag to Output; one engine image, counted the same way by the preflight and by the conformance test's rule; a second use does not restart Python; the run leaves the bundled runtime unchanged. |
| `automation_read_guard` | The read guard on a real borrowed solver (`SWMMVIS_ENGINE_IMAGE`, or the application's engine image; `tests/data/weir_model.inp`): reads, catalog read methods and container reads pass; property sets, write, structural and file methods, uncatalogued and private members, and item assignment are refused; views go stale when the borrow ends. |
| `automation_section4_in_app` | The real SWMMVis opens `tests/data/weir_model.inp`; the driver selects W1 and runs `tests/scripts/section4_example.py` as an interactive run. Checks the script's record (read, edit, snapshot run, run in Simulation Status, results, plot), the model's attributes and revisions after the edit, that the edit is one undo step and that undoing it restores the crest. |
| `automation_modes_in_app` | The real SWMMVis runs the scripts in `tests/scripts/` through the run controller: an interactive run; a job that is refused the live engine, edits with `inst.apply` (one undo step) and reports progress; Stop of a busy job and of a busy isolated run within 1 s; an isolated run on the snapshot; an isolated run that aborts, leaving SWMMVis running and a complete run folder; a left-behind run marked crashed at start; `tests/scripts/argv_probe.py` in each mode with arguments (spaces, quotes, non-ASCII, an empty one) that reach it unchanged as `sys.argv[1:]`, after the script's path, and that `run.json` records. Every run's record is checked. |
| `automation_debug_isolated_in_app` | The real SWMMVis with `tests/data/weir_model.inp` and `tests/scripts/debug_probe.py` in the trusted project workspace, a breakpoint on line 9. A debug run pauses there with the file open and its paused line marked; Step Over pauses at line 10 and the editor follows; Continue finishes the run with `debug.port` in `run.json`, the script's output in `stdout.log`, the debugger idle and the mark cleared. A second debug run paused at the breakpoint is stopped: the child ends within 2.5 s, the record says `stopped` and the debugger is idle. |
| `automation_debug_dock_in_app` | The same model and script. The Debug dock is on the left, titled Debug, hidden, saying "No debug session."; at the pause it shows, behind the Workspace, saying where ("Paused in compute, line 9 of debug_probe.py (thread MainThread)"); the stack is compute 9, main 15, `<module>` 22, listed in the view; Locals is expanded with a = 3, b = 4, total = 7; after Step Over, `items` is expandable, its children (debugpy's groups, `'a'`, `'b'`, `'names'`, `len()`) are fetched once; `total + 1` evaluates to 8, `items['names']` to `['x', 'y']`, `nosuch` to one error line naming NameError; choosing the `main` frame moves the editor to line 15 while the paused mark stays at 10, and its Globals name `compute`; after Continue the run succeeds, the dock hides, the stack and variables are empty and the state line says "No debug session." again. |
| `automation_debug_module` | `swmmvis._debug` on the base runtime, with no SWMMVis and no debugger: an excluded thread carries pydevd's own daemon-thread marks; an included daemon thread counts for pydevd's alive check (`PyDB.has_user_threads_alive`), so a job's worker keeps a session alive; `breakpoint_lines` names a function's own lines only; nothing is active before a session and the GUI-callback note stays silent. |
| `automation_debug_job_in_app` | The real SWMMVis with `tests/data/weir_model.inp` and `tests/scripts/debug_job_probe.py`, a breakpoint on line 13. A debug job pauses there on a worker named Job while a 50 ms timer keeps ticking on the GUI thread and the pause holds for a second; Locals are a = 3, b = 4, total = 7; Continue finishes the run with `debug.transport` `adapter` and a port in `run.json` and the script's output in `stdout.log`. A plain job afterwards runs through unpaused. A second debug job paused at the breakpoint is stopped within a second, and its record says `stopped`. A run with a breakpoint inside the callable it sends to the GUI thread with `inst.apply` never pauses: the edit is applied and `stdout.log` says the breakpoint at line 19 does not pause. |
| `automation_environments` | `swmmvis._envtool` on the base runtime, offline (`--no-index`, an unreachable proxy): a new environment is Ready and imports the base's openswmm; pip refuses another openswmm; the base's ruff is pinned, formats and lints from standard input without a cache folder, and pip refuses another ruff; debugpy is pinned, in `wheels/`, importable from the base in a new environment, and pip refuses another; numpy forced in with pip's configuration bypassed is Incompatible, as is an importable PyQt6; a moved base is Broken until repaired; clone, sync (Needs sync before), export, list, refusal to uninstall a protected package, remove only of environments; the base runtime is unchanged. |
| `automation_environments_in_app` | The real SWMMVis with the plugin's environment model and controller: an environment made through the controller is Ready, with its output in its console channel and a `create` log; a wheel installs into it; before first use a new default asks for no restart; the first run, a job of `tests/scripts/env_probe.py`, runs in the environment (`sys.prefix`, a package only it has, a spawn pool of two workers) and `run.json` names it; a second environment with numpy forced in is Incompatible with the reason; a new default after first use shows the restart message, sets the restart flag and warns in Output, and going back clears it; the status bar item reads "Python 3.13 · environment base" before Engine before Python starts, then "… alpha" once alpha is the default and while Python runs there, its tooltip saying first that Python has not started, then where it runs, then naming beta while that choice needs a restart; with SWMMVis's own proxy set to an unreachable `127.0.0.1:9`, an install from the index goes through that proxy; with SWMMVis offline, the same install uses `--offline` and never tries the proxy, and a wheel file still installs; Preferences ▸ Python shows the three rows with their status, laid out as the design's page (columns Name, Status, Reason, Folder; the base Ready, "Shipped with SWMMVis, read-only"; "(active)" on alpha only; the heading; Create…, Clone…, Check, Repair, Remove… and Packages apart; Start Python in with "Applied by OK or Apply." and `base`; the restart note while Python runs; the Editor group with Format on save and Lint on save; the pip note); remove deletes the folder and the entry. The plugin's settings and the offline switch are put back afterwards. |
| `automation_workspaces_in_app` | Two starts of the real SWMMVis in one run folder. First, with `tests/data/weir_model.inp`: the project's workspace `<run>/scripts` is listed and not trusted; `tests/scripts/workspace_probe.py` there is refused with the reason before Python starts and nothing is written; Sync is refused; the workspace is bound to a new environment `ws`; the dock shows the folder's files, the run configuration and `ws: Ready`, and its banner's Trust trusts it; Sync then installs a local wheel from `requirements.txt`; the run configuration runs from the dock in `ws` with its arguments, which `run.json` records; an added folder bound to the base runs isolated in the base while Python stays in `ws`; a script in a sub-folder records its run in the workspace's `.swmmvis/runs`; Save writes the binding, and not the trust, into the `.oswp`. Then the saved `.oswp` reopens with the settings the first start ended with (the application clears a test run's settings at each start, so the driver loads first and puts them back): the workspace, its binding and its trust return, and Python starts in `ws` because of the project. |
| `automation_editor_in_app` | Two starts of the real SWMMVis in one run folder with `tests/data/weir_model.inp`. First: a file of the project's workspace opens in an editor tab. Typing makes it dirty. Save formats it with ruff, writes it, and puts ruff's F401 for its unused import at line 2 into the document's problems and the Problems channel. Run Cell runs two `# %%` cells in the console's namespace (the second reads the first's name and writes `42`), each with `cell.py` and `cell.firstLine` in the workspace's `.swmmvis/runs`. A failing cell's traceback is located in Output at the file's line. Run Selection runs only the selected line. Comment toggles twice, and `open(path, 5)` goes to line 5. A file of an untrusted added folder does not run, and Output says why. A file of a trusted folder bound to another environment gets the mismatch box (Run Isolated, Run in Python's environment, Cancel), and Cancel runs nothing. The opposite palette on the main window changes the keyword color, and the text uses it. Save writes the tab's path, line 5 and column 3 into the `.oswp`. Then the `.oswp` reopens: the tab returns with that file, cursor and clean text. |
| `automation_language_in_app` | The real SWMMVis with `tests/data/weir_model.inp`. Environments `alpha` (with a local `demo_pkg` wheel) and `beta`, and trusted added folders bound to each. Typing `.` after `openswmm.engine.` offers `Solver` (from the bindings' stubs) in both. Completing `import demo_` offers `demo_pkg` under alpha and nothing under beta. Hover on `Solver` shows its documentation. Go to Definition opens `openswmm/engine/_solver.pyi` at `class Solver`, read-only. Typing `Solver(` shows its signature with the first parameter in bold. Rename turns a function and its use into `surface`. Organize Imports sorts `import sys` / `import os`. A file of an untrusted folder gets no completion and no server, and there are two servers in all. The runtime is unchanged afterwards, so jedi's inspection subprocess wrote no bytecode into it. |
| `automation_toolscan` | `swmmvis._toolscan` on the base runtime, as SWMMVis runs it: a tool's id, title, docstring description, toolset, tags and typed parameters are read from a file whose import would write a marker, and the marker never appears; aliases of `swmmvis`, `tool` and `swmmvis.params`, bare `@tool`, plain annotated defaults and `validate`; a non-literal argument, an unknown type, a missing annotation, a bad tag or id, a missing context, a duplicate id and a bad category each leave out only their tool, at the decorator's line; a syntax error and a missing file; the scanner's table of types matches `swmmvis.params`; the decorator returns the function unchanged; the runtime is unchanged. |
| `automation_tools_in_app` | The real SWMMVis with `tests/data/weir_model.inp`. A tool file in the project's workspace registers nothing while the workspace is untrusted. Once trusted, the tool is in the Analysis Toolbox under Python tools › weir_model scripts › Results, with id `py.weir-model-scripts.peak-flow-summary`, its docstring and its tags; the marker its import would write is absent and Python has not started. Editing its title and tags updates the toolbox; a new file adds a tool, a deleted file removes it; a file with a non-literal title is reported in Output at its line. 200 generated tool files in an added trusted folder register, with the time recorded, and no tool dock or panel widget exists; distrusting the folder removes them. The runtime is unchanged. |
| `automation_tools_run_in_app` | The real SWMMVis with `tests/data/weir_model.inp` and `tests/scripts/tools/run_tools.py` in the project's trusted workspace, with J1 and J2 selected. Every tool opens from its toolbox row. A panel with one field of every type shows its defaults (a 0.5 cms threshold labeled Threshold, limits, the choice, the UTC range), the active model and the selected nodes, and refuses to run without a link; it is laid out as the design's tool panel (the description as its help line, labels above fields, a field's help below it, "Filled from the map selection." under objects, and Run isolated unchecked). A run of Peak summary with the threshold set to 0.75 completes in History with J1 and J2 as its value (in the selection's order, which the host does not fix), its CSV file in the run's outputs and the returned `2`, and `run.json` has the tool and its parameters. A slow tool canceled with History's Cancel is Canceled within 1 s and keeps the file it published first. An isolated tool, whose Run isolated box is checked, completes with its value from another process. Peak summary run with Run isolated checked runs isolated, and in a floating 420 x 640 dock its buttons follow the form and its latest run's Results and Messages follow the buttons. A tool whose `validate` refuses fails with "Invalid input: n must be positive". A raising tool fails with its error, located in Output. A layer result adds a layer to the project. Edit Source opens the file at the tool's decorator. The runtime is unchanged. |
| `automation_tools_compose_in_app` | Two starts of the real SWMMVis with `tests/data/weir_model.inp`. First, before Python starts: an environment `toolenv` gets a test wheel `demo-tools` (one tool, a `swmmvis.tools` entry point) and becomes the default; its tool appears under Python tools › demo-tools › Demo and Python has not started. With `run_tools.py` in the trusted project workspace and J1, J2 selected, `tests/scripts/compose_tools.py` runs as a job. It calls `app.tools.run` on Peak summary with values (J1, its CSV in the script's outputs, 1 returned), without nodes (the selection), and on Isolated double (in SWMMVis's process, mode job, 8.0), and `app.tools.list()` lists both workspace and package tools; no History entry is made. New Tool writes `tools/flow_check.py`, opens it, registers Flow check and runs it from its panel. Save Script as Tool on `tests/scripts/report.py` writes `tools/report_tool.py`, which runs the script inside the tool's run. The package's tool runs from its panel, imported by module (`demo_tools.tools`, with a relative import), with its record in the project's workspace, in `toolenv`. The project is saved. Second start, with the first's settings: Tools ▸ Plugins lists demo-tools 1.0 (MIT) under SWMMVis Automation, and its tool is in the toolbox. The runtime is unchanged. |
| `automation_coupling_in_app` | The real SWMMVis with `tests/data/weir_model.inp`. An added folder holds the two-engine exchange template, `tests/data/coupling_receiver.inp` (a small 2D surface, CPU LOCAL_INERTIAL) and two coupling configurations. Once trusted, "Exchange" is in the toolbox under Python tools › Coupling. It runs isolated from the Workspace dock, with the open weir model as upstream (snapshotted) and the receiver as downstream (copied). History has it Completed with the exported, requested, applied and rejected volumes and `receipts.json`. Over 24 five-minute windows, requested equals exported and applied plus rejected, to 1e-9 relative. At least 3 progress updates reached SWMMVis before the run finished. The run's upstream output is then the open model's active results, a time-series plot of O1 opens from it, and both roles' outputs are File results in History. "Slow" (`tests/scripts/coupling/slow_driver.py`), canceled with History's Cancel, is Canceled within 3 s, and its child process is gone. The runtime is unchanged. |
| `automation_coupling_templates` | The coupling templates as SWMMVis's own Python has them: `templates.json` lists exactly the five shipped files, each entry has a title, a description, unique roles, JSON parameters, a positive interval and a mode, each template parses, has a docstring, imports `swmmvis.coupling` and names its roles. |
| `automation_coupling_templates_in_app` | The real SWMMVis with `tests/data/weir_model.inp` and its workspace trusted. New Coupling Run's invokable makes "Inflow" from `external_inflow.py`: `coupling/inflow.py`, a configuration whose model is `../weir_model.inp` and mode job, the driver open, and Inflow under Python tools › Coupling. With node J1, Inflow runs as a job and completes, with `inflow.csv` and a volume handed over. "Control" from `control_loop.py` (J2, W1, target 0.6 m) runs isolated and completes, with 120 rows of settings within [0, 1] that change. "Peers" from `split_peers.py` runs on `tests/data/split_peers.inp` (the engine test's deck) and completes. The runtime is unchanged. |
| `automation_close_guard_in_app` | The real SWMMVis with `tests/data/weir_model.inp`. An editor's file is made dirty. A close request on the main window shows the unsaved-scripts box naming the file, with Save All, Discard and Cancel. Cancel keeps SWMMVis open, with the text still unsaved and the file unchanged. A second close request answered with Save All writes the file and lets the window close. |
| `automation_console_in_app` | The real SWMMVis with the Python Console: typed REPL input (one line, a multi-line definition, an error and recovery, an import of a stdlib module without bytecode that must not write any); `tests/scripts/console_run.py` in each mode prints to its own channel and `stdout.log`, not to the REPL's, and its traceback reaches Output located at the failing line. |
| `automation_workspace_files_in_app` | The real SWMMVis with `tests/data/weir_model.inp`. A trusted folder with a file of each kind, `__pycache__` and dot-entries: the dock hides the cache and the dot-entries; Open is enabled for every file and the Run buttons only for the Python file. Open sends a text and a Python file to the editor, the model to SWMMVis (its session becomes Ready) and a picture to the system (a test URL handler records it). New File, New Folder and Rename change the disk and the tree; a name with `../` is refused with the reason in Output; Delete asks, then moves the file to the Trash, from which the test removes it; Copy Path copies the native path. |
| `automation_ui_layout_in_app` | The real SWMMVis with `tests/data/weir_model.inp`: the Automation tab has the groups Python, Scripts and tools, and Panels with their buttons, and the run commands are registered but not on it; each Panels button shows its hidden dock; the Python Console is at the bottom in the tabs of Output and the Workspace is alone on the left, with the hidden Debug dock behind it; the editor's status line starts at "Ln 1, Col 1", follows the cursor and says what Save does; the console's first tab is REPL, and saving a file with an unused import shows "Problems (1)". |

Test output stays in `tests/verification/automation_2026-12/`, one folder per run.

## Continuous integration

`.github/workflows/`:
- `build_and_test.yml` (pushes, pull requests, on demand), on four legs: macOS arm64
  (`macos-15`), macOS x86_64 (`macos-15-intel`), Linux x86_64 (`ubuntu-24.04`) and Windows x64
  (`windows-latest`). Each builds openswmm.engine, the GUI SDK against it (`SWMMVIS_SDK_ONLY=ON`
  with `OPENSWMMENGINE_INSTALL_DIR`), the external-engine `openswmm` wheel and the plugin, then
  runs the `unit` tier, then the `offline` tier. On demand, the inputs `gui_sdk_ref` and
  `engine_ref` choose the GUI and engine refs.
- `release.yml` (a pushed tag `v<VERSION>`, VERSION as in `CMakeLists.txt`'s `project()`): checks
  that the tag names the project version, builds and tests through `build_and_test.yml`, packs
  each leg's plugin folder as `swmmvis-automation-<VERSION>-<platform>.tar.gz` (`macos-arm64`,
  `macos-x86_64`, `linux-x86_64`, `windows-x64`; one folder to point SWMMVis at) and attaches them
  with `SHA256SUMS` to a draft release for the maintainer to review and publish. The packages are
  not signed.
- `in_app.yml` (nightly, on demand), on macOS arm64 (`macos-15`): builds SWMMVis from the GUI
  ref with the GUI's own configuration and runs every test, in the application too.
- `lint.yml`: clang-format 19 on the changed C++ lines, `ruff check` with the runtime's ruff
  (0.17.6), and no workplans in incoming commits.
- `codeql.yml` (C++ and Python) and `scorecard.yml`.

The build and test workflows upload `tests/verification/` as an artifact.
