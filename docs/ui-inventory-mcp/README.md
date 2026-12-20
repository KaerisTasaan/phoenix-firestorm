# UI inventory MCP

This directory records the public inventory LEAP work on this Firestorm fork.

## Purpose

The inventory MCP reads the active Firestorm inventory panel through LEAP. It can also change panel view state: expand, collapse, select, filter, sort, and view mode.

LEAP gives a local process structured panel state. A caller can read one page of the active panel and change that panel view. Screenshot and click control of the same panel stays outside this viewer API.

## Related forks

- [KaerisTasaan/phoenix-firestorm `fork`](https://github.com/KaerisTasaan/phoenix-firestorm/tree/fork) holds the viewer inventory LEAP operations. The release tag can start a LEAP plugin. The nine inventory operations live on `fork` commits above that tag.
- [KaerisTasaan/outleap `fork`](https://github.com/KaerisTasaan/outleap/tree/fork) holds `outleap-agent` and `firestorm-inventory-mcp`. The viewer starts the agent with `--leap`. The MCP then talks to that local agent.
- [KaerisTasaan/fs-build-variables `fork`](https://github.com/KaerisTasaan/fs-build-variables/tree/fork) pins the Linux compiler and channel variables for a repeatable build of this release.
- [KaerisTasaan/autobuild `fork`](https://github.com/KaerisTasaan/autobuild/tree/fork) is the KaerisTasaan Autobuild tree. The Cloud install uses Autobuild `main` at the stage 0b pin, because that pin already compiled this release.

## Current code location

`fork` starts at `Firestorm_Release_7.2.5.81788`. Inventory work stays on that release line so the viewer API matches that version.

`.cursor/install.sh` builds the current `fork` checkout. The package then contains `LLInventoryListener`.

`LLInventoryListener` registers these operations:

- `getUIState`
- `expandFolder`
- `collapseFolder`
- `selectObject`
- `setFilter`
- `setSort`
- `setViewMode`
- `getContextActions`
- `resolveLink`

`getUIState` returns a bounded visible-row page. A caller can read one page of the active panel.
The row walk starts at the first visible child of the inventory root.

The default `LeapCommand` starts `'/usr/local/bin/outleap-agent'`.
The default `FSAutorespondMode` is on.

See [stage-1-readonly-contract.md](stage-1-readonly-contract.md) for the operation list that matches the viewer code.

The MCP tools on the Outleap `fork` map to the nine viewer operations above.

## Build baseline

This public build uses `ReleaseFS_open`. That target uses the public OpenJPEG and OpenAL packages. FMOD and Kakadu need separate licensed packages, so this public build leaves those packages out.

Official Linux Firestorm 7.2.5 ships an AVX2 Second Life package on channel `Firestorm-Releasex64`. This build keeps AVX2, the Second Life grid, and that channel so the package name and settings folder match that public Linux release.

A plain `ReleaseFS_open` configure turns OpenSim on and names a private host channel. The build therefore passes these flags:

```
autobuild configure -A 64 -c ReleaseFS_open -- --avx2 --no-opensim --chan Releasex64
autobuild build -A 64 -c ReleaseFS_open -- --avx2 --no-opensim --chan Releasex64
```

`autobuild build` configures again. The build command repeats the same flags so the package keeps AVX2, Second Life, and `Firestorm-Releasex64`.
