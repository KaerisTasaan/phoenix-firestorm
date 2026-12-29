<img align="left" width="100" height="100" src="doc/firestorm_256.png" alt="Logo of Firestorm viewer"/>

**[Firestorm](https://www.firestormviewer.org) is a free client for 3D virtual worlds such as Second Life and various OpenSim worlds where users can create, connect and chat with others from around the world.**

# KaerisTasaan fork

This repository is a KaerisTasaan fork of [FirestormViewer/phoenix-firestorm](https://github.com/FirestormViewer/phoenix-firestorm). The official Firestorm source is [FirestormViewer/phoenix-firestorm](https://github.com/FirestormViewer/phoenix-firestorm).

This fork exists to:

- build Firestorm release `Firestorm_Release_7.2.5.81788` on Linux
- add a bounded inventory MCP surface for the active Firestorm inventory panel

Related forks:

- [KaerisTasaan/phoenix-firestorm `fork`](https://github.com/KaerisTasaan/phoenix-firestorm/tree/fork): viewer source and inventory LEAP operations
- [KaerisTasaan/outleap `fork`](https://github.com/KaerisTasaan/outleap/tree/fork): LEAP client and `firestorm-inventory-mcp`
- [KaerisTasaan/fs-build-variables `fork`](https://github.com/KaerisTasaan/fs-build-variables/tree/fork): Firestorm build variables
- [KaerisTasaan/autobuild `fork`](https://github.com/KaerisTasaan/autobuild/tree/fork): Firestorm Autobuild fork

## Branch design

- `master` is the original Firestorm line. It can advance.
- `fork` starts at `Firestorm_Release_7.2.5.81788` and holds all KaerisTasaan work.
- `fork` holds the same Cursor startup files as `master`. Copy each Cursor startup file change from `master` onto `fork`. Do not merge `master` into `fork`.

This `fork` branch adds the LEAP inventory, login, quit, and session commands. The command list is in [docs/ui-inventory-mcp/stage-1-readonly-contract.md](docs/ui-inventory-mcp/stage-1-readonly-contract.md).

`.cursor/install.sh` checks out `phoenix-firestorm` `origin/fork` and `outleap` `origin/fork`. It installs outleap `fork` into `/agent/repos/outleap/.venv` and builds the fork viewer with `ReleaseFS_open`, AVX2 on, OpenSim off, and channel `Firestorm-Releasex64`. Boot git setup returns those repositories to their default branches. `.cursor/start.sh` then checks out both `origin/fork` branches, starts Chrome and Playwright MCP, and starts the gateway with inventory, Playwright, and workflow sessions. Start exits 0 only when inventory `tools/list`, workflow `tools/list`, and Playwright `browser_tabs` list answer.

The upstream Firestorm notes follow.

## Open Source

Firestorm is a third party viewer derived from the official [Second Life](https://github.com/secondlife/viewer) client. The client codebase has been open source since 2007 and is available under the LGPL license.

## Download

Pre-built versions of the viewer releases for Windows, Mac and Linux can be downloaded from the [official website](https://www.firestormviewer.org/choose-your-platform/).

## Build Instructions

Build instructions for each operating system can be found using the links below and in the official [wiki](https://wiki.firestormviewer.org).

- [Windows](doc/building_windows.md)
- [Mac](doc/building_macos.md)
- [Linux](doc/building_linux.md)

> [!NOTE]
> We do not provide support for compiling the viewer or issues resulting from using a self-compiled viewer. However, there is a self-compilers group within Second Life that can be joined to ask questions related to compiling the viewer: [Firestorm Self Compilers](https://tinyurl.com/firestorm-self-compilers)

## Contribute

Help make Firestorm better! You can get involved with improvements by filing bugs and suggesting enhancements via [JIRA](https://jira.firestormviewer.org) or [creating pull requests](CONTRIBUTING.md).

## Community respect

This section is guided by the [TPV Policy](https://secondlife.com/corporate/third-party-viewers) and the [Second Life Code of Conduct](https://github.com/secondlife/viewer?tab=coc-ov-file).

Firestorm code is made available during ongoing development, with the **master** branch representing the current nightly build. Developers and self-compilers are encouraged to work on their own forks and contribute back via pull requests, as detailed in the [contributing guide](CONTRIBUTING.md).

If you intend to use our code for your own viewer beyond personal use, please only use code from official release branches (for example, `Firestorm_7.1.13`), rather than from pre-release/preview or nightly builds.
