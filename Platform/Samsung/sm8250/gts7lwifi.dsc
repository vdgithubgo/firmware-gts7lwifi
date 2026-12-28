[Defines]
  VENDOR_NAME                    = Samsung
  PLATFORM_NAME                  = gts7lwifi
  PLATFORM_GUID                  = 03ca11be-de35-45a4-8e4f-236a8b1535f2
  PLATFORM_VERSION               = 0.1
  DSC_SPECIFICATION              = 0x00010019
  OUTPUT_DIRECTORY               = Build/$(PLATFORM_NAME)
  SUPPORTED_ARCHITECTURES        = AARCH64
  BUILD_TARGETS                  = DEBUG|RELEASE
  SKUID_IDENTIFIER               = DEFAULT
  FLASH_DEFINITION               = Platform/Qualcomm/sm8250/sm8250.fdf
  DEVICE_DXE_FV_COMPONENTS       = Platform/Samsung/sm8250/gts7lwifi.fdf.inc

!include Platform/Qualcomm/sm8250/sm8250.dsc

[BuildOptions.common]
  GCC:*_*_AARCH64_CC_FLAGS = -DENABLE_SIMPLE_INIT -DRAM_SIZE=8

[PcdsFixedAtBuild.common]
  # NT36523 WQXGA video-mode LCD, ABL cont_splash framebuffer.
  # FDT cont_splash_region@9c000000 size 0x2300000 (T870 live FDT 2026-12-22).
  # Orientation/stride unverified on hardware yet.
  gQcomTokenSpaceGuid.PcdMipiFrameBufferWidth|2560
  gQcomTokenSpaceGuid.PcdMipiFrameBufferHeight|1600
  gQcomTokenSpaceGuid.PcdMipiFrameBufferAddress|0x9C000000

  # Simple Init: 11in 2560x1600 panel, ~274 ppi
  gSimpleInitTokenSpaceGuid.PcdGuiDefaultDPI|274

  gRenegadePkgTokenSpaceGuid.PcdDeviceVendor|"Samsung"
  gRenegadePkgTokenSpaceGuid.PcdDeviceProduct|"Tab S7"
  gRenegadePkgTokenSpaceGuid.PcdDeviceCodeName|"gts7lwifi"

#
# UniXNU graft (2026-12-23, phase 5): boot menu app + registrar +
# DarwinBoot XNU loader + payload RAM-disk driver, per UniXNU
# docs/porting/uefi-firmware.md "Required integration".
# Module sources are NOT in this skeleton: UniXNUPkg and
# DarwinBootPkg are symlinked into the edk2-msm root on the build
# host (PACKAGES_PATH includes the root), pointing at the UniXNU
# checkout (package/UniXNUPkg, drivers/DarwinBoot/DarwinBootPkg).
# DiskIoDxe / PartitionDxe / EnhancedFatDxe / EnglishDxe are already
# in QcomCommonDsc.inc [Components] and sm8250.fdf [FV.FvMain]
# (verified 2026-12-23), so they are not repeated here; the FAT
# unicode collation service is EnglishDxe. The EFI_DECOMPRESS
# protocol UniXNURamDiskDxe consumes for packed payloads is produced
# by DxeCore (MdeModulePkg/Core/Dxe).
#
# Library mapping: HobLib already maps to DxeHobLib in
# QcomCommonDsc.inc. FdtLib there maps to EmbeddedPkg raw libfdt
# (no FdtLib.h in this edk2 vintage), so UniXNU consumers override
# it with UniXNUCompatPkg FdtLibCompat + NULL libfdt objects.
# UniXNULib has no mapping upstream; added here.
#
[LibraryClasses.common]
  UniXNULib|UniXNUPkg/Library/UniXNULib/UniXNULib.inf

[Components.common]
  UniXNUPkg/Application/UniXNU/UniXNU.inf {
    <Packages>
      EmbeddedPkg/EmbeddedPkg.dec
      UniXNUCompatPkg/UniXNUCompatPkg.dec
    <LibraryClasses>
      FdtLib|UniXNUCompatPkg/Library/FdtLibCompat/FdtLibCompat.inf
      NULL|EmbeddedPkg/Library/FdtLib/FdtLib.inf
  }
  UniXNUPkg/Driver/UniXNUDxe/UniXNUDxe.inf
  UniXNUPkg/Driver/UniXNURamDiskDxe/UniXNURamDiskDxe.inf {
    <Packages>
      EmbeddedPkg/EmbeddedPkg.dec
      UniXNUCompatPkg/UniXNUCompatPkg.dec
    <LibraryClasses>
      FdtLib|UniXNUCompatPkg/Library/FdtLibCompat/FdtLibCompat.inf
      NULL|EmbeddedPkg/Library/FdtLib/FdtLib.inf
  }
  DarwinBootPkg/Driver/DarwinBoot.inf
  # Physical buttons (2026-12-23): VOL+ PM8150L GPIO3, VOL-/Power
  # PM8150 PON RESIN/KPDPWR, SPMI arbiter polling -> SimpleTextIn/Ex
  # (SCAN_UP/SCAN_DOWN/CR) for the UniXNU menu. Replaces the dropped
  # r8q ButtonsDxe BSP binary; see Drivers/Gts7lButtonsDxe header.
  Platform/Samsung/sm8250/Drivers/Gts7lButtonsDxe/Gts7lButtonsDxe.inf
