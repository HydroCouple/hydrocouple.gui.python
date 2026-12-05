# SWMMVis Automation

Python scripting for SWMMVis, as a plugin built against the installed SWMMVis GUI SDK only.

- Plugin ID: `org.hydrocouple.swmmvis.python`
- Python import name: `swmmvis` (later stages); the built-in host module is `_swmmvis`
- License: GPL-3.0-or-later

## What it does today

The plugin adds an **Automation** ribbon tab with one command, **Check Python**. Loading the
plugin loads no Python. The first use of the command:

1. loads the bundled `libpython` and the bridge library beside the plugin;
2. starts the interpreter, isolated from the user's environment;
3. reads `ENGINE_ABI_TAG` from `openswmm/_external_engine.py` without importing `openswmm`;
   only if it equals the engine ABI tag in the application's manifest does it import
   `openswmm.engine`;
4. runs the preflight: the marker and `openswmm.engine.abi_tag()` must both equal the manifest's
   tag, and the process must hold exactly one engine image and at most one OpenMP runtime. Engine
   images are counted as the SWMMVis extension conformance test counts them: loaded files whose
   name starts with `libopenswmm.engine.`;
5. has Python call `_swmmvis.write()` to print `openswmm.engine.abi_tag()` to the plugin's Output.

If the preflight fails, Python stays disabled for the session and Output names both values. The
interpreter starts once and is never finalized; later uses reuse it.

## Layout of a build

```
<build>/plugins/gui/
  libswmmvis_python.so              the plugin (SDK and Qt only; no Python link)
  swmmvis_python/
    libswmmvis_python_bridge.dylib  the only code that links CPython
    python/                         the base runtime: CPython 3.13, NumPy, openswmm
```

The host scans plugin folders without descending into subfolders, so it never probes the
runtime's libraries.

## Base runtime

`cmake/BaseRuntime.cmake` pins every download by URL and SHA-256:

- CPython 3.13.18 from python-build-standalone release 20261201, `install_only` (relocatable,
  with a shared `libpython` for embedding);
- NumPy 2.5.5, the `macosx_14_0_arm64` wheel (uses Apple's Accelerate; bundles no BLAS);
- the engine's external-engine `openswmm` wheel, given with `SWMMVIS_OPENSWMM_WHEEL`. It links
  the engine image the application loads and ships none (`python/scripts/build_external_engine_wheel.py`
  in openswmm.engine).

The build installs the wheels offline into the runtime and fails if the `openswmm` wheel names a
different engine ABI than the SDK. Only macOS arm64 is pinned so far.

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

## Tests

| Test | What it checks |
|---|---|
| `automation_preflight` | The preflight's marker, tag and image-count rules, image-name matching, the runtime layout. |
| `automation_includes` | Code includes only the SDK, Qt, CPython, engine public C headers, the standard library, loader headers and this repository's headers. |
| `automation_first_use_in_app` | The real SWMMVis (`SWMMVIS_APP`) with this plugin and a test driver: no Python before first use; first use starts it, reads the marker, passes the preflight and prints the tag to Output; one engine image, counted the same way by the preflight and by the conformance test's rule; a second use does not restart Python; the run leaves the bundled runtime unchanged. |

Test output stays in `tests/verification/automation_2026-12/`, one folder per run.
