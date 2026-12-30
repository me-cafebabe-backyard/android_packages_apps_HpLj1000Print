/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef LJ1000_USB_LIBUSB_H
#define LJ1000_USB_LIBUSB_H

#include "lj1000.h"

int lj1000_usb_libusb_open(lj1000_usb* usb);
void lj1000_usb_libusb_close(lj1000_usb* usb);

#endif
