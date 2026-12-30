/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "lj1000.h"

#include <stdlib.h>
#include <string.h>

struct zbuf {
    uint8_t* data;
    size_t len;
    size_t cap;
};

static int zreserve(struct zbuf* z, size_t extra) {
    size_t cap;
    uint8_t* p;
    if (z->len + extra <= z->cap) {
        return 0;
    }
    cap = z->cap ? z->cap : 4096;
    while (cap < z->len + extra) {
        cap *= 2;
    }
    p = realloc(z->data, cap);
    if (!p) {
        return -1;
    }
    z->data = p;
    z->cap = cap;
    return 0;
}

static int zput(struct zbuf* z, const void* src, size_t n) {
    if (zreserve(z, n) < 0) {
        return -1;
    }
    memcpy(z->data + z->len, src, n);
    z->len += n;
    return 0;
}

static void be32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static void be16(uint8_t* p, uint16_t v) {
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

static int zchunk_header(struct zbuf* z, uint32_t size, uint32_t type, uint32_t items) {
    uint8_t h[16];
    be32(h + 0, size);
    be32(h + 4, type);
    be32(h + 8, items);
    be16(h + 12, 0);
    be16(h + 14, 0x5a5a);
    return zput(z, h, sizeof(h));
}

static int zitem(struct zbuf* z, uint16_t id, uint32_t value) {
    uint8_t it[12];
    be32(it + 0, 12);
    be16(it + 4, id);
    it[6] = 1;
    it[7] = 0;
    be32(it + 8, value);
    return zput(z, it, sizeof(it));
}

static int zempty(struct zbuf* z, uint32_t type) {
    return zchunk_header(z, 16, type, 0);
}

static void fill_bih(uint8_t* bih, int width, int height) {
    memset(bih, 0, 20);
    bih[2] = 1;
    be32(bih + 4, (uint32_t)width);
    be32(bih + 8, (uint32_t)height);
    be32(bih + 12, 128);
    bih[16] = 0x00;
    bih[17] = 0x00;
    bih[18] = 0x03;
    bih[19] = 0x5c;
}

static int zpage(struct zbuf* z, const struct lj1000_page* page) {
    uint8_t* bits = NULL;
    uint8_t* bie = NULL;
    size_t bie_len = 0;
    const uint8_t* bid;
    size_t bid_len;
    int stride;
    uint32_t start_size;
    uint32_t bid_payload;
    uint32_t bid_size;
    uint8_t bih[20];
    int rc = -1;

    stride = lj1000_jbig_stride(page->width);
    bits = malloc((size_t)stride * (size_t)page->height);
    if (!bits) {
        return -1;
    }
    if (lj1000_halftone(page->gray, page->width, page->height, bits, stride) < 0) {
        goto out;
    }
    if (lj1000_jbig_encode(bits, page->width, page->height, stride, &bie, &bie_len) < 0) {
        goto out;
    }
    if (bie_len < 20) {
        goto out;
    }
    /* JBIG-KIT writes a BIH then BID. Keep the encoder BID and force our BIH. */
    bid = bie + 20;
    bid_len = bie_len - 20;
    fill_bih(bih, page->width, page->height);

    /* Live printed job used 13 items in reverse order. Firmware stores by ID. */
    start_size = 16 + 13 * 12;
    if (zchunk_header(z, start_size, 2, 13) < 0) {
        goto out;
    }
    if (zitem(z, 23, 0) < 0 || zitem(z, 22, 1) < 0 || zitem(z, 18, (uint32_t)page->height) < 0 ||
        zitem(z, 17, (uint32_t)page->width) < 0 || zitem(z, 16, 1) < 0 ||
        zitem(z, 13, (uint32_t)page->height) < 0 || zitem(z, 12, (uint32_t)page->width) < 0 ||
        zitem(z, 7, 1) < 0 || zitem(z, 9, (uint32_t)page->dpi) < 0 ||
        zitem(z, 8, (uint32_t)page->dpi) < 0 || zitem(z, 5, 7) < 0 || zitem(z, 4, 1) < 0 ||
        zitem(z, 3, (uint32_t)page->paper) < 0) {
        goto out;
    }

    if (zchunk_header(z, 36, 4, 0) < 0 || zput(z, bih, 20) < 0) {
        goto out;
    }

    /* Windows starts another type-5 chunk at 64 KiB. */
    {
        size_t off = 0;
        do {
            size_t payload = bid_len - off;
            if (payload > 65536) {
                payload = 65536;
            }
            bid_payload = (uint32_t)payload;
            bid_size = 16 + bid_payload;
            if (off + payload == bid_len && (bid_size % 16)) {
                bid_size += 16 - (bid_size % 16);
            }
            if (zchunk_header(z, bid_size, 5, 0) < 0 || zput(z, bid + off, payload) < 0) {
                goto out;
            }
            if (bid_size > 16 + bid_payload) {
                uint8_t pad[16] = {0};
                if (zput(z, pad, bid_size - 16 - bid_payload) < 0) {
                    goto out;
                }
            }
            off += payload;
        } while (off < bid_len);
    }
    if (zempty(z, 6) < 0 || zempty(z, 3) < 0) {
        goto out;
    }
    rc = 0;
out:
    free(bits);
    free(bie);
    return rc;
}

int lj1000_build_zjs_job(const struct lj1000_page* pages, int npages, uint8_t** out,
                         size_t* out_len) {
    struct zbuf z = {0};
    int i;
    uint32_t start_doc = 16 + 12 * 2;

    if (!pages || npages <= 0 || !out || !out_len) {
        return -1;
    }
    if (zput(&z, "JZJZ", 4) < 0) {
        goto fail;
    }
    if (zchunk_header(&z, start_doc, 0, 2) < 0 || zitem(&z, 0, 0) < 0 || zitem(&z, 2, 1) < 0) {
        goto fail;
    }
    for (i = 0; i < npages; i++) {
        if (zpage(&z, &pages[i]) < 0) {
            goto fail;
        }
    }
    if (zempty(&z, 1) < 0) {
        goto fail;
    }
    *out = z.data;
    *out_len = z.len;
    return 0;
fail:
    free(z.data);
    return -1;
}
