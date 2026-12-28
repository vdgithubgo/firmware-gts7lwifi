# firmware-gts7lwifi

Board-support overlay for running UniXNU (iPadOS 17.7.11) on the Samsung
Galaxy Tab S7 (SM-T870, codename `gts7lwifi`, SM8250 / Adreno 650, 8 GB).

This repository contains only the files we added or modified, at the same
paths they occupy in the upstream tree. It is **not** a standalone build
tree and **not** a flashable image. Nothing here has been verified on real
hardware yet; everything below is host-side build evidence.

Upstream base: [edk2-porting/edk2-msm](https://github.com/edk2-porting/edk2-msm)
@ `e1952621f419f8db60ed28271264e1b5184c571d`, forked from the `r8q` platform.

## What's here

- `Platform/Samsung/sm8250/gts7lwifi.dsc` — platform DSC: RAM_SIZE=8,
  framebuffer PCD 2560x1600 @ 0x9C000000, SMBIOS Samsung / Tab S7 / gts7lwifi.
- `Platform/Samsung/sm8250/gts7lwifi.fdf.inc` — FDF include; the BSP
  ButtonsDxe binary is removed and replaced by our own driver (below).
- `Platform/Samsung/sm8250/Drivers/Gts7lButtonsDxe/` — physical-button
  driver written from scratch: VOL+ = PM8150L GPIO3 (active-low),
  VOL-/power = PM8150 PON RESIN/KPDPWR, polled over the SPMI PMIC arbiter,
  producing SimpleTextIn/Ex (SCAN_UP / SCAN_DOWN / CR) for the UniXNU menu.
  Hardware evidence and consumer contract are in the header comment of the .c.
- `Platform/Samsung/sm8250/Library/gts7lwifi/PlatformMemoryMapLib/` — memory
  map derived item-by-item from the device's live FDT reserved-memory nodes
  and `/proc/iomem` (bootloader T870ZCU2DWB2). DRAM is three segments topping
  out at 0x280000000; FD sits at 0xCE000000 + 0x700000.
- `configs/devices/gts7lwifi.conf` — mkbootimg parameters (placeholder
  os version values; ABL acceptance not yet tested on hardware).
- `tools/check-memory-map.py` — static checker: descriptor overlap,
  out-of-DRAM, and conventional memory stepping on FDT reserved regions are
  hard failures. Last run: PASS, 59 descriptors, no overlap, full DRAM
  coverage, none of the 31 FDT reserved regions touched.
- `UniXNUCompatPkg/` — compatibility shims so the UniXNU modules compile
  against edk2-msm's older EDK II (no BaseFdtLib/FdtLib.h, no AsmMacroLib.h,
  undefined gLinuxEfiInitrdMediaGuid): FdtLib wrapper over EmbeddedPkg
  libfdt, AsmMacroLib.h, and the GUID.
- `Silicon/Qualcomm/QcomPkg/PrePi/Pi.c` — upstream file plus the UniXNU
  entry-arg HOB (x0 DTB pointer) that UniXNURamDiskDxe needs to find the
  initrd; otherwise unmodified.
- `patches/unixnupkg-packages.patch.txt` — `[Packages]` additions for the
  UniXNUPkg / DarwinBootPkg INFs after copying them into the tree root.
- `TRUST-METHOD.md` — how the owner trust bundle and root policies are
  produced locally (method only; no keys, no Apple binaries).

Not included: the device-extracted live FDT (`gts7lwifi.dtb`, appended to
the boot image at build time — extract it from your own device), any stock
Samsung/Qualcomm binaries, and any Apple components. Extract those from
your own device / IPSW.

## Build (host-side, verified 2026-12-23)

```bash
sudo apt-get install -y gcc-aarch64-linux-gnu g++-aarch64-linux-gnu \
  gettext iasl nasm uuid-dev device-tree-compiler
git clone https://github.com/edk2-porting/edk2-msm.git
cd edk2-msm && git checkout e1952621f419f8db60ed28271264e1b5184c571d
# copy every file from this repository over the tree, plus your extracted
# Platform/Samsung/sm8250/FdtBlob_compat/gts7lwifi.dtb
./build.sh --device gts7lwifi
```

Result: FD `SM8250_UEFI.fd` 7,340,032 bytes (FD_SIZE 0x700000 @
FD_BASE 0xCE000000), boot image header v1, gzip(BootShim+FD) with the DTB
appended. With the four UniXNU modules grafted in (UniXNU, UniXNUDxe,
UniXNURamDiskDxe, DarwinBoot) the FV holds 95 FFS files including
Gts7lButtonsDxe. Build details and hashes are in `BUILD.md` (Chinese).

## Status / not yet done

- No hardware boot yet. ABL acceptance, splash/FB orientation, UFS handoff,
  and button polarity all await a first on-device test.
- Payload placement is undecided (boot partition is only 68 MiB).
- Panel (NT36523 2560x1600 video-mode), touch, and battery adaptation are
  separate work items.

## License

BSD-2-Clause-Patent, same as EDK II / edk2-msm. See `LICENSE`.
