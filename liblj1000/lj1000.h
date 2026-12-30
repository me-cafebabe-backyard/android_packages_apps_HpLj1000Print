/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef LJ1000_H
#define LJ1000_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LJ1000_VID 0x03f0
#define LJ1000_PID 0x0517
#define LJ1000_EP_OUT 0x01
#define LJ1000_EP_IN 0x81
#define LJ1000_USB_CHUNK 4096
#define LJ1000_FW_WAIT_MS 4000

#define LJ1000_PAPER_LETTER 1
#define LJ1000_PAPER_A4 9

#define LJ1000_CODE_READY 10001
#define LJ1000_CODE_BUSY 10002
#define LJ1000_CODE_INIT 10003
#define LJ1000_CODE_PAPER 11000
#define LJ1000_CODE_COVER 40021
#define LJ1000_CODE_JAM 40022
#define LJ1000_CODE_JAM_ALT 40023

typedef struct lj1000_usb lj1000_usb;

struct lj1000_usb_ops {
    void *ctx;
    /* Return bytes transferred, or a negative error. */
    int (*bulk_out)(void *ctx, const uint8_t *buf, int len, unsigned timeout_ms);
    int (*bulk_in)(void *ctx, uint8_t *buf, int len, unsigned timeout_ms);
    int (*get_device_id)(void *ctx, char *buf, int buflen);
    int (*reopen)(void *ctx);
    void (*sleep_ms)(void *ctx, unsigned ms);
};

struct lj1000_usb {
    struct lj1000_usb_ops ops;
};

struct lj1000_page {
    int paper;
    int dpi;
    int copies;
    const uint8_t *gray; /* 8-bit grayscale, row-major, width x height */
    int width;
    int height;
};

struct lj1000_status {
    int code;
    int online;
    char display[64];
    char raw[512];
};

int lj1000_muldiv(int n, int a, int b);
int lj1000_paper_raster(int paper, int dpi, int *width, int *height);
int lj1000_jbig_stride(int width);

int lj1000_halftone(const uint8_t *gray, int width, int height, uint8_t *bits,
                    int stride);
void lj1000_make_test_page(uint8_t *gray, int width, int height);

int lj1000_jbig_encode(const uint8_t *bits, int width, int height, int stride,
                       uint8_t **out, size_t *out_len);

int lj1000_build_pjl_preamble(char *buf, size_t buflen);
int lj1000_build_pjl_trailer(char *buf, size_t buflen);
int lj1000_build_pjl_status_query(char *buf, size_t buflen);
int lj1000_parse_status(const char *reply, struct lj1000_status *st);
const char *lj1000_status_text(int code);

int lj1000_build_zjs_job(const struct lj1000_page *pages, int npages,
                         uint8_t **out, size_t *out_len);

int lj1000_write_all(lj1000_usb *usb, const uint8_t *buf, size_t len);
int lj1000_drain_in(lj1000_usb *usb);
int lj1000_read_id(lj1000_usb *usb, char *buf, int buflen);
int lj1000_id_has_fwver(const char *id);
int lj1000_upload_firmware(lj1000_usb *usb, const uint8_t *fw, size_t fw_len);
int lj1000_ensure_firmware(lj1000_usb *usb, const uint8_t *fw, size_t fw_len);
int lj1000_query_status(lj1000_usb *usb, struct lj1000_status *st);
int lj1000_wait_ready(lj1000_usb *usb, unsigned timeout_ms,
                      struct lj1000_status *st);
int lj1000_print_pages(lj1000_usb *usb, const uint8_t *fw, size_t fw_len,
                       const struct lj1000_page *pages, int npages,
                       struct lj1000_status *st);

#ifdef __cplusplus
}
#endif

#endif
