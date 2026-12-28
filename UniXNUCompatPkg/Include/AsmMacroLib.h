/** @file
  AsmMacroLib.h compatibility header: DarwinBoot Entry.S includes it
  for ASM_FUNC. Newer edk2 ships it in MdePkg/Include; the edk2-msm
  vintage does not have it. Definition mirrors upstream (GCC/CLANG
  AARCH64 form used by this build).

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef ASM_MACRO_LIB_COMPAT_H_
#define ASM_MACRO_LIB_COMPAT_H_

#define ASM_PFX(name)  name

#define ASM_FUNC(Name)        \
  .global ASM_PFX (Name)    ; \
  .type ASM_PFX (Name), %function ; \
  ASM_PFX (Name):

#endif
