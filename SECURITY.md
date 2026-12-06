# Security Policy

This policy follows the OpenSWMM repositories’ private-reporting convention.
It applies to `openswmm.gui.python`, SWMMVis Automation, the native extension that
adds Python scripting, tools and coupling to the GUI.

## Supported Versions

This repository is in initial development. Security fixes target the current
working development version. No release has been published. Support for a
release line will be stated when it is published; experimental builds are not a
long-term support commitment.

## Reporting a Vulnerability

**Do not open a public issue containing vulnerability details.** Email
[security@hydrocouple.org](mailto:security@hydrocouple.org), the private reporting
address used by the OpenSWMM Gymnasium project. If that channel is unavailable,
contact [support@hydrocouple.org](mailto:support@hydrocouple.org).

The source repository is planned as
[HydroCouple/hydrocouple.gui.python](https://github.com/HydroCouple/hydrocouple.gui.python).
If private GitHub security advisories are enabled there, its Security tab may also
be used. Source publication alone does not establish that an advisory workflow is
enabled; the private email contacts above remain available.

Please include, where possible:

- The affected version or commit and the GUI/SDK, Qt, engine and operating-system versions.
- The affected code path: workspace trust, script or tool runs, environments and
  package installation, the editor and language server, tool discovery, plugin
  lifecycle or build tooling.
- A minimal workspace, script or model and reproduction steps.
- Observed and expected behavior, impact and any proof of concept.
- A safe way to contact you for clarification.

Remove unrelated private model data, credentials and personal information from
reports. Send sensitive reproductions through the private channel.

## What to Expect

Following the other OpenSWMM repositories, maintainers target:

- Acknowledgement within **3 business days**.
- Initial assessment within **10 business days**.
- A fix or mitigation plan within **30 days** of confirmation for high/critical
  issues, with lower severities scheduled for maintenance work.
- Coordinated disclosure with a fix or mitigation and reporter credit, unless
  the reporter requests otherwise.

These are response targets. If there is no acknowledgement, resend privately and
contact the maintainer listed in [AUTHORS.md](AUTHORS.md).

## Scope

In scope are the native plugin under `src/`, the `swmmvis` Python package under
`python/`, the build and runtime staging under `cmake/`, and repository tooling.
Native plugins and the embedded Python interpreter run inside the GUI process; a
failure can affect the host application.

Report GUI host or SDK defects through the GUI maintainer’s private contact and
engine or binding defects through the
[engine security channel](https://github.com/HydroCouple/openswmm.engine/security/advisories/new).
Defects in CPython, Qt or a bundled Python package should be coordinated with their
upstream maintainers; identify the relevant version in the report.

## Running Code You Did Not Write

Python scripts and tools are code: running them gives them the user's rights.
SWMMVis Automation runs nothing from a workspace until the user trusts it. An
untrusted workspace can be browsed and edited, but its scripts do not run, its
tools are not read, its requirements are not installed and its files get no
language server. Tool discovery parses files without importing them. Trust is
kept in the user's settings, never in a project file, so a project received from
someone else arrives untrusted. These controls do not sandbox code the user has
chosen to run, and they do not isolate native extensions from the host process.
Trust only workspaces, and install only packages, from sources you choose to trust.
