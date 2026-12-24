# Changelog

All notable changes to SWMMVis Automation are recorded here. Versions follow
[Semantic Versioning](https://semver.org); see [CONTRIBUTING.md §7](CONTRIBUTING.md#7-versioning-strategy).

## Unreleased

### Fixed

- Installing a package into an environment failed when SWMMVis was installed under a folder with
  a space in its name (the Windows default, `C:\Program Files\SWMMVis`): pip split the paths in
  the environment's `pip.ini` at the space. They are now written as file URIs. **Repair** an
  environment made by an earlier build to rewrite its configuration.
