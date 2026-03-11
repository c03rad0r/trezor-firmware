# Flashing Cheatsheet (This Session)

Quick commands to recover workflow without re-discovery.

## 1) Enter environment

```bash
cd ~/trezor-firmware
nix-shell
uv sync
source .venv/bin/activate
```

## 2) Verify tool

```bash
trezorctl --version
trezorctl list
```

If you type `trezor ctl` or `trezor`, it will fail. Use `trezorctl`.

## 3) Model routing

- `T1B1` (Trezor One): build in `legacy/`
- `T2T1`, `T2B1`, `T3B1`, `T3T1`, `T3W1`: build in `core/`

## 4) T1B1 build path (legacy)

```bash
cd ~/trezor-firmware/legacy
uv sync
source ../.venv/bin/activate
export PRODUCTION=0
uv run ./script/setup
uv run ./script/cibuild
```

Expected artifact (usually):

- `legacy/firmware/trezor.bin`

## 5) Upload to device

Put device in bootloader mode first, then:

```bash
trezorctl firmware update -f legacy/firmware/trezor.bin
```

## 6) If artifact path differs

```bash
ls ~/trezor-firmware/legacy/firmware
ls ~/trezor-firmware/build/legacy/firmware
```

## 7) Core-only commands (not for T1B1)

These are valid for core models, not Trezor One:

```bash
cd ~/trezor-firmware/core
make build_firmware TREZOR_MODEL=T2T1
make upload TREZOR_MODEL=T2T1
```

## 8) Nostr quick triage notes

- `trezorctl nostr` command group exists on host.
- If device is not initialized, Nostr calls fail with `NotInitialized`.
- Current T1 firmware path does not include Nostr handlers yet (implementation work tracked in `NOSTR_T1_LEARNINGS_AND_PLAN.md`).
