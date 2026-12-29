// Per-event queue of validated UTF-8 screen-reader announcements for BloodView.
// Accessed only on the owning host's render thread; drained via takeAnnouncements.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// Wire record: [polite: u8 (0 or 1)][len: u32 LE][utf8: len bytes].
#define BLOOD_ANDROID_ANNOUNCE_HEADER_BYTES 5u
// Keep UTF-16 AccessibilityEvent parcels well below Android's ~1 MiB Binder buffer.
#define BLOOD_ANDROID_MAX_ANNOUNCE_BYTES    (64u * 1024u)
#define BLOOD_ANDROID_MAX_ANNOUNCE_QUEUE    16u

typedef struct BloodAndroidAnnouncements {
    uint8_t *buf;
    size_t   len;
    size_t   cap;
    size_t   payload_bytes;
    uint32_t count;
} BloodAndroidAnnouncements;

// Strict RFC 3629 UTF-8 validator (Unicode Table 3-7). Rejects overlong forms,
// UTF-16 surrogates, code points above U+10FFFF, stray continuations, and truncation.
static inline bool blood_android_valid_utf8(const uint8_t *src, size_t len) {
    if (len == 0u) return true;
    if (src == NULL) return false;
    size_t i = 0u;
    while (i < len) {
        uint8_t b0 = src[i];
        if (b0 < 0x80u) {
            i += 1u;
            continue;
        }
        size_t need = 0u;
        uint8_t lo = 0x80u;
        uint8_t hi = 0xBFu;
        if (b0 >= 0xC2u && b0 <= 0xDFu) {
            need = 2u;
        } else if (b0 >= 0xE0u && b0 <= 0xEFu) {
            need = 3u;
            if (b0 == 0xE0u) lo = 0xA0u;
            if (b0 == 0xEDu) hi = 0x9Fu;
        } else if (b0 >= 0xF0u && b0 <= 0xF4u) {
            need = 4u;
            if (b0 == 0xF0u) lo = 0x90u;
            if (b0 == 0xF4u) hi = 0x8Fu;
        } else {
            return false;
        }
        if (need > len - i) return false;
        for (size_t k = 1u; k < need; ++k) {
            uint8_t bk = src[i + k];
            uint8_t clo = (k == 1u) ? lo : 0x80u;
            uint8_t chi = (k == 1u) ? hi : 0xBFu;
            if (bk < clo || bk > chi) return false;
        }
        i += need;
    }
    return true;
}

static inline bool blood_android_announce_push(
    BloodAndroidAnnouncements *q, const uint8_t *text, uint64_t len, bool polite) {
    if (q == NULL || text == NULL || len == 0uLL) return false;
    if (q->count >= BLOOD_ANDROID_MAX_ANNOUNCE_QUEUE) return false;
    if (q->payload_bytes > BLOOD_ANDROID_MAX_ANNOUNCE_BYTES) return false;
    if (len > BLOOD_ANDROID_MAX_ANNOUNCE_BYTES - q->payload_bytes) return false;
    size_t n = (size_t)len;
    if (!blood_android_valid_utf8(text, n)) return false;

    const size_t max_buf =
        (size_t)BLOOD_ANDROID_MAX_ANNOUNCE_QUEUE * BLOOD_ANDROID_ANNOUNCE_HEADER_BYTES +
        (size_t)BLOOD_ANDROID_MAX_ANNOUNCE_BYTES;
    size_t entry = BLOOD_ANDROID_ANNOUNCE_HEADER_BYTES + n;
    if (q->len > max_buf || entry > max_buf - q->len) return false;
    size_t need = q->len + entry;
    if (need > q->cap) {
        size_t new_cap = q->cap == 0u ? 128u : q->cap;
        while (new_cap < need) {
            new_cap = new_cap > max_buf / 2u ? max_buf : new_cap * 2u;
        }
        uint8_t *grown = realloc(q->buf, new_cap);
        if (grown == NULL) return false;
        q->buf = grown;
        q->cap = new_cap;
    }

    uint8_t *dst = q->buf + q->len;
    uint32_t ulen = (uint32_t)n;
    dst[0] = polite ? 1u : 0u;
    dst[1] = (uint8_t)(ulen & 0xFFu);
    dst[2] = (uint8_t)((ulen >> 8u) & 0xFFu);
    dst[3] = (uint8_t)((ulen >> 16u) & 0xFFu);
    dst[4] = (uint8_t)((ulen >> 24u) & 0xFFu);
    memcpy(dst + BLOOD_ANDROID_ANNOUNCE_HEADER_BYTES, text, n);
    q->len = need;
    q->payload_bytes += n;
    q->count += 1u;
    return true;
}

static inline void blood_android_announce_clear(BloodAndroidAnnouncements *q) {
    if (q == NULL) return;
    q->len = 0u;
    q->payload_bytes = 0u;
    q->count = 0u;
}

static inline void blood_android_announce_close(BloodAndroidAnnouncements *q) {
    if (q == NULL) return;
    free(q->buf);
    *q = (BloodAndroidAnnouncements){ 0 };
}
