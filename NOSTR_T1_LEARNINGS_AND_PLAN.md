# Nostr on T1B1: Learnings and Implementation Plan

This document captures what we learned in the current session and the agreed implementation plan plus execution progress.

## Session learnings

## Environment and device state

- `trezorctl` is available inside `nix-shell`.
- `trezor` and `trezor ctl` are invalid commands; use `trezorctl`.
- Device detection can be intermittent (`No Trezor device found` appeared, then `get-features` worked).
- `trezorctl get-features` confirmed a connected Trezor One:
  - `model: '1'`
  - `fw_vendor: 'UNSAFE, DO NOT USE!'`
  - `initialized: False` (during this check)

## Build-system/model split

- `T1B1` is **legacy**, not core.
- Attempting `make build_firmware TREZOR_MODEL=T1B1` in `core/` fails because `core/embed/models/T1B1/*` does not exist.
- Correct build area for T1 is `legacy/`.

## Nostr support status (codebase facts)

### Host side (trezorctl/trezorlib)

- Nostr CLI commands exist:
  - `python/src/trezorlib/cli/nostr.py`
  - `python/src/trezorlib/nostr.py`

### Protocol definitions

- Nostr protobuf messages exist globally:
  - `common/protob/messages-nostr.proto`
  - `common/protob/messages.proto` includes message IDs 2001-2004

### Core firmware

- Core has Nostr app implementation:
  - `core/src/apps/nostr/get_pubkey.py`
  - `core/src/apps/nostr/sign_event.py`
- Core routes Nostr only under debug guard (`if __debug__`):
  - `core/src/apps/workflow_handlers.py`
- Core Nostr module itself halts in production mode (`if not __debug__`):
  - `core/src/apps/nostr/__init__.py`
- Device tests are marked for core models:
  - `tests/device_tests/nostr/test_nostr.py` uses `pytest.mark.models("core")`

### Legacy firmware (T1)

- Legacy protobuf map generation explicitly skips Nostr messages:
  - `legacy/firmware/protob/Makefile` (`SKIPPED_MESSAGES` includes Nostr message names)
- Generated map has no Nostr handlers:
  - `legacy/firmware/protob/messages_map.h`
- Legacy FSM currently does not expose Nostr capability:
  - `legacy/firmware/fsm_msg_common.h` capability list has no Nostr enum
- There are Nostr message IDs in generated protobuf headers, but no FSM implementation path wired in legacy.

## Interpretation

- The host stack can issue Nostr commands.
- The global protocol has Nostr message types.
- Core contains Nostr functionality (debug-gated).
- Legacy/T1 currently excludes Nostr in message mapping and has no handlers.

So, for T1B1, Nostr is currently not implemented end-to-end in firmware.

## Implementation plan (pre-execution)

This section is the plan to execute next; no code changes from this plan are applied yet.

1. Baseline and reproducibility

- Initialize a throwaway T1 device profile and confirm current failure mode for:
  - `trezorctl nostr get-pubkey`
  - `trezorctl nostr sign-event`
- Capture baseline logs for PR description.

2. Enable legacy message plumbing

- Remove Nostr entries from `SKIPPED_MESSAGES` in:
  - `legacy/firmware/protob/Makefile`
- Regenerate `messages_map.h` and related generated files via legacy protob build pipeline.
- Verify Nostr message IDs appear in legacy incoming/outgoing map entries.

3. Add legacy FSM handlers (phase 1: pubkey)

- Implement `fsm_msgNostrGetPubkey` in legacy FSM path.
- Validate path handling against expected derivation (same template currently used by CLI: `m/44h/1237h/{account}h/0/0`).
- Return `NostrPubkey` as 32-byte x-only key (consistent with core behavior).

4. Add legacy FSM handlers (phase 2: sign-event)

- Implement `fsm_msgNostrSignEvent`.
- Match event serialization/signing semantics used in core (`NIP-01` layout currently used in core app).
- Produce `NostrEventSignature` with:
  - `pubkey`
  - `id` (sha256 serialized event)
  - `signature` (BIP340 Schnorr)

5. Crypto integration for legacy

- Reuse available BIP340 implementation in `crypto/zkp_bip340.*`.
- Add required legacy includes/build wiring to call BIP340 helper(s) from FSM Nostr handlers.

6. Capabilities and UX

- Decide whether to add Nostr to `Features.capabilities` for legacy now or in follow-up.
- Add user confirmation UI for sign-event aligned with legacy UX conventions.

7. Tests

- Add/extend tests for T1-compatible Nostr flow.
- Reuse vectors from `tests/device_tests/nostr/test_nostr.py` where possible.
- Verify both positive and rejection/cancel paths.

8. PR strategy

- Prefer two PRs for faster review:
  - PR1: plumbing + `get-pubkey`
  - PR2: `sign-event` + UX + tests
- Include clear risk/scope notes (experimental/feature parity with core semantics).

## Execution log (current session)

The following implementation work has now started.

### Completed edits

- Enabled legacy protobuf pipeline to include Nostr definitions:
  - Updated `legacy/firmware/protob/Makefile`
  - Added `legacy/firmware/protob/messages-nostr.proto`
  - Added `legacy/firmware/protob/messages-nostr.options`
- Wired Nostr protobuf object into legacy firmware build:
  - Updated `legacy/firmware/Makefile` to include `protob/messages-nostr.pb.o`
- Added legacy FSM API declarations and includes:
  - Updated `legacy/firmware/fsm.h`
  - Updated `legacy/firmware/fsm.c` to include `fsm_msg_nostr.h`
- Implemented initial legacy Nostr handlers:
  - Added `legacy/firmware/fsm_msg_nostr.h`
  - Implemented:
    - `fsm_msgNostrGetPubkey`
    - `fsm_msgNostrSignEvent`
  - Includes event-id hashing and BIP340 signing path.

### Local toolchain blocker encountered

- Running `make` in `legacy/firmware/protob` now requests `messages-nostr.pb` as expected.
- Generation failed in this agent environment because `protoc` is not installed here.
- Error seen:
  - `make: protoc: No such file or directory`

### Additional blocker observed on user machine

- In the `(trezor-firmware) (base)` conda shell, `uv run ./script/cibuild` progressed but failed with:
  - `arm-none-eabi-gcc: No such file or directory`
- This indicates the ARM cross-compiler toolchain is not available in that shell.
- Required build-time binaries for this phase are:
  - `protoc`
  - `nanopb_generator`
  - `arm-none-eabi-gcc`

### Additional blocker observed during protobuf map generation

- `make` in `legacy/firmware/protob` failed with:
  - `ModuleNotFoundError: No module named 'google'`
- Root cause: Makefile `PYTHON ?= python` used an interpreter without `google.protobuf`.
- Verified fix:
  - `uv sync`
  - `source .venv/bin/activate`
  - `make PYTHON=../../../.venv/bin/python`
- Result: protobuf generation succeeded and produced `messages-nostr.pb.[ch]`.

### New compile blocker after successful protobuf generation

- Legacy firmware build then failed with static assertions in `messages_map_limits.h`:
  - `MSG_IN_ENCODED_SIZE >= NostrSignEvent_size`
  - `MSG_IN_DECODED_SIZE >= sizeof(NostrSignEvent)`
- Cause: initial nanopb bounds in `messages-nostr.options` made `NostrSignEvent` too large for legacy message buffers.
- Mitigation applied in this branch:
  - Reduced bounds in `legacy/firmware/protob/messages-nostr.options`:
    - `NostrTag.key` from 64 -> 32
    - `NostrTag.value` from 256 -> 128
    - `NostrTag.extra` count from 8 -> 2
    - `NostrTag.extra` size from 256 -> 64
    - `NostrSignEvent.tags` count from 16 -> 8
    - `NostrSignEvent.content` from 1024 -> 512

### Runtime blocker after successful flash

- After flashing and initializing device, `trezorctl nostr get-pubkey` returned:
  - `ProcessError: Failed to derive public key`
- Root cause in first implementation:
  - Handler attempted `zkp_bip340_get_public_key(node->private_key, ...)` and failed on-device.
- Fix applied:
  - Use `hdnode_fill_public_key((HDNode *)node)` and return x-only key as `node->public_key + 1`.
  - Same pubkey source now used in `NostrSignEvent` response.

### Updated next steps in shell with full toolchain

From `~/trezor-firmware` inside a shell where all required tools are available:

```bash
which protoc
which nanopb_generator
which arm-none-eabi-gcc
```

Then regenerate protobuf outputs:

```bash
cd legacy/firmware/protob
make clean
make
```

If `google.protobuf` import fails, use:

```bash
make PYTHON=../../../.venv/bin/python
```

Then build firmware:

```bash
cd ~/trezor-firmware/legacy
uv run ./script/setup
uv run ./script/cibuild
```

Then test on device (initialized throwaway wallet):

```bash
trezorctl nostr get-pubkey
trezorctl nostr sign-event '{"created_at":1737396950,"kind":1,"tags":[],"content":"Hello, world"}'
```

If compilation or runtime errors appear, continue from this state and patch accordingly.

## Risks and open points

- Core Nostr is debug-gated; legacy feature should clearly state support level in PR text.
- Event serialization must match host expectations exactly; mismatches break interoperability.
- Device memory constraints and code-size impact must be monitored on T1.

## Quick references

- Host CLI: `python/src/trezorlib/cli/nostr.py`
- Host API: `python/src/trezorlib/nostr.py`
- Core routing: `core/src/apps/workflow_handlers.py`
- Core Nostr implementation: `core/src/apps/nostr/get_pubkey.py`, `core/src/apps/nostr/sign_event.py`
- Legacy proto skip list: `legacy/firmware/protob/Makefile`
- Legacy message map: `legacy/firmware/protob/messages_map.h`
- Legacy capabilities: `legacy/firmware/fsm_msg_common.h`
