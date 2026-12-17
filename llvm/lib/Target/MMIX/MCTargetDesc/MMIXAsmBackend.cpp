//===-- MMIXAsmBackend.cpp - MMIX Assembler Backend ---------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the MMIXAsmBackend class.
//
//===----------------------------------------------------------------------===//

#include "MMIXAsmBackend.h"
#include "MMIXFixupKinds.h"
#include "MMIXMCTargetDesc.h"

#include "llvm/Support/Endian.h"
#include "llvm/MC/MCContext.h"

#include <array>
#include <cmath>

using namespace llvm;

MMIXAsmBackend::MMIXAsmBackend(const MCSubtargetInfo &STI,
                               const MCRegisterInfo &MRI,
                               const MCTargetOptions &Options)
    : MCAsmBackend(endianness::big), STI(STI) {}

MCFixupKindInfo
MMIXAsmBackend::getFixupKindInfo(MCFixupKind Kind) const {
  if (Kind < FirstTargetFixupKind)
    return MCAsmBackend::getFixupKindInfo(Kind);

  // Name                           Offset (bits) Size (bits)     Flags
  const static std::array<MCFixupKindInfo, MMIX::NumTargetFixupKinds> Infos = {
      MCFixupKindInfo{"fixup_MMIX_jmp", 0, 32, 0},
      MCFixupKindInfo{"fixup_MMIX_base_address", 0, 32, 0}};
  assert(unsigned(Kind - FirstTargetFixupKind) < MMIX::NumTargetFixupKinds &&
         "Invalid kind!");
  return Infos[Kind - FirstTargetFixupKind];
}

void MMIXAsmBackend::applyFixup(const MCFragment &F, const MCFixup &Fixup,
                                const MCValue &Target, uint8_t *Data,
                                uint64_t UValue, bool IsResolved) {
  if (!IsResolved)
    maybeAddReloc(F, Fixup, Target, UValue, /*IsResolved=*/false);

  using namespace support::endian;
  int64_t Value = (int64_t)UValue / 4;
  switch (Fixup.getKind()) {
    case MMIX::fixup_MMIX_base_addr: {
      // TODO: query global registers from symbol table
    }
    case MMIX::fixup_MMIX_jmp:
    case MMIX::fixup_MMIX_resolved_jmp: {
      Data[0] |= Value < 0;
      Value = std::abs(Value);
      Value |= Data[0] << 24;
      write32be(Data, Value);

      if (STI.hasFeature(MMIX::FeatureRelax)) {
        auto NewFixup =
            MCFixup::create(/*Offset=*/0, Fixup.getValue(),
                            MMIX::fixup_MMIX_resolved_jmp, /*PCRel=*/true);
        maybeAddReloc(F, NewFixup, Target, UValue, false);
      }
      break;
    }
    case MMIX::fixup_MMIX_b: {
      Data[0] |= Value < 0;
      Value = std::abs(Value);
      write16be(Data + 2, Value);

      if (STI.hasFeature(MMIX::FeatureRelax)) {
        auto NewFixup =
            MCFixup::create(/*Offset=*/0, Fixup.getValue(),
                            MMIX::fixup_MMIX_resolved_b, /*PCRel=*/true);
        maybeAddReloc(F, NewFixup, Target, UValue, false);
      }
      break;
    }
    default:
      break;
    }
}

bool MMIXAsmBackend::writeNopData(raw_ostream &OS, uint64_t Count,
                                  const MCSubtargetInfo *STI) const {
  if (Count % 4 != 0)
    return false;
  // SWYM 0,0,0
  for (uint64_t I; I != Count; I += 4)
    OS.write("\xC0\0\0\0", 4);
  return true;
}

bool MMIXAsmBackend::finishLayout() const { return false; }

std::unique_ptr<MCObjectTargetWriter>
MMIXAsmBackend::createObjectTargetWriter() const {
  auto Format = STI.getTargetTriple().getObjectFormat();
  switch (Format) {
  case Triple::ObjectFormatType::ELF:
    return createMMIXELFObjectWriter(0);

    // TODO: Use MMO if possible in future.
    // case Triple::ObjectFormatType::MMO:

  default:
    return nullptr;
  }
}
