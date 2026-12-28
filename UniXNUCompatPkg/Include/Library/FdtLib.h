/** @file
  FdtLib compatibility header for the edk2 vintage in edk2-msm.

  UniXNU modules include <Library/FdtLib.h> and call the BaseFdtLib
  wrapper API (FdtPathOffset, FdtGetProp, ...). The edk2 tree bundled
  with edk2-msm predates MdePkg BaseFdtLib: it only has the raw
  libfdt sources in EmbeddedPkg/Library/FdtLib (fdt_path_offset,
  fdt_getprop, ...) and no FdtLib.h at all. This package declares
  the wrapper API; FdtLibCompat implements it over libfdt.

  Signatures mirror upstream MdePkg/Include/Library/FdtLib.h for the
  subset UniXNU (UniXNULib + UniXNURamDiskDxe) actually calls.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef FDT_LIB_COMPAT_H_
#define FDT_LIB_COMPAT_H_

#include <Base.h>
#include <Library/BaseLib.h>

typedef struct {
  UINT32  Magic;
  UINT32  TotalSize;
  UINT32  OffDtStruct;
  UINT32  OffDtStrings;
  UINT32  OffMemRsvmap;
  UINT32  Version;
  UINT32  LastCompVersion;
  UINT32  BootCpuidPhys;
  UINT32  SizeDtStrings;
  UINT32  SizeDtStruct;
} FDT_HEADER;

#define Fdt32ToCpu(x)  SwapBytes32 (x)
#define Fdt64ToCpu(x)  SwapBytes64 (x)
#define FdtCpuTo32(x)  SwapBytes32 (x)
#define FdtCpuTo64(x)  SwapBytes64 (x)

INT32
FdtCheckHeader (
  IN CONST VOID  *Fdt
  );

UINT32
FdtTotalSize (
  IN CONST VOID  *Fdt
  );

INT32
FdtPathOffset (
  IN CONST VOID   *Fdt,
  IN CONST CHAR8  *Path
  );

CONST VOID *
FdtGetProp (
  IN CONST VOID   *Fdt,
  IN INT32        NodeOffset,
  IN CONST CHAR8  *Name,
  OUT INT32       *Length
  );

INT32
FdtSubnodeOffsetNameLen (
  IN CONST VOID   *Fdt,
  IN INT32        ParentOffset,
  IN CONST CHAR8  *Name,
  IN INT32        NameLength
  );

INT32
FdtAddSubnode (
  IN VOID         *Fdt,
  IN INT32        ParentOffset,
  IN CONST CHAR8  *Name
  );

INT32
FdtSetProp (
  IN VOID         *Fdt,
  IN INT32        NodeOffset,
  IN CONST CHAR8  *Name,
  IN CONST VOID   *Value,
  IN UINT32       Length
  );

INT32
FdtDelProp (
  IN VOID         *Fdt,
  IN INT32        NodeOffset,
  IN CONST CHAR8  *Name
  );

INT32
FdtDelNode (
  IN VOID   *Fdt,
  IN INT32  NodeOffset
  );

INT32
FdtOpenInto (
  IN CONST VOID  *Fdt,
  OUT VOID       *Buffer,
  IN INT32       BufferSize
  );

INT32
FdtPack (
  IN VOID  *Fdt
  );

INT32
FdtOverlayApply (
  IN VOID  *Fdt,
  IN VOID  *Overlay
  );

CONST CHAR8 *
FdtStrerror (
  IN INT32  Error
  );

CONST CHAR8 *
FdtString (
  IN CONST VOID  *Fdt,
  IN INT32       StringOffset
  );

#endif
