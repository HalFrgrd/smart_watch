#!/usr/bin/env python3
"""
Reboot the on-board SmartWatch STM32L432 CMSIS-DAP probe (0d28:0204) directly
into ST's Factory ROM USB DFU Bootloader (0483:df11) over USB — no BOOT0 jumper
or soldered buttons required.

Uses only Python standard library + Linux usbdevfs ioctls.
"""

import ctypes
import fcntl
import glob
import os
import sys

TARGET_VID = 0x0D28
TARGET_PID = 0x0204

USBDEVFS_CLAIMINTERFACE = 0x8004550F
USBDEVFS_RELEASEINTERFACE = 0x80045510


class UsbDevfsBulkTransfer(ctypes.Structure):
    _fields_ = [
        ("ep", ctypes.c_uint),
        ("len", ctypes.c_uint),
        ("timeout", ctypes.c_uint),
        ("data", ctypes.c_void_p),
    ]


# _IOWR('U', 2, struct usbdevfs_bulktransfer) on 64-bit Linux (sizeof = 24)
USBDEVFS_BULK = 0xC0185502


def find_usb_device(vid: int, pid: int) -> str | None:
    for dev_dir in sorted(glob.glob("/sys/bus/usb/devices/[0-9]*-[0-9]*")):
        vid_path = os.path.join(dev_dir, "idVendor")
        pid_path = os.path.join(dev_dir, "idProduct")
        if not (os.path.exists(vid_path) and os.path.exists(pid_path)):
            continue
        try:
            v = int(open(vid_path).read().strip(), 16)
            p = int(open(pid_path).read().strip(), 16)
            if v == vid and p == pid:
                busnum = int(open(os.path.join(dev_dir, "busnum")).read().strip())
                devnum = int(open(os.path.join(dev_dir, "devnum")).read().strip())
                return f"/dev/bus/usb/{busnum:03d}/{devnum:03d}"
        except OSError:
            continue
    return None


def main() -> int:
    dev_node = find_usb_device(TARGET_VID, TARGET_PID)
    if not dev_node:
        print(f"SmartWatch CMSIS-DAP ({TARGET_VID:04x}:{TARGET_PID:04x}) not found on USB.")
        print("Check `lsusb` — if you already see 0483:df11, it is already in DFU mode!")
        return 1

    print(f"Found SmartWatch CMSIS-DAP at {dev_node} — sending DFU reboot command...")
    fd = os.open(dev_node, os.O_RDWR)
    try:
        iface = ctypes.c_uint(0)
        fcntl.ioctl(fd, USBDEVFS_CLAIMINTERFACE, iface)
        try:
            tx_buf = ctypes.create_string_buffer(b"\x80DFU!", 64)
            bulk_out = UsbDevfsBulkTransfer(
                ep=0x01,
                len=5,
                timeout=1000,
                data=ctypes.cast(tx_buf, ctypes.c_void_p),
            )
            fcntl.ioctl(fd, USBDEVFS_BULK, bulk_out)

            rx_buf = ctypes.create_string_buffer(64)
            bulk_in = UsbDevfsBulkTransfer(
                ep=0x81,
                len=64,
                timeout=1000,
                data=ctypes.cast(rx_buf, ctypes.c_void_p),
            )
            n = fcntl.ioctl(fd, USBDEVFS_BULK, bulk_in)
            rsp = rx_buf.raw[:n]
            if len(rsp) >= 2 and rsp[0] == 0x80 and rsp[1] == 0x00:
                print("Success! STM32 acknowledged and is rebooting into ROM USB DFU (0483:df11).")
            else:
                print(f"Unexpected response: {rsp.hex()}")
                return 1
        finally:
            try:
                fcntl.ioctl(fd, USBDEVFS_RELEASEINTERFACE, iface)
            except OSError:
                pass
    finally:
        os.close(fd)

    return 0


if __name__ == "__main__":
    sys.exit(main())
