/*
 * This file is part of the Trezor project, https://trezor.io/
 *
 * Copyright (C) 2026 SatoshiLabs and contributors
 *
 * This library is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this library.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "sha2.h"
#include "zkp_bip340.h"

static void nostr_sha256_update_bytes(SHA256_CTX *ctx, const char *str,
                                      size_t len) {
  sha256_Update(ctx, (const uint8_t *)str, len);
}

static void nostr_sha256_update_cstr(SHA256_CTX *ctx, const char *str) {
  nostr_sha256_update_bytes(ctx, str, strlen(str));
}

static void nostr_sha256_update_u32(SHA256_CTX *ctx, uint32_t value) {
  char buf[10];
  size_t pos = sizeof(buf);

  do {
    pos--;
    buf[pos] = '0' + (value % 10);
    value /= 10;
  } while (value > 0);

  nostr_sha256_update_bytes(ctx, buf + pos, sizeof(buf) - pos);
}

static void nostr_sha256_update_json_string(SHA256_CTX *ctx, const char *str,
                                            size_t max_len) {
  static const char hexdigits[] = "0123456789abcdef";

  nostr_sha256_update_cstr(ctx, "\"");

  size_t len = strnlen(str, max_len);
  for (size_t i = 0; i < len; i++) {
    uint8_t ch = str[i];

    if (ch == '"' || ch == '\\') {
      char escaped[2] = {'\\', (char)ch};
      nostr_sha256_update_bytes(ctx, escaped, sizeof(escaped));
      continue;
    }

    if (ch <= 0x1F) {
      char unicode_escape[6] = {
          '\\', 'u', '0', '0', hexdigits[ch >> 4], hexdigits[ch & 0x0F]};
      nostr_sha256_update_bytes(ctx, unicode_escape, sizeof(unicode_escape));
      continue;
    }

    nostr_sha256_update_bytes(ctx, (const char *)&ch, 1);
  }

  nostr_sha256_update_cstr(ctx, "\"");
}

static void nostr_compute_event_id(const NostrSignEvent *msg,
                                   const uint8_t *pubkey,
                                   uint8_t event_id[SHA256_DIGEST_LENGTH]) {
  static const char hexdigits[] = "0123456789abcdef";
  char pubkey_hex[64];

  for (size_t i = 0; i < 32; i++) {
    pubkey_hex[i * 2] = hexdigits[pubkey[i] >> 4];
    pubkey_hex[i * 2 + 1] = hexdigits[pubkey[i] & 0x0F];
  }

  SHA256_CTX ctx;
  sha256_Init(&ctx);

  nostr_sha256_update_cstr(&ctx, "[0,\"");
  nostr_sha256_update_bytes(&ctx, pubkey_hex, sizeof(pubkey_hex));
  nostr_sha256_update_cstr(&ctx, "\",");

  nostr_sha256_update_u32(&ctx, msg->created_at);
  nostr_sha256_update_cstr(&ctx, ",");

  nostr_sha256_update_u32(&ctx, msg->kind);
  nostr_sha256_update_cstr(&ctx, ",[");

  for (size_t i = 0; i < msg->tags_count; i++) {
    const NostrTag *tag = &msg->tags[i];
    if (i != 0) {
      nostr_sha256_update_cstr(&ctx, ",");
    }

    nostr_sha256_update_cstr(&ctx, "[");
    nostr_sha256_update_json_string(&ctx, tag->key, sizeof(tag->key));

    if (tag->has_value) {
      nostr_sha256_update_cstr(&ctx, ",");
      nostr_sha256_update_json_string(&ctx, tag->value, sizeof(tag->value));
    }

    for (size_t j = 0; j < tag->extra_count; j++) {
      nostr_sha256_update_cstr(&ctx, ",");
      nostr_sha256_update_json_string(&ctx, tag->extra[j], sizeof(tag->extra[j]));
    }

    nostr_sha256_update_cstr(&ctx, "]");
  }

  nostr_sha256_update_cstr(&ctx, "],");
  nostr_sha256_update_json_string(&ctx, msg->content, sizeof(msg->content));
  nostr_sha256_update_cstr(&ctx, "]");

  sha256_Final(&ctx, event_id);
}

void fsm_msgNostrGetPubkey(const NostrGetPubkey *msg) {
  CHECK_INITIALIZED
  CHECK_PIN

  CHECK_PARAM(msg->address_n_count > 0, _("Missing key path"));

  const HDNode *node =
      fsm_getDerivedNode(SECP256K1_NAME, msg->address_n, msg->address_n_count, NULL);
  if (!node) return;

  if (!hdnode_fill_public_key((HDNode *)node)) {
    fsm_sendFailure(FailureType_Failure_ProcessError,
                    _("Failed to derive public key"));
    layoutHome();
    return;
  }

  RESP_INIT(NostrPubkey);
  memcpy(resp->pubkey.bytes, node->public_key + 1, 32);

  resp->pubkey.size = 32;
  msg_write(MessageType_MessageType_NostrPubkey, resp);
  layoutHome();
}

void fsm_msgNostrSignEvent(const NostrSignEvent *msg) {
  CHECK_INITIALIZED
  CHECK_PIN

  CHECK_PARAM(msg->address_n_count > 0, _("Missing key path"));

  const HDNode *node =
      fsm_getDerivedNode(SECP256K1_NAME, msg->address_n, msg->address_n_count, NULL);
  if (!node) return;

  if (!hdnode_fill_public_key((HDNode *)node)) {
    fsm_sendFailure(FailureType_Failure_ProcessError,
                    _("Failed to derive public key"));
    layoutHome();
    return;
  }

  char event_kind[10];
  size_t event_kind_pos = sizeof(event_kind);
  uint32_t event_kind_value = msg->kind;
  do {
    event_kind_pos--;
    event_kind[event_kind_pos] = '0' + (event_kind_value % 10);
    event_kind_value /= 10;
  } while (event_kind_value > 0);

  layoutDialogSwipe(&bmp_icon_question, _("Cancel"), _("Sign"), NULL,
                    _("Sign Nostr event?"), _("Kind"),
                    event_kind + event_kind_pos, NULL, NULL, NULL);
  if (!protectButton(ButtonRequestType_ButtonRequest_ProtectCall, false)) {
    fsm_sendFailure(FailureType_Failure_ActionCancelled, NULL);
    layoutHome();
    return;
  }

  if (!fsm_layoutSignMessage((const uint8_t *)msg->content,
                             strnlen(msg->content, sizeof(msg->content)))) {
    fsm_sendFailure(FailureType_Failure_ActionCancelled, NULL);
    layoutHome();
    return;
  }

  RESP_INIT(NostrEventSignature);
  memcpy(resp->pubkey.bytes, node->public_key + 1, 32);

  nostr_compute_event_id(msg, resp->pubkey.bytes, resp->id.bytes);

  uint8_t aux_input[32];
  random_buffer(aux_input, sizeof(aux_input));
  if (!zkp_bip340_sign_digest(node->private_key, resp->id.bytes,
                              resp->signature.bytes, aux_input)) {
    fsm_sendFailure(FailureType_Failure_ProcessError,
                    _("Error signing Nostr event"));
    layoutHome();
    return;
  }

  resp->pubkey.size = 32;
  resp->id.size = 32;
  resp->signature.size = 64;
  msg_write(MessageType_MessageType_NostrEventSignature, resp);
  layoutHome();
}
