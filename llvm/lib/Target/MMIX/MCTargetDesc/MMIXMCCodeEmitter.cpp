//=- MMIX/MMIXMCCodeEmitter.cpp - Convert MMIX code to machine code----------=//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the MMIXMCCodeEmitter class.
//
//===----------------------------------------------------------------------===//

#include "MMIXMCCodeEmitter.h"
#include "MMIXFixupKinds.h"
#include "MMIXInstrInfo.h"
#include "MMIXMCExpr.h"
#include "MMIXMCTargetDesc.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/EndianStream.h"

using namespace llvm;

#include "MMIXGenMCCodeEmitter.inc"

void MMIXMCCodeEmitter::encodeInstruction(const MCInst &Inst,
                                          SmallVectorImpl<char> &CB,
                                          SmallVectorImpl<MCFixup> &Fixups,
                                          const MCSubtargetInfo &STI) const {
  if (Inst.getOpcode() == 0) {
    assert(Inst.getNumOperands() == 1 &&
           "this is a dummy instruction! for fixo!");
    return;
  }

  uint32_t Bits = getBinaryCodeForInstr(Inst, Fixups, STI);
  support::endian::write<uint32_t>(CB, Bits, endianness::big);
}

std::uint64_t
MMIXMCCodeEmitter::getMachineOpValue(const MCInst &MI, const MCOperand &MO,
                                     SmallVectorImpl<MCFixup> &Fixups,
                                     const MCSubtargetInfo &STI) const {
  if (MO.isExpr()) {
    int FixupKind = 0;
    switch (MI.getOpcode()) {
    case MMIX::JMP:
      FixupKind = MMIX::fixup_MMIX_jmp;
      break;
    case MMIX::BN:
    case MMIX::BZ:
    case MMIX::BP:
    case MMIX::BOD:
    case MMIX::BNN:
    case MMIX::BNZ:
    case MMIX::BNP:
    case MMIX::BEV:
    case MMIX::PBN:
    case MMIX::PBZ:
    case MMIX::PBP:
    case MMIX::PBOD:
    case MMIX::PBNN:
    case MMIX::PBNZ:
    case MMIX::PBNP:
    case MMIX::PBEV:
      FixupKind = MMIX::fixup_MMIX_b;
      break;
    case MMIX::PUSHJ:
      FixupKind = MMIX::fixup_MMIX_pushj;
      break;
    default:
      llvm_unreachable("unsupported instruction for fixup!");
      break;
    }

    bool PCRel = true;
    Fixups.push_back(
        MCFixup::create(/*Offset=*/0, MO.getExpr(), FixupKind, PCRel));
    return 0;
  }
  if (MO.isImm())
    return MO.getImm();
  if (MO.isReg()) {
    if (MO.getReg() == MMIX::rBase) {
      Fixups.push_back(
          MCFixup::create(/*Offset=*/8, nullptr, MMIX::fixup_MMIX_base_addr));
    }
    return Ctx.getRegisterInfo()->getEncodingValue(MO.getReg());
  }

  llvm_unreachable("Unhandled expression!");
}
