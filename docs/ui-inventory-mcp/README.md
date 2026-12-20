# UI inventory LEAP

This directory records the public inventory LEAP work on this Firestorm fork.

## Purpose

A local process reads and writes the active Firestorm inventory panel through LEAP. It can also log in, quit, set Autorespond and Unavailable, and answer notifications.

LEAP gives that process structured panel state. Screenshot and click control of the same panel stays outside this viewer API.

Firestorm C++ has no MCP types, files, or method names.

## Related forks

- [KaerisTasaan/phoenix-firestorm `fork`](https://github.com/KaerisTasaan/phoenix-firestorm/tree/fork) holds the viewer inventory LEAP operations.
- [KaerisTasaan/outleap `fork`](https://github.com/KaerisTasaan/outleap/tree/fork) holds `outleap-agent` and the MCP server that calls those LEAP operations.
- [KaerisTasaan/fs-build-variables `fork`](https://github.com/KaerisTasaan/fs-build-variables/tree/fork) pins the Linux compiler and channel variables for a repeatable build of this release.
- [KaerisTasaan/autobuild `fork`](https://github.com/KaerisTasaan/autobuild/tree/fork) is the KaerisTasaan Autobuild tree.

## Current code location

`fork` starts at `Firestorm_Release_7.2.5.81788`. Inventory work stays on that release line so the viewer API matches that version.

`LLInventoryListener` listens on pump `LLInventory` and registers these operations:

- `getUIState`
- `expandFolder`
- `collapseFolder`
- `selectObjects`
- `addToSelection`
- `removeFromSelection`
- `setFilter`
- `setSort`
- `setViewMode`
- `getContextActions`
- `invokeContextAction`
- `continueAction`
- `renameObject`
- `createFolder`
- `moveObjects`
- `deleteSelection`
- `openPanel`
- `resolveLink`

Session and notification pumps:

- `LLPanelLogin.clickConnect`
- `LLStartUp.getStartupState`
- `LLStartUp.postStartupState`
- `LLStartUp.getStateTable`
- `LLAppViewer.userQuit`
- `LLAgent.applySessionDefaults`
- `LLNotifications.respondWithReply`

`getUIState` returns a bounded visible-row page from `getInventoryPanelState`.
The default page size is 100.

`getStartupState` returns the current startup state name.
`postStartupState` sends no reply.
`getStateTable` returns enum names only.

The default `LeapCommand` starts `'/usr/local/bin/outleap-agent'`.
The default `FSAutorespondMode` is on.

See [stage-1-readonly-contract.md](stage-1-readonly-contract.md) for the operation list that matches the viewer code.

## Build baseline

This public build uses `ReleaseFS_open`. That target uses the public OpenJPEG and OpenAL packages. FMOD and Kakadu need separate licensed packages, so this public build leaves those packages out.

Official Linux Firestorm 7.2.5 ships an AVX2 Second Life package on channel `Firestorm-Releasex64`. This build keeps AVX2, the Second Life grid, and that channel so the package name and settings folder match that public Linux release.

A plain `ReleaseFS_open` configure turns OpenSim on and names a private host channel. The build therefore passes these flags:

```
autobuild configure -A 64 -c ReleaseFS_open -- --avx2 --no-opensim --chan Releasex64
autobuild build -A 64 -c ReleaseFS_open -- --avx2 --no-opensim --chan Releasex64
```

`autobuild build` configures again. The build command repeats the same flags so the package keeps AVX2, Second Life, and `Firestorm-Releasex64`.
