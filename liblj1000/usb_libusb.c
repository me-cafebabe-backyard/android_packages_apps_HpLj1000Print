/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "lj1000.h"
#include "usb_libusb.h"

#include <libusb-1.0/libusb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

struct host_usb {
    libusb_context *ctx;
    libusb_device_handle *handle;
};

static void host_sleep(void *ctx, unsigned ms)
{
    (void)ctx;
    usleep(ms * 1000);
}

static int host_bulk_out(void *ctx, const uint8_t *buf, int len,
                         unsigned timeout_ms)
{
    struct host_usb *h = ctx;
    int transferred = 0;
    int rc = libusb_bulk_transfer(h->handle, LJ1000_EP_OUT, (unsigned char *)buf,
                                  len, &transferred, timeout_ms);
    return rc == 0 ? transferred : -1;
}

static unsigned now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000u);
}

static int host_bulk_in(void *ctx, uint8_t *buf, int len, unsigned timeout_ms)
{
    struct host_usb *h = ctx;
    unsigned start = now_ms();

    /* The printer often returns a zero-length packet while idle. */
    for (;;) {
        int transferred = 0;
        unsigned elapsed = now_ms() - start;
        unsigned remain;
        int rc;

        if (elapsed >= timeout_ms) {
            return 0;
        }
        remain = timeout_ms - elapsed;
        rc = libusb_bulk_transfer(h->handle, LJ1000_EP_IN, buf, len,
                                  &transferred, remain);
        if (rc == LIBUSB_ERROR_TIMEOUT) {
            return 0;
        }
        if (rc != 0) {
            return -1;
        }
        if (transferred > 0) {
            return transferred;
        }
    }
}

static int host_get_id(void *ctx, char *buf, int buflen)
{
    struct host_usb *h = ctx;
    unsigned char tmp[1024];
    int rc = libusb_control_transfer(h->handle, 0xa1, 0, 0, 0, tmp, sizeof(tmp),
                                     2000);
    int idlen;
    if (rc < 2) {
        return -1;
    }
    idlen = (tmp[0] << 8) | tmp[1];
    if (idlen > rc) {
        idlen = rc;
    }
    if (idlen < 2) {
        return -1;
    }
    idlen -= 2;
    if (idlen >= buflen) {
        idlen = buflen - 1;
    }
    memcpy(buf, tmp + 2, (size_t)idlen);
    buf[idlen] = 0;
    return idlen;
}

static int host_open_handle(struct host_usb *h)
{
    int rc;
    if (h->handle) {
        libusb_release_interface(h->handle, 0);
        libusb_attach_kernel_driver(h->handle, 0);
        libusb_close(h->handle);
        h->handle = NULL;
    }
    h->handle = libusb_open_device_with_vid_pid(h->ctx, LJ1000_VID, LJ1000_PID);
    if (!h->handle) {
        return -1;
    }
    if (libusb_kernel_driver_active(h->handle, 0) == 1) {
        rc = libusb_detach_kernel_driver(h->handle, 0);
        if (rc != 0) {
            libusb_close(h->handle);
            h->handle = NULL;
            return -1;
        }
    }
    rc = libusb_claim_interface(h->handle, 0);
    if (rc != 0) {
        libusb_close(h->handle);
        h->handle = NULL;
        return -1;
    }
    return 0;
}

static int host_reopen(void *ctx)
{
    return host_open_handle(ctx);
}

int lj1000_usb_libusb_open(lj1000_usb *usb)
{
    struct host_usb *h = calloc(1, sizeof(*h));
    if (!h) {
        return -1;
    }
    if (libusb_init(&h->ctx) != 0) {
        free(h);
        return -1;
    }
    if (host_open_handle(h) < 0) {
        libusb_exit(h->ctx);
        free(h);
        return -1;
    }
    usb->ops.ctx = h;
    usb->ops.bulk_out = host_bulk_out;
    usb->ops.bulk_in = host_bulk_in;
    usb->ops.get_device_id = host_get_id;
    usb->ops.reopen = host_reopen;
    usb->ops.sleep_ms = host_sleep;
    return 0;
}

void lj1000_usb_libusb_close(lj1000_usb *usb)
{
    struct host_usb *h = usb->ops.ctx;
    if (!h) {
        return;
    }
    if (h->handle) {
        libusb_release_interface(h->handle, 0);
        libusb_attach_kernel_driver(h->handle, 0);
        libusb_close(h->handle);
    }
    libusb_exit(h->ctx);
    free(h);
    usb->ops.ctx = NULL;
}
