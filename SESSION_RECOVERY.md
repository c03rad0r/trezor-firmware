# Trezor Firmware Session Recovery

This file captures what we already validated so a new chat/session can resume quickly.

## Current repo state

- Repository: `~/trezor-firmware`
- Submodules: initialized and checked out successfully.
- You entered `nix-shell` from repo root.
- `trezorctl` is available inside `nix-shell`.
- `trezor` and `trezor ctl` are **not** valid commands.

## What happened and why

You tried building Trezor One from `core/`:

```bash
cd ~/trezor-firmware/core
make build_firmware TREZOR_MODEL=T1B1
```

This failed with missing files like:

- `core/embed/models/T1B1/config.mk`
- `core/embed/models/T1B1/memory.h`

Reason:

- `T1B1` (Trezor One) is built from `legacy/`, not `core/`.
- `core/` targets models like `T2T1`, `T2B1`, `T3B1`, `T3T1`, `T3W1`.

## Confirmed command availability

Inside `nix-shell`, this works:

```bash
trezorctl
```

And shows the command tree including:

- `firmware`
- `device`
- `list`
- `get-features`

### Additional CLI observations from this session

- `trezorctl nostr` exists and exposes:
  - `get-pubkey`
  - `sign-event`
- `trezorctl nostr get-pubkey` initially returned `No Trezor device found` (intermittent USB/discovery state).
- `trezorctl get-features` succeeded afterward and showed a connected T1 device:
  - `model: '1'`
  - `major_version: 1`, `minor_version: 14`, `patch_version: 2`
  - `initialized: False` at that moment
- After device was reachable, `trezorctl nostr get-pubkey` returned:
  - `NotInitialized: Device not initialized`

This means transport + host CLI wiring is present; the device still must be initialized before app-level calls can proceed.

## Known-good build/flash direction for Trezor One (T1B1)

Use `legacy/` for build, then `trezorctl firmware update` for upload in bootloader mode.

### Build (legacy)

```bash
cd ~/trezor-firmware
nix-shell
cd legacy
uv sync
source ../.venv/bin/activate
export PRODUCTION=0
uv run ./script/setup
uv run ./script/cibuild
```

### Upload (device in bootloader mode)

```bash
trezorctl firmware update -f legacy/firmware/trezor.bin
```

If that path differs on your checkout, inspect:

```bash
ls legacy/firmware
ls build/legacy/firmware
```

## Important safety notes

- Installing unofficial/custom firmware can wipe device storage/seed.
- Do not test this on a funded production wallet.
- For custom firmware on legacy, keep `PRODUCTION=0`.
