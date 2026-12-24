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

Do not move `fork` onto current `master`. Cursor install checks out `fork` and builds that viewer. If `master` advances, `fork` stays on the release tag.

## Cursor startup

Cursor starts agents from `master`. `master` must contain:

- `.cursor/environment.json`
- `.cursor/Dockerfile`
- `.cursor/install.sh`
- `.cursor/start.sh`

`.cursor/install.sh` copies `.cursor/start.sh` to `/usr/local/lib/cloud-vm-start.sh`, then checks out `phoenix-firestorm` `origin/fork` and `outleap` `origin/fork`. It installs outleap `fork` into `/agent/repos/outleap/.venv` and builds the fork viewer with `ReleaseFS_open`, AVX2 on, OpenSim off, and channel `Firestorm-Releasex64`. Boot runs `/usr/local/lib/cloud-vm-start.sh`, which starts PulseAudio and the inventory gateway on port `8000`.

## Related forks

Each related repository keeps original history on its default branch. KaerisTasaan work lives on `fork`.

- [KaerisTasaan/phoenix-firestorm `fork`](https://github.com/KaerisTasaan/phoenix-firestorm/tree/fork)
- [KaerisTasaan/outleap `fork`](https://github.com/KaerisTasaan/outleap/tree/fork)
- [KaerisTasaan/fs-build-variables `fork`](https://github.com/KaerisTasaan/fs-build-variables/tree/fork)
- [KaerisTasaan/autobuild `fork`](https://github.com/KaerisTasaan/autobuild/tree/fork)

## Bring master forward

`master` can advance to a newer Firestorm line.

This KaerisTasaan commit must stay on `master`, because Cursor reads the startup files from `master`.

To bring `master` forward, use one of these methods:

1. Merge the new Firestorm line into `master`.
2. Remove this KaerisTasaan commit, advance `master`, then add the same Cursor startup files and this note again on top of the new `master`.
