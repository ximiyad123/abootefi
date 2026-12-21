# abootefi (untested, never compiled after the direct-boot rework)
Build (needs clang + lld): `make`

ESP layout (every file in the root is optional if the partition or firmware provides it):

    EFI/BOOT/BOOTAA64.EFI
    boot.img            header v4, else boot_<slot>
    vendor_boot.img     header v4, else vendor_boot_<slot>
    init_boot.img       else init_boot_<slot>
    recovery.img        else recovery_<slot>; its ramdisk replaces the generic one
    dtb                 complete merged DTB; else the firmware FDT (often too minimal)
    bootconfig.txt      flat key=value lines; override vendor_boot and the defaults
    cmdline.txt         extra kernel args

The loader jumps to the arm64 Image itself (no EFI stub, no LoadImage).

Limits
- No dtbo, vendor_boot DTB, AVB or misc/BCB handling.
- Qualcomm defaults assume UFS at 1d84000.ufshc; check /proc/bootconfig.
- Nothing here verifies the images it boots.

## Credits
Boot mechanics adapted from
[param0/Android-UEFI-BootMenu](https://github.com/param0/Android-UEFI-BootMenu) by param0.

## License
BSD-2-Clause-Patent, same as Android-UEFI-BootMenu. See LICENSE.
