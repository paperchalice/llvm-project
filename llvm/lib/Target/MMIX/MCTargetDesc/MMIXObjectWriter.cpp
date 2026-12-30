//===-- MMIXObjectWriter.cpp - MMIX Target Descriptions -------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MMIXObjectWriter.h"
#include "MMIXFixupKinds.h"

#include "llvm/BinaryFormat/COFF.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/BinaryFormat/MachO.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCELFObjectWriter.h"
#include "llvm/MC/MCFixup.h"
#include "llvm/MC/MCObjectWriter.h"
#include "llvm/MC/MCValue.h"
#include "llvm/Support/ErrorHandling.h"

using namespace llvm;

MMIXELFObjectWriter::MMIXELFObjectWriter(uint8_t OSABI)
    : MCELFObjectTargetWriter(/*Is64Bit=*/true, OSABI, ELF::EM_MMIX,
                              /*HasRelocationAddend=*/true) {}

unsigned MMIXELFObjectWriter::getRelocType(const MCFixup &Fixup,
                                           const MCValue &Target,
                                           bool IsPCRel) const {
  switch (Fixup.getKind()) {
  case FK_NONE:
    return ELF::R_MMIX_NONE;
  case FK_Data_1:
    return ELF::R_MMIX_8;
  case FK_Data_2:
    return ELF::R_MMIX_16;
  case FK_Data_4:
    return ELF::R_MMIX_32;
  case FK_Data_8:
    return ELF::R_MMIX_64;
  case MMIX::fixup_MMIX_jmp:
    return ELF::R_MMIX_JMP;
  case MMIX::fixup_MMIX_jmp_relaxed:
    return ELF::R_MMIX_ADDR27;
  case MMIX::fixup_MMIX_b:
    return ELF::R_MMIX_CBRANCH;
  case MMIX::fixup_MMIX_b_relaxed:
    return ELF::R_MMIX_ADDR19;
  case MMIX::fixup_MMIX_pushj:
    return ELF::R_MMIX_PUSHJ;
  case MMIX::fixup_MMIX_pushj_relaxed:
    return ELF::R_MMIX_ADDR19;
  case MMIX::fixup_MMIX_base_addr:
    return ELF::R_MMIX_REG;
  default:
    break;
  }

  reportError(Fixup.getLoc(), "unsupported relocation type");
  return ELF::R_MMIX_NONE;
}

std::unique_ptr<MCObjectTargetWriter>
llvm::createMMIXELFObjectWriter(uint8_t OSABI) {
  return ::std::unique_ptr<MCObjectTargetWriter>(
      new MMIXELFObjectWriter(OSABI));
}
