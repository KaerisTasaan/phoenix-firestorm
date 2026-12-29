# User Inventory fetch

This page states why this fork changes user Inventory fetch and `getLoadState`.

## Why this change exists

Original `inventoryFetchCompleted` is true when the fetch queue holds no descendant of the user Inventory root. A user folder can still have an unknown version.

Original `start` with a null folder id does not queue work after recursive user Inventory fetch has started.

Original filter code fetches a folder with an unknown version only when `inventoryFetchInProgress` is false. A stalled fetch then waits for a human filter.

Original `getLoadState` reports `inventory_fetch_started`, `inventory_fetch_in_progress`, and `inventory_fetch_completed` in `user_inventory`. A caller cannot see loaded counts or whether a folder fetch is active.

## Required behavior

User Inventory is complete when every user Inventory folder has a known version, no user Inventory folder fetch is queued, and no user Inventory folder fetch is in flight.

`inventory_fetch_completed` is true only when user Inventory is complete.

When recursive user Inventory fetch has started, no folder fetch is queued, no folder fetch is in flight, and at least one user Inventory folder still has an unknown version, background fetch starts user Inventory fetch again.

Background fetch waits 0.3 seconds before it starts user Inventory fetch again.

A delayed or failed inventory reply leaves that folder eligible for a later fetch.

`getLoadState` keeps its current inputs. A call with no `folder_id` and no `item_id` stays a read.

`user_inventory` adds:

- loaded item count
- loaded folder count
- folder fetch active
- queued folder fetch count
- in-flight fetch count
- unknown-version folder count

Queued folder fetch count is the number of queued user Inventory folder fetches.

In-flight fetch count is the number of in-flight user Inventory folder fetches.
