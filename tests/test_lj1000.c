/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "lj1000.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

static void expect(int cond, const char* msg) {
    if (!cond) {
        fprintf(stderr, "FAIL: %s\n", msg);
        failures++;
    }
}

static uint32_t read_be32(const uint8_t* p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

int main(void) {
    int w;
    int h;
    uint8_t gray[64 * 64];
    struct lj1000_page page;
    uint8_t* zjs = NULL;
    size_t zjs_len = 0;
    struct lj1000_status st;
    char pjl[512];
    uint8_t bie_head[20];
    uint8_t* bits;
    uint8_t* bie = NULL;
    size_t bie_len = 0;
    int stride;

    expect(lj1000_paper_raster(LJ1000_PAPER_LETTER, 600, &w, &h) == 0, "letter");
    expect(w == 4896 && h == 6368, "letter 600 raster");
    expect(lj1000_paper_raster(LJ1000_PAPER_A4, 600, &w, &h) == 0, "a4");
    expect(w == 4736 && h == 6816, "a4 600 raster");
    expect(lj1000_paper_raster(LJ1000_PAPER_A4, 300, &w, &h) == 0, "a4 300");
    expect(w == 2368 && h == 3392, "a4 300 raster");

    expect(lj1000_parse_status("@PJL INFO STATUS\r\nCODE=10001\r\nDISPLAY=\"\"\r\n"
                               "ONLINE=TRUE\r\n",
                               &st) == 0,
           "parse ready");
    expect(st.code == 10001 && st.online == 1, "ready fields");
    expect(lj1000_parse_status("CODE=40021\r\nONLINE=TRUE\r\n", &st) == 0, "parse cover");
    expect(st.code == 40021, "cover code");

    expect(lj1000_build_pjl_preamble(pjl, sizeof(pjl)) > 0, "preamble");
    expect(strstr(pjl, "ENTER LANGUAGE=ZJS") != NULL, "preamble language");
    expect(lj1000_build_pjl_trailer(pjl, sizeof(pjl)) > 0, "trailer");
    expect(strstr(pjl, "@PJL EOJ") != NULL, "trailer eoj");

    memset(gray, 255, sizeof(gray));
    lj1000_make_test_page(gray, 64, 64);
    page.paper = LJ1000_PAPER_A4;
    page.dpi = 600;
    page.copies = 1;
    page.gray = gray;
    page.width = 64;
    page.height = 64;
    expect(lj1000_build_zjs_job(&page, 1, &zjs, &zjs_len) == 0, "zjs job");
    expect(zjs_len > 32, "zjs length");
    expect(memcmp(zjs, "JZJZ", 4) == 0, "magic");
    expect(read_be32(zjs + 8) == 0, "start doc type");
    expect(zjs[0x12] == 0x5a && zjs[0x13] == 0x5a, "ZZ signature");
    expect(read_be32(zjs + 0x2c) == 16 + 13 * 12, "start page size");
    expect(read_be32(zjs + 0x30) == 2, "start page type");
    expect(read_be32(zjs + 0x34) == 13, "start page item count");
    {
        size_t off = 4;
        int type5 = 0;
        while (off + 16 <= zjs_len) {
            uint32_t size = read_be32(zjs + off);
            uint32_t type = read_be32(zjs + off + 4);
            expect(size >= 16 && off + size <= zjs_len, "chunk bounds");
            if (type == 5) {
                type5++;
                expect(size <= 16 + 65536, "bid chunk max");
            }
            if (size < 16) {
                break;
            }
            off += size;
        }
        expect(type5 >= 1, "bid chunk");
        expect(off == zjs_len, "zjs consumed");
    }

    stride = lj1000_jbig_stride(64);
    bits = calloc((size_t)stride, 64);
    expect(bits != NULL, "bits");
    expect(lj1000_halftone(gray, 64, 64, bits, stride) == 0, "halftone");
    expect(lj1000_jbig_encode(bits, 64, 64, stride, &bie, &bie_len) == 0, "jbig");
    expect(bie_len >= 20, "bie length");
    memcpy(bie_head, bie, 20);
    expect(bie_head[2] == 1, "bih planes");
    expect(bie_head[16] == 0x00, "bih Mx");
    expect(bie_head[17] == 0x00, "bih My");
    expect(bie_head[19] == 0x5c, "bih options");
    expect(((bie_head[12] << 24) | (bie_head[13] << 16) | (bie_head[14] << 8) | bie_head[15]) ==
                   128,
           "bih L0");
    for (size_t i = 20; i + 1 < bie_len; i++) {
        expect(!(bie[i] == 0xff && bie[i + 1] == 0x06), "no ATMOVE");
        if (bie[i] == 0xff && bie[i + 1] == 0x06) {
            break;
        }
    }

    free(bits);
    free(bie);
    free(zjs);
    if (failures) {
        fprintf(stderr, "%d failures\n", failures);
        return 1;
    }
    printf("ok\n");
    return 0;
}
