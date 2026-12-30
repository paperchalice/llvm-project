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
      MCFixupKindInfo{"fixup_MMIX_jmp_relaxed", 0, 32, 0},
      MCFixupKindInfo{"fixup_MMIX_b", 0, 32, 0},
      MCFixupKindInfo{"fixup_MMIX_b_relaxed", 0, 32, 0},
      MCFixupKindInfo{"fixup_MMIX_pushj", 0, 32, 0},
      MCFixupKindInfo{"fixup_MMIX_pushj_relaxed", 0, 32, 0},
      MCFixupKindInfo{"fixup_MMIX_base_address", 0, 32, 0}};
  assert(unsigned(Kind - FirstTargetFixupKind) < MMIX::NumTargetFixupKinds &&
         "Invalid kind!");
  return Infos[Kind - FirstTargetFixupKind];
}

static MCFixupKind getRelaxedFixupKind(const MCFixup &Fixup) {
  MCFixupKind Kind = Fixup.getKind();
  switch (Kind) {
  case MMIX::fixup_MMIX_jmp:
    return MMIX::fixup_MMIX_jmp_relaxed;
  case MMIX::fixup_MMIX_b:
    return MMIX::fixup_MMIX_b_relaxed;
  case MMIX::fixup_MMIX_pushj:
    return MMIX::fixup_MMIX_pushj_relaxed;
  default:
    return Kind;
  }
}

void MMIXAsmBackend::applyFixup(const MCFragment &F, const MCFixup &Fixup,
                                const MCValue &Target, uint8_t *Data,
                                uint64_t UValue, bool IsResolved) {
  // if fixup is resolved but user requires linker relaxation, we still
  // emit an relocation
  if (IsResolved && getSubtargetInfo(F)->hasFeature(MMIX::FeatureRelax)) {
    MCFixup RelaxedFixup =
        MCFixup::create(Fixup.getOffset(), Fixup.getValue(),
                        getRelaxedFixupKind(Fixup), Fixup.isPCRel());
    // NOTE: GNU as mmix port still encode fixed value into the instruction,
    // but in llvm, we skip this part and let UValue become 0
    maybeAddReloc(F, RelaxedFixup, Target, UValue,
                  /*IsResolved=*/false);
  } else {
    maybeAddReloc(F, Fixup, Target, UValue, IsResolved);
  }

  using namespace support::endian;
  int64_t Value = UValue;
  int32_t Offset = Value / 4;
  switch (Fixup.getKind()) {
    case MMIX::fixup_MMIX_base_addr: {
      // TODO: query global registers from symbol table
    }
    case MMIX::fixup_MMIX_jmp: {
      if (IsResolved) {
        constexpr uint32_t Mask = maskTrailingOnes<uint32_t>(25);
        write32be(Data, read32be(Data) | (Offset & Mask));
        break;
      }
      break;
    }
    case MMIX::fixup_MMIX_b: {
      if (IsResolved) {
        constexpr uint32_t Mask = maskTrailingOnes<uint32_t>(16) | (1UL << 24);
        write32be(Data, read32be(Data) | (Offset & Mask));
        break;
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
