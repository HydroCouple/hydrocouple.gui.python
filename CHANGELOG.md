# Changelog

All notable changes to SWMMVis Automation are recorded here. Versions follow
[Semantic Versioning](https://semver.org); see [CONTRIBUTING.md §7](CONTRIBUTING.md#7-versioning-strategy).

## Unreleased

### Changed

- **Preferences ▸ Python** is laid out by purpose: Create and Clone, then Check, Repair and
  Packages, with Remove set apart, above a table that takes the spare height. The default
  environment and the one Python runs in carry "default" and "running" chips. A progress line
  names the running job, with **Show log** and, for package jobs and checks, **Cancel**.
  **Format on save** and **Lint on save** moved to their own page, Preferences ▸ Python editor.
- The Workspace dock gives the folder and the environment a caption and the dock's full width
  each, and puts the environment's status with **Check** and **Sync** on a line of its own.
  **Sync** is the accent button only while a check has found packages missing. The rows no
  longer spread over the dock's height while the workspace folder does not exist.
- The Create and Clone dialogs name their action on the confirming button. On Windows they show
  the folder's length and, while long paths are turned off, how to turn them on.
- On Windows, when an install fails because a file's path passes 260 characters, the
  environment's log keeps pip's error and adds what to do: make the environment in a shorter
  folder, or turn long paths on.

### Fixed

- On macOS and Linux, **Repair** left an environment linked to the Python of the SWMMVis that
  made it, so after SWMMVis moved, or another copy of it opened the environment, it kept
  running the old Python and showed as Incompatible. Repair now renews the link, and the
  default environment is repaired by itself at first use.
- Installing a package into an environment failed when SWMMVis was installed under a folder with
  a space in its name (the Windows default, `C:\Program Files\SWMMVis`): pip split the paths in
  the environment's `pip.ini` at the space. They are now written as file URIs. **Repair** an
  environment made by an earlier build to rewrite its configuration.
- On Windows, new environments go to `%LOCALAPPDATA%\SWMMVis\envs\<name>` instead of the
  application data folder under `AppData\Roaming`. The old folder left about 139 characters for
  a package's own paths before Windows' 260-character limit, and installs of packages with deep
  folders failed; the new one leaves about 49 more. Environments that already exist stay where
  they are.
