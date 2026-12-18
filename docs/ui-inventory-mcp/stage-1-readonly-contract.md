# UI inventory MCP stage 1 contract

This file records the contract that the current viewer code implements.

The viewer listener registers nine LEAP operations:

- `getUIState`
- `expandFolder`
- `collapseFolder`
- `selectObject`
- `setFilter`
- `setSort`
- `setViewMode`
- `getContextActions`
- `resolveLink`

`getUIState` returns the bounded visible-row page.

## State result

`getUIState`, `expandFolder`, `collapseFolder`, `selectObject`, `setFilter`, `setSort`, and `setViewMode` return the active-panel state from `getInventoryMCPState`.

The state object includes:

- `panel_token`
- `session_id`
- `ui_state_version`
- `view_mode`: `list`, `gallery`, or `combination`
- `filter`
- `available`
- `sort_order`
- `selected`
- `rows`
- `returned_count`
- `complete`
- `truncated`
- `limited`
- `next_cursor`
- `limit_reason`

Each row includes `id`, `parent_id`, `name`, `kind`, `visible`, and `expanded`.

`getUIState` accepts optional `max_rows`. The default page size is 100.

When the active panel is absent, `available` is `false` and `rows` is empty.

## Context actions and links

`getContextActions` accepts `object_id`. It returns action IDs, labels, and availability for `open`, `rename`, `move`, `copy`, and `delete`.

`resolveLink` accepts `object_id`. It follows at most eight links.

## Bounds

The viewer constants in `llinventorymcpcontract.h` define the shared defaults:

- 100 rows per page
- 500 returned objects
- folder depth 32
- traversal work 5000
- response size 1 MiB
- link depth 8

## MCP names

`firestorm-inventory-mcp` exposes:

- `inventory.get_ui_state`
- `inventory.expand_folder`
- `inventory.collapse_folder`
- `inventory.select_object`
- `inventory.set_filter`
- `inventory.set_sort`
- `inventory.set_view_mode`
- `inventory.get_context_actions`
- `inventory.resolve_link`
