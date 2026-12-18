# UI inventory MCP

This directory records the KaerisTasaan inventory MCP work for Firestorm.

## Purpose

The inventory MCP reads the active Firestorm inventory panel through LEAP. It can also change panel view state: expand, collapse, select, filter, sort, and view mode. Screenshots and clicks stay in a separate computer-use path.

## Related forks

- [KaerisTasaan/phoenix-firestorm `fork`](https://github.com/KaerisTasaan/phoenix-firestorm/tree/fork)
- [KaerisTasaan/outleap `fork`](https://github.com/KaerisTasaan/outleap/tree/fork)
- [KaerisTasaan/fs-build-variables `fork`](https://github.com/KaerisTasaan/fs-build-variables/tree/fork)
- [KaerisTasaan/autobuild `fork`](https://github.com/KaerisTasaan/autobuild/tree/fork)

## Current code location

The `fork` branch starts at `Firestorm_Release_7.2.5.81788` and contains the viewer inventory LEAP operations.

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

`getUIState` returns a bounded visible-row page for the active panel.

See [stage-1-readonly-contract.md](stage-1-readonly-contract.md) for the operation list that matches the viewer code.

Outleap wrappers and `firestorm-inventory-mcp` live on the Outleap [`fork`](https://github.com/KaerisTasaan/outleap/tree/fork) branch. The MCP tools map to the nine viewer operations above.

## Build baseline

The `fork` branch builds `Firestorm_Release_7.2.5.81788` with `ReleaseFS_open` through `.cursor/install.sh`.
