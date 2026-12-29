# KaerisTasaan fork

This file tells later agents why this fork exists and how the branches work.

## Why this fork exists

The KaerisTasaan environment uses a specific installed Firestorm version: `Firestorm_Release_7.2.5.81788`.

This fork exists to:

- build that release on Linux
- add a bounded inventory MCP surface for the active Firestorm inventory panel

The inventory MCP work lives on the `fork` branch. It does not live on `master`.

## Branch design

- `master` is the original Firestorm line, plus the KaerisTasaan Cursor startup and this note. `master` can advance.
- `fork` starts at `Firestorm_Release_7.2.5.81788` and holds all KaerisTasaan work.
- `fork` holds the same Cursor startup files as `master`.

Do not move `fork` onto current `master`. The installed viewer is the release tag. If `master` advances, `fork` stays on that release tag. Copy each Cursor startup file change from `master` onto `fork`.

## Cursor startup

Cursor starts agents from `master`. Cursor reads `.cursor/environment.json` from `master`. `master` holds the origin Firestorm line. The Cursor startup files sit on `master` because Cursor requires those files on the default branch. `fork` holds the same Cursor startup files so a `fork` checkout still has `.cursor/start.sh`.

`master` and `fork` must contain:

- `.cursor/environment.json`
- `.cursor/Dockerfile`
- `.cursor/install.sh`
- `.cursor/start.sh`

`.cursor/install.sh` checks out `phoenix-firestorm` `origin/fork` and `outleap` `origin/fork`. It installs outleap `fork` into `/agent/repos/outleap/.venv` and builds the fork viewer with `ReleaseFS_open`, AVX2 on, OpenSim off, and channel `Firestorm-Releasex64`. After the build it returns the Firestorm checkout to the commit install started on. Boot git setup returns `phoenix-firestorm` and `outleap` to their default branches. Boot then runs `.cursor/start.sh`, which checks out both `fork` branches, starts PulseAudio, starts Chrome and Playwright MCP, and starts the gateway on port `8000` with inventory, Playwright, and workflow sessions. Start exits 0 only when inventory `tools/list`, workflow `tools/list`, and Playwright `browser_tabs` list answer.

A recurring check rebuilds this environment when a default branch of a repository in the environment has a new commit. A change on `phoenix-firestorm` `fork` or `outleap` `fork` leaves those default branches unchanged. That check then skips.

When `fork` changes, trigger a build by hand:

1. Open the [phoenix-firestorm environment](https://cursor.com/dashboard/cloud-agents/environments/e/d0d20174-daa1-11f1-8120-06b44be262b7).
2. Select Trigger build.
3. Wait until that build succeeds.
4. Start a new agent. That agent boots the new snapshot. An agent that is already running keeps the old snapshot.

Use Trigger build to put a new `fork` into the environment snapshot. Leave `master` as the origin Firestorm line plus the Cursor startup files.

## Related forks

Each related repository keeps original history on its default branch. KaerisTasaan work lives on `fork`.

- [KaerisTasaan/phoenix-firestorm `fork`](https://github.com/KaerisTasaan/phoenix-firestorm/tree/fork)
- [KaerisTasaan/outleap `fork`](https://github.com/KaerisTasaan/outleap/tree/fork)
- [KaerisTasaan/fs-build-variables `fork`](https://github.com/KaerisTasaan/fs-build-variables/tree/fork)
- [KaerisTasaan/autobuild `fork`](https://github.com/KaerisTasaan/autobuild/tree/fork)

## Bring master forward

`master` can advance to a newer Firestorm line.

This KaerisTasaan commit must stay as one commit on top of the Firestorm line, because Cursor reads the startup files from `master`.

To bring `master` forward, use one of these methods:

1. Merge the new Firestorm line into `master`.
2. Remove this KaerisTasaan commit, advance `master`, then add the same Cursor startup files and this note again as one commit on top of the new `master`.
