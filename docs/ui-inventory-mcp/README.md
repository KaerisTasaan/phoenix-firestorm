# UI inventory LEAP

This directory records the public inventory LEAP work on this Firestorm fork.

## Purpose

LEAP drives the default Firestorm inventory floater. A caller opens the panel, reads user Inventory, and runs list actions through the live viewer UI.

The caller supplies inventory IDs and names. The viewer finds the live list row and opens the same menu a click would open.

## Related forks

- [KaerisTasaan/phoenix-firestorm `fork`](https://github.com/KaerisTasaan/phoenix-firestorm/tree/fork) holds the viewer inventory LEAP operations.
- Outleap holds the typed LEAP wrappers and the MCP server that calls those wrappers.
- [KaerisTasaan/fs-build-variables `fork`](https://github.com/KaerisTasaan/fs-build-variables/tree/fork) pins the Linux compiler and channel variables for a repeatable build of this release.
- [KaerisTasaan/autobuild `fork`](https://github.com/KaerisTasaan/autobuild/tree/fork) is the KaerisTasaan Autobuild tree.

## Current code location

`LLInventoryListener` registers the shipped read commands and the scoped inventory commands listed in [stage-1-readonly-contract.md](stage-1-readonly-contract.md).
User Inventory fetch and the `getLoadState` field change are in [inventory-fetch.md](inventory-fetch.md).
MCP inventory session draw is in [session-draw.md](session-draw.md).

Session commands live on `LLPanelLogin`, `LLStartUp`, `LLAppViewer`, `LLAgent`, and `LLNotifications`.

Firestorm C++ has no MCP types, files, or method names.

The default `LeapCommand` starts `'/usr/local/bin/outleap-agent'`.
The default `FSAutorespondMode` is on.
The default `HeadlessClient` is on.

## Build baseline

This public build uses `ReleaseFS_open`. That target uses the public OpenJPEG and OpenAL packages. FMOD and Kakadu need separate licensed packages, so this public build leaves those packages out.

Official Linux Firestorm 7.2.5 ships an AVX2 Second Life package on channel `Firestorm-Releasex64`. This build keeps AVX2, the Second Life grid, and that channel so the package name and settings folder match that public Linux release.

A plain `ReleaseFS_open` configure turns OpenSim on and names a private host channel. The build therefore passes these flags:

```
autobuild configure -A 64 -c ReleaseFS_open -- --avx2 --no-opensim --chan Releasex64
autobuild build -A 64 -c ReleaseFS_open -- --avx2 --no-opensim --chan Releasex64
```

`autobuild build` configures again. The build command repeats the same flags so the package keeps AVX2, Second Life, and `Firestorm-Releasex64`.
