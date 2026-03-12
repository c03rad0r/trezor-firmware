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

### Build environment learnings (latest)

- Running from `(trezor-firmware) (base)` (conda) is not sufficient for full firmware builds.
- `legacy/firmware/protob/make` can fail with:
  - `make: protoc: No such file or directory`
- `uv run ./script/cibuild` can fail later with:
  - `arm-none-eabi-gcc: No such file or directory`
- Conclusion: ensure shell has both protobuf tools and ARM GCC toolchain before `cibuild`.

Recommended preflight checks:

```bash
which protoc
which nanopb_generator
which arm-none-eabi-gcc
```

If any are missing, enter the project toolchain shell first (or install system packages).

### Protobuf Python interpreter fix

- Even with `protoc` present, `legacy/firmware/protob/make` may fail with:
  - `ModuleNotFoundError: No module named 'google'`
- Cause: `make` used a Python without `google.protobuf`.
- Fix used successfully:

```bash
cd ~/trezor-firmware
uv sync
source .venv/bin/activate
cd legacy/firmware/protob
make clean
make PYTHON=../../../.venv/bin/python
```

### Nostr message-size tuning for legacy buffers

- After protobuf generation succeeded, firmware compile failed in `messages_map_limits.h` with:
  - `_Static_assert(MSG_IN_ENCODED_SIZE >= NostrSignEvent_size, "msg buffer too small")`
  - `_Static_assert(MSG_IN_DECODED_SIZE >= sizeof(NostrSignEvent), "msg buffer too small")`
- Root cause: initial `messages-nostr.options` values produced a `NostrSignEvent` struct larger than legacy message buffers.
- Fix applied: reduced Nostr option bounds (tag/key/value/extra/content counts and sizes) in `legacy/firmware/protob/messages-nostr.options`.

### Runtime Nostr pubkey fix

- First runtime test after flashing returned:
  - `trezorctl nostr get-pubkey` -> `ProcessError: Failed to derive public key`
- Fix applied in `legacy/firmware/fsm_msg_nostr.h`:
  - derive compressed pubkey with `hdnode_fill_public_key`
  - return x-only pubkey as `node->public_key + 1`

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
