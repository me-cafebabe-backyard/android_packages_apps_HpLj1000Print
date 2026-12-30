/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "lj1000.h"

#include <stdlib.h>
#include <string.h>

int lj1000_halftone(const uint8_t *gray, int width, int height, uint8_t *bits,
                    int stride)
{
    int x;
    int y;
    int *err;
    int *next;

    if (!gray || !bits || width <= 0 || height <= 0 ||
        stride < lj1000_jbig_stride(width)) {
        return -1;
    }

    err = calloc((size_t)width + 2, sizeof(int));
    next = calloc((size_t)width + 2, sizeof(int));
    if (!err || !next) {
        free(err);
        free(next);
        return -1;
    }

    memset(bits, 0, (size_t)stride * (size_t)height);
    for (y = 0; y < height; y++) {
        memset(next, 0, ((size_t)width + 2) * sizeof(int));
        for (x = 0; x < width; x++) {
            int old = gray[y * width + x] + err[x + 1];
            int newv;
            int quant;
            if (old < 0) {
                old = 0;
            } else if (old > 255) {
                old = 255;
            }
            /* Dark pixels become set bits so they print black. */
            if (old < 128) {
                bits[y * stride + (x / 8)] |= (uint8_t)(0x80 >> (x % 8));
                newv = 0;
            } else {
                newv = 255;
            }
            quant = old - newv;
            err[x + 2] += quant * 7 / 16;
            next[x] += quant * 3 / 16;
            next[x + 1] += quant * 5 / 16;
            next[x + 2] += quant * 1 / 16;
        }
        memcpy(err, next, ((size_t)width + 2) * sizeof(int));
    }

    free(err);
    free(next);
    return 0;
}

void lj1000_make_test_page(uint8_t *gray, int width, int height)
{
    int x;
    int y;
    int box = width / 8;
    int x0 = width / 4;
    int y0 = height / 4;

    memset(gray, 255, (size_t)width * (size_t)height);
    for (x = 0; x < width; x++) {
        gray[x] = 0;
        gray[(height - 1) * width + x] = 0;
    }
    for (y = 0; y < height; y++) {
        gray[y * width] = 0;
        gray[y * width + (width - 1)] = 0;
    }
    for (y = y0; y < y0 + box && y < height; y++) {
        for (x = x0; x < x0 + box && x < width; x++) {
            gray[y * width + x] = 0;
        }
    }
}
