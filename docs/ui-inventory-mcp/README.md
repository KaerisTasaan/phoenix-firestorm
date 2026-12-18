# UI inventory MCP

This directory records the KaerisTasaan inventory MCP work for Firestorm.

## Purpose

The inventory MCP reads the active Firestorm inventory panel through LEAP. It can also change panel view state: expand, collapse, select, filter, sort, and view mode. Screenshots and clicks stay in a separate computer-use path.

## Related forks

- [KaerisTasaan/phoenix-firestorm](https://github.com/KaerisTasaan/phoenix-firestorm)
- [KaerisTasaan/outleap](https://github.com/KaerisTasaan/outleap)
- [KaerisTasaan/fs-build-variables](https://github.com/KaerisTasaan/fs-build-variables)
- [KaerisTasaan/autobuild](https://github.com/KaerisTasaan/autobuild)

## Current code location

This branch contains the viewer inventory LEAP operations.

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

Outleap wrappers and `firestorm-inventory-mcp` live on branch [`change/ui-inventory-mcp-984c`](https://github.com/KaerisTasaan/outleap/tree/change/ui-inventory-mcp-984c). The MCP tools map to the nine viewer operations above.

## Build baseline

The default branch of this fork builds `Firestorm_Release_7.2.5.81788` with `ReleaseFS_open` through `.cursor/install.sh`.
