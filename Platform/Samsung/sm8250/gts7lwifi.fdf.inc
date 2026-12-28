// gts7lwifi (SM-T870) per-device FV components.
// Forked from r8q.fdf.inc with these changes:
//  - ButtonsDxe BSP binary dropped: r8q mapping differs on T870.
//    Replaced 2026-12-23 by self-written Gts7lButtonsDxe (VOL+
//    PM8150L GPIO3, VOL-/Power PM8150 PON RESIN/KPDPWR, SPMI
//    arbiter polling -> SimpleTextIn/Ex). USB keyboard (XhciDxe +
//    UsbKbDxe in sm8250.fdf) remains as fallback input.
//  - ACPI tables kept identical to r8q for the first FD build (known-good
//    set). UniXNU boots via DTB/ADT, so dropping ACPI entirely is a
//    pending decision, not yet taken.
//  - No DSDT (r8q's is device-specific and was commented out upstream too).

FILE DRIVER = 7DDA7772-B8F5-4859-9DBA-0D6F2DBA4AF1 {
    SECTION PE32 = Platform/EFI_Binaries/Drivers/fsdrivers/ext2_aa64.efi
    SECTION UI = "Ext2Dxe"
}

FILE DRIVER = 2920E524-AD21-499E-9F4A-466BFDC3BFFB {
    SECTION PE32 = Platform/EFI_Binaries/Drivers/fsdrivers/exfat_aa64.efi
    SECTION UI = "ExfatDxe"
}

FILE DRIVER = 3D1F4906-3509-4DD4-8850-70033DE336E4 {
    SECTION PE32 = Platform/EFI_Binaries/Drivers/fsdrivers/f2fs_aa64.efi
    SECTION UI = "F2fsDxe"
}

FILE DRIVER = 80FB68D4-7C52-4AFE-A91E-D3DDADB5C54F {
    SECTION PE32 = Platform/EFI_Binaries/Drivers/fsdrivers/ntfs_aa64.efi
    SECTION UI = "NtfsDxe"
}

// ACPI Tables
FILE FREEFORM = 7E374E25-8E01-4FEE-87F2-390C23C606CD {
	SECTION RAW = Silicon/Qualcomm/sm8150/AcpiTables/BuiltIn/APIC.aml
	SECTION RAW = Silicon/Qualcomm/sm8150/AcpiTables/BuiltIn/CSRT.aml
	SECTION RAW = Silicon/Qualcomm/sm8150/AcpiTables/BuiltIn/DBG2.aml
	SECTION RAW = Silicon/Qualcomm/sm8150/AcpiTables/BuiltIn/FACP.aml
	SECTION RAW = Silicon/Qualcomm/sm8150/AcpiTables/BuiltIn/GTDT.aml
	SECTION RAW = Silicon/Qualcomm/sm8150/AcpiTables/BuiltIn/IORT.aml
	SECTION RAW = Silicon/Qualcomm/sm8150/AcpiTables/BuiltIn/MCFG.aml
	SECTION RAW = Silicon/Qualcomm/sm8150/AcpiTables/BuiltIn/PPTT.aml
	SECTION RAW = Silicon/Qualcomm/sm8150/AcpiTables/BuiltIn/TPM2.aml
	SECTION UI = "AcpiTables"
}

// Mainline device tree blob

// UniXNU graft (2026-12-23): same four modules as gts7lwifi.dsc
// [Components]. DiskIoDxe/PartitionDxe/EnhancedFatDxe/EnglishDxe are
// already in sm8250.fdf [FV.FvMain] (and its Apriori list), so the
// payload FAT chain needs no entry here.
INF UniXNUPkg/Application/UniXNU/UniXNU.inf
INF UniXNUPkg/Driver/UniXNUDxe/UniXNUDxe.inf
INF UniXNUPkg/Driver/UniXNURamDiskDxe/UniXNURamDiskDxe.inf
INF DarwinBootPkg/Driver/DarwinBoot.inf
INF Platform/Samsung/sm8250/Drivers/Gts7lButtonsDxe/Gts7lButtonsDxe.inf
