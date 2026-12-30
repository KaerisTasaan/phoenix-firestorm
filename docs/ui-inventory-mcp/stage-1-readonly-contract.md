# UI inventory LEAP contract

This file records the LEAP contract that the current viewer code implements.

## Shipped reads

These commands keep the shipped payload and reply shape:

- `getItemsInfo`
- `getDirectDescendants`
- `getFolderTypeNames`
- `getAssetTypeNames`
- `getBasicFolderID`
- `collectDescendantsIf`

## Scoped inventory commands

Pump `LLInventory`:

- `openPanel`
- `getUIState` with `max_rows` and optional `cursor`. A cursor suffix that is not a complete non-negative integer returns `rejected` with reason `cursor is invalid`.
- `getRoot`
- `getUserItemsInfo` with `item_ids`
- `getUserDirectDescendants` with `folder_id`, optional `limit`, optional `cursor`. A cursor that is not a complete non-negative integer returns `rejected` with reason `cursor is invalid`.
- `expandFolder`, `collapseFolder` with `folder_id`
- `setFilter` with `filter`
- `setTab` with `tab`
- `getLoadState` with optional `folder_id` and `item_id`
- `setSort` with `sort_by`, `folders_always_by_name`, `system_folders_to_top`
- `selectObjects`, `addToSelection`, `removeFromSelection` with `object_ids`
- `openMenu` with optional `menu`
- `getContextActions` with `menu_token`
- `invokeContextAction` with `menu_token`, `action_id`, optional `arguments`
- `closeMenu` with optional `menu_token`
- `continueAction` with `continuation_id`, optional `arguments`
- `renameObject` with `object_id`, `name`, optional `arguments`
- `createFolder` with `name` and optional `folder_id`. The command observes once. If the new folder is not yet visible or not yet renamed, the reply is `dispatched` with destination `folder_id` and `next_step` `rename`. The reply includes `created_id` when that folder is already in inventory. Call `renameObject` on `created_id` when the reply includes it. When `created_id` is absent, poll the destination children and `getUIState`. Rename the `rename_editor` `target_id` when that editor is open and that UUID was not present before the create. Otherwise rename only when exactly one new folder UUID is present. If more than one new folder UUID is present, do not rename. Do not infer that UUID from the default name or the current selection.
- `deleteSelection` with optional `arguments`
- `copySelection`, `cutSelection`
- `pasteInto`, `pasteLinkInto` with `folder_id`
- `protectFolder`, `unprotectFolder` with `folder_id`
- `getPermissions` with `object_id`
- `resolveLink` with `object_id`
- `getLinkReplaceState`
- `setLinkReplaceSource` with `item_id`
- `setLinkReplaceTarget` with `item_id`
- `setLinkReplaceDeleteOnly` with `enabled`
- `refreshLinkReplace`
- `startLinkReplace`
- `stopLinkReplace`

Scoped commands reject a Library UUID. Shipped reads stay unscoped.

## Session commands

- Pump `LLPanelLogin`: `commitLogin`
- Pump `LLStartUp`: `getStartupState`, `waitReady` with optional `timeout_seconds`
- Pump `LLAppViewer`: `userQuit`, `continueQuit` with `continuation_id`. Shipped `requestQuit` and `forceQuit` stay. `continueQuit` rejects a missing `continuation_id` and an out-of-range `option`, and keeps the continuation.
- Pump `LLAgent`: `setAutorespond` with `enabled`, `setUnavailable` with `enabled`, `setAutorespondReply` with `message`, `setUnavailableReply` with `message`, `getRlvSaved`, `getRlvLive`, `setRlvSaved` with `enabled`. Each write rejects a viewer that is not ready. `setAutorespond` and `setUnavailable` reject a missing `enabled`. `setAutorespondReply` and `setUnavailableReply` reject a missing `message`. `setUnavailableReply` writes `DoNotDisturbModeResponse` and sets `DoNotDisturbResponseChanged` when the text differs from the localized default. `getRlvSaved` returns the Global `RestrainedLove` save value. `getRlvLive` returns `RlvHandler::isEnabled()`. `setRlvSaved` writes `RestrainedLove` and returns the save value. While Unavailable is on, an incoming IM uses the Unavailable reply.
- Pump `LLNotifications`: `listChannelNotifications` with `channel`, `respondWithReply` with `uuid`. `respond`, `respondWithReply`, and a `forward` listener with `respond` set refuse a prompt owned by inventory or quit. A `forward` listener with `respond` set also leaves a new prompt open while inventory or quit is claiming it. `respondWithReply` returns `stale` when the notification is not open.

## Mid-session logout

`getStartupState` returns `disconnected` (`gDoDisconnect || gDisconnected`) beside `startup_state`.

When `disconnected` is true, fork LEAP rejects each scoped inventory command, `waitReady`, `getRlvLive`, `setAutorespond`, `setUnavailable`, `setAutorespondReply`, `setUnavailableReply`, and `setRlvSaved`. The reply is `result` `rejected`, `reason` `viewer is disconnected`, and `disconnected` true.

`FSPanelLogin` owns `LLPanelLoginListener`. Login closes that panel and destroys that listener. `commitLogin` cannot reply while the viewer is disconnected.

`getStartupState`, `getRlvSaved`, `listChannelNotifications`, `respondWithReply`, `userQuit`, and `continueQuit` stay allowed while disconnected.

Shipped reads stay unchanged.

## Reply result

Every new command reply carries `result`:

- `completed`
- `completed_partial`
- `incomplete`
- `dispatched`
- `rejected`
- `awaiting_input`
- `unsupported`
- `stale`

An `awaiting_input` reply holds `continuation_id` and the notification UUID.

`continueAction` binds the live notification, stage, default list panel, tab, relevant UUIDs, and clipboard generation and mode when the stage is paste. A Replace Links continuation binds the floater instance, source UUID, target UUID, delete-only mode, and input revision. It rechecks those facts before the answer. A mismatch returns `stale` and keeps the continuation while the prompt stays open. A Replace Links Yes answer returns `dispatched`. A Replace Links No answer returns `completed`. An answer that selects no prompt button returns `rejected` and keeps the continuation. After a paste answer that proceeds, the reply uses the same paste observation as a paste with no prompt.

Paste uses this message: Paste complete but may be partial, inspect results to check outcome.

Inventory LEAP commands observe the live UI once. A row or panel that is not ready returns `rejected` with reason `not ready`. The caller retries that read or write. `waitReady` remains the named startup wait.

A prompt with no form button accepts `close` or `accept` true. After an accepted prompt answer, a new visible prompt returns `awaiting_input` for that next prompt.

A delete answer that does not proceed returns `completed` with reason `delete cancelled`. An accepted delete returns `completed` when the items have left, or `dispatched` when the result is not yet visible. A cut answer that does not proceed returns `completed` with reason `cut cancelled`. A rename answer that does not proceed returns `completed` with reason `rename cancelled`. A paste answer that does not proceed returns `completed` with reason `paste cancelled`. Close of a paste prompt with no form button does not proceed. Any other prompt answer that does not proceed returns `completed` with reason `action cancelled`. Select and add open ancestor folders in the default list. Remove does not open ancestor folders.

A disabled menu item returns `rejected` and the action list. The command opens the menu once. The caller reads `enabled` on that list and decides the next command.

A list or menu read while load is unfinished uses this message: List may be incomplete, inspect load state.

## Bounds

- 100 rows per UI state page
- 100 children per descendant page
- link depth 8
