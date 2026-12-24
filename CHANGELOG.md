# Changelog

All notable changes to SWMMVis Automation are recorded here. Versions follow
[Semantic Versioning](https://semver.org); see [CONTRIBUTING.md §7](CONTRIBUTING.md#7-versioning-strategy).

## Unreleased

### Fixed

- Installing a package into an environment failed when SWMMVis was installed under a folder with
  a space in its name (the Windows default, `C:\Program Files\SWMMVis`): pip split the paths in
  the environment's `pip.ini` at the space. They are now written as file URIs. **Repair** an
  environment made by an earlier build to rewrite its configuration.
- On Windows, new environments go to `%LOCALAPPDATA%\SWMMVis\envs\<name>` instead of the
  application data folder under `AppData\Roaming`. The old folder left about 139 characters for
  a package's own paths before Windows' 260-character limit, and installs of packages with deep
  folders failed; the new one leaves about 49 more. Environments that already exist stay where
  they are.
