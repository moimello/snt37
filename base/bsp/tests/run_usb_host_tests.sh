#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Kerem Kilic (Ellic Studio)
# Shortened for SNT37 (2026-12-26): the host modes this copy of usb.c has (one MIDI device, no mass storage).
set -eu
cd "$(dirname "$0")/.."
D=$(mktemp -d)
trap 'rm -rf "$D"' EXIT HUP INT TERM
for f in "" "-DFELUCCA_USB_HOST_NAME=1"; do
    "${CC:-cc}" -std=c11 -O1 -w -fsanitize=address,undefined -Ichip -Itests/stub -DFELUCCA_UAC_AS_FIRST=0 \
        -DFELUCCA_UAC_CH=2 $f tests/usb_host_test.c -o "$D/t"
    "$D/t"
done
