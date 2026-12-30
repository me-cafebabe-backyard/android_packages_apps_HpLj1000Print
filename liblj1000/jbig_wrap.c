/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "lj1000.h"

#include "jbig.h"

#include <stdlib.h>
#include <string.h>

struct jbig_out {
    uint8_t* data;
    size_t len;
    size_t cap;
};

static void data_out(unsigned char* start, size_t len, void* file) {
    struct jbig_out* out = file;
    if (out->len + len > out->cap) {
        size_t cap = out->cap ? out->cap * 2 : 4096;
        uint8_t* p;
        while (cap < out->len + len) {
            cap *= 2;
        }
        p = realloc(out->data, cap);
        if (!p) {
            return;
        }
        out->data = p;
        out->cap = cap;
    }
    memcpy(out->data + out->len, start, len);
    out->len += len;
}

int lj1000_jbig_encode(const uint8_t* bits, int width, int height, int stride, uint8_t** out,
                       size_t* out_len) {
    struct jbg_enc_state se;
    struct jbig_out buf = {0};
    unsigned char* planes[1];
    uint8_t* packed = NULL;
    int y;

    if (!bits || !out || !out_len || width <= 0 || height <= 0) {
        return -1;
    }

    packed = malloc((size_t)lj1000_jbig_stride(width) * (size_t)height);
    if (!packed) {
        return -1;
    }
    for (y = 0; y < height; y++) {
        memcpy(packed + y * lj1000_jbig_stride(width), bits + y * stride,
               (size_t)lj1000_jbig_stride(width));
    }

    planes[0] = packed;
    jbg_enc_init(&se, (unsigned long)width, (unsigned long)height, 1, planes, data_out, &buf);
    /* Mx must stay 0. JBIG-KIT emits ATMOVE (FF 06) when Mx is non-zero,
     * and this printer stops decoding at that marker. */
    jbg_enc_options(&se, JBG_ILEAVE | JBG_SMID, JBG_LRLTWO | JBG_TPDON | JBG_TPBON | JBG_DPON, 128,
                    0, 0);
    jbg_enc_out(&se);
    jbg_enc_free(&se);
    free(packed);

    if (!buf.data || buf.len < 20) {
        free(buf.data);
        return -1;
    }
    for (size_t i = 20; i + 1 < buf.len; i++) {
        if (buf.data[i] == 0xff && buf.data[i + 1] == 0x06) {
            free(buf.data);
            return -1;
        }
    }
    *out = buf.data;
    *out_len = buf.len;
    return 0;
}
