/** @file
  BaseFdtLib wrapper API over the raw libfdt in
  EmbeddedPkg/Library/FdtLib, for UniXNU modules built against the
  edk2-msm edk2 vintage.

  The libfdt objects are linked into each consuming module as a NULL
  library (see gts7lwifi.dsc component overrides); this file only
  forwards to the fdt_* symbols. Declarations are local because the
  bundled libfdt ships no public header in this tree.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Base.h>
#include <Library/FdtLib.h>

int fdt_check_header (const void *fdt);
/* fdt_totalsize is a macro in libfdt.h, not a symbol; read the
   header field directly in FdtTotalSize below. */
int fdt_path_offset (const void *fdt, const char *path);
const void *fdt_getprop (const void *fdt, int nodeoffset,
                         const char *name, int *lenp);
int fdt_subnode_offset_namelen (const void *fdt, int parentoffset,
                                const char *name, int namelen);
int fdt_add_subnode (void *fdt, int parentoffset, const char *name);
int fdt_setprop (void *fdt, int nodeoffset, const char *name,
                 const void *val, int len);
int fdt_delprop (void *fdt, int nodeoffset, const char *name);
int fdt_del_node (void *fdt, int nodeoffset);
int fdt_open_into (const void *fdt, void *buf, int bufsize);
int fdt_pack (void *fdt);
int fdt_overlay_apply (void *fdt, void *fdto);
const char *fdt_strerror (int errval);
const char *fdt_string (const void *fdt, int stroffset);

INT32
FdtCheckHeader (
  IN CONST VOID  *Fdt
  )
{
  return fdt_check_header (Fdt);
}

UINT32
FdtTotalSize (
  IN CONST VOID  *Fdt
  )
{
  return Fdt32ToCpu (((CONST FDT_HEADER *)Fdt)->TotalSize);
}

INT32
FdtPathOffset (
  IN CONST VOID   *Fdt,
  IN CONST CHAR8  *Path
  )
{
  return fdt_path_offset (Fdt, Path);
}

CONST VOID *
FdtGetProp (
  IN CONST VOID   *Fdt,
  IN INT32        NodeOffset,
  IN CONST CHAR8  *Name,
  OUT INT32       *Length
  )
{
  return fdt_getprop (Fdt, NodeOffset, Name, Length);
}

INT32
FdtSubnodeOffsetNameLen (
  IN CONST VOID   *Fdt,
  IN INT32        ParentOffset,
  IN CONST CHAR8  *Name,
  IN INT32        NameLength
  )
{
  return fdt_subnode_offset_namelen (Fdt, ParentOffset, Name, NameLength);
}

INT32
FdtAddSubnode (
  IN VOID         *Fdt,
  IN INT32        ParentOffset,
  IN CONST CHAR8  *Name
  )
{
  return fdt_add_subnode (Fdt, ParentOffset, Name);
}

INT32
FdtSetProp (
  IN VOID         *Fdt,
  IN INT32        NodeOffset,
  IN CONST CHAR8  *Name,
  IN CONST VOID   *Value,
  IN UINT32       Length
  )
{
  return fdt_setprop (Fdt, NodeOffset, Name, Value, (int)Length);
}

INT32
FdtDelProp (
  IN VOID         *Fdt,
  IN INT32        NodeOffset,
  IN CONST CHAR8  *Name
  )
{
  return fdt_delprop (Fdt, NodeOffset, Name);
}

INT32
FdtDelNode (
  IN VOID   *Fdt,
  IN INT32  NodeOffset
  )
{
  return fdt_del_node (Fdt, NodeOffset);
}

INT32
FdtOpenInto (
  IN CONST VOID  *Fdt,
  OUT VOID       *Buffer,
  IN INT32       BufferSize
  )
{
  return fdt_open_into (Fdt, Buffer, BufferSize);
}

INT32
FdtPack (
  IN VOID  *Fdt
  )
{
  return fdt_pack (Fdt);
}

INT32
FdtOverlayApply (
  IN VOID  *Fdt,
  IN VOID  *Overlay
  )
{
  return fdt_overlay_apply (Fdt, Overlay);
}

CONST CHAR8 *
FdtStrerror (
  IN INT32  Error
  )
{
  return fdt_strerror (Error);
}

CONST CHAR8 *
FdtString (
  IN CONST VOID  *Fdt,
  IN INT32       StringOffset
  )
{
  return fdt_string (Fdt, StringOffset);
}
