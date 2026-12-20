# UI inventory LEAP stage 1 contract

This file records the contract that the current viewer code implements.

The viewer listener registers these LEAP operations on pump `LLInventory`:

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

`getUIState` returns the bounded visible-row page.

Each request that carries `reply` returns one result: `completed`, `rejected`, `awaiting_input`, `unsupported`, or `stale`.

## State result

`getUIState`, `expandFolder`, `collapseFolder`, `selectObjects`, `addToSelection`, `removeFromSelection`, `setFilter`, `setSort`, `setViewMode`, and `openPanel` return the active-panel state from `getInventoryPanelState`.

The state object includes:

- `panel_state_version`
- `view_mode`: `list`, `gallery`, or `combination`
- `filter`
- `available`
- `active_tab`
- `single_folder_root` when single-folder view is on
- `combination_half` when Combination view is on
- `sort_order`
- `sort_by`
- `folders_always_by_name`
- `system_folders_to_top`
- `selected`
- `rows`

Each row includes `id`, `parent_id`, `name`, `kind`, `visible`, and `expanded`.

`getUIState` accepts optional `max_rows`. The default page size is 100.

When the active panel is absent, the reply is `rejected`.

## Context actions and links

`getContextActions` reads the live list or gallery menu of the owning surface. It returns stable action IDs, labels, enabled, visible, and required arguments.

`invokeContextAction` rebuilds that menu, rechecks the action, then runs the handler. An action that opens a confirm or a rename field returns `awaiting_input` with a continuation ID. An action with no wired completion path returns `unsupported`.

`continueAction` continues a bound continuation.

`renameObject` replies after the stored name matches.

`createFolder` replies after the create callback with the new folder UUID.

`deleteSelection` binds the current selection. If a confirm opens, the reply is `awaiting_input`.

`resolveLink` accepts `object_id`. It follows at most eight links.

## Session

- `LLPanelLogin.clickConnect` starts login from `FSPanelLogin` and replies `started` or `rejected`. `FSPanelLogin::onClickConnect` stays private.
- `LLStartUp.getStartupState` returns the current startup state name from `LLStartUp::getStartupState()` and `startupStateToString`.
- `LLStartUp.postStartupState` refreshes `StartupState` listeners and sends no reply.
- `LLStartUp.getStateTable` returns enum names only.
- `LLAppViewer.userQuit` runs the File Quit path. If ConfirmQuit opens, the reply is `awaiting_input`.
- `LLAgent.applySessionDefaults` reads live Autorespond and Unavailable, sets both on, and returns both values.
- `LLNotifications.respond` sends no reply.
- `LLNotifications.respondWithReply` answers a notification and sends a reply.

## Bounds

The LEAP listener keeps these defaults:

- 100 rows per page
- link depth 8
