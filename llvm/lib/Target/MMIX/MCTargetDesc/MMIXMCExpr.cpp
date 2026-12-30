//===-- MMIXMCExpr.cpp - MMIX specific MC expression classes --------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MMIXMCExpr.h"
#include "MMIXMCTargetDesc.h"

#include "llvm/ADT/APInt.h"
#include "llvm/MC/MCAsmInfo.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/MC/MCSymbol.h"
#include "llvm/MC/MCValue.h"
#include "llvm/Support/Casting.h"

using namespace llvm;

void MMIXMCExpr::anchor() {}

bool MMIXMCExpr::classof(const MCExpr *E) {
  return E->getKind() == MCExpr::Target;
}

bool MMIXMCExpr::isResultRegExpr(const MCExpr *E) {
  if (isa<MMIXMCRegExpr>(E))
    return true;
  const auto *BinExpr = dyn_cast<MCBinaryExpr>(E);
  if (!BinExpr)
    return false;
  MCBinaryExpr::Opcode Opc = BinExpr->getOpcode();
  if (Opc == MCBinaryExpr::Add || Opc == MCBinaryExpr::Sub) {
    bool IsLHSReg = isResultRegExpr(BinExpr->getLHS());
    bool IsRHSReg = isResultRegExpr(BinExpr->getRHS());
    if (Opc == MCBinaryExpr::Add)
      return IsLHSReg ^ IsRHSReg;
    return IsLHSReg && !IsRHSReg;
  }
  return false;
}

// MMIXMCRegExpr
bool MMIXMCRegExpr::classof(const MCExpr *E) {
  return E->getKind() == MCExpr::Target &&
         cast<MMIXMCExpr>(E)->getExprKind() == MMIXMCExprKind::Reg;
}

void MMIXMCRegExpr::printImpl(raw_ostream &OS, const MCAsmInfo *MAI) const {
  OS << '$';
  if (const auto *C = dyn_cast<MCConstantExpr>(Expr)) {
    OS << static_cast<unsigned>(C->getValue());
  } else {
    OS << '(';
    MAI->printExpr(OS, *Expr);
    OS << ')';
  }
}

bool MMIXMCRegExpr::evaluateAsRelocatableImpl(MCValue &Res,
                                              const MCAssembler *Asm) const {
  return false;
}

void MMIXMCRegExpr::visitUsedExpr(MCStreamer &Streamer) const {
  Streamer.visitUsedExpr(*Expr);
}

MCFragment *MMIXMCRegExpr::findAssociatedFragment() const {
  return Expr->findAssociatedFragment();
}

const MMIXMCRegExpr *MMIXMCRegExpr::create(const MCExpr *E, MCContext &Ctx) {
  return new (Ctx) MMIXMCRegExpr(E);
}

// MMIXMCFracDivExpr
bool MMIXMCFracDivExpr::classof(const MCExpr *E) {
  return E->getKind() == MCExpr::Target &&
         cast<MMIXMCExpr>(E)->getExprKind() == MMIXMCExprKind::FracDiv;
}

bool MMIXMCFracDivExpr::evaluateAsRelocatableImpl(
    MCValue &Res, const MCAssembler *Asm) const {
  int64_t LHSSVal, RHSSVal;
  if (!LHS->evaluateAsAbsolute(LHSSVal) || !RHS->evaluateAsAbsolute(RHSSVal))
    return false;
  uint64_t LHSVal = LHSSVal, RHSVal = RHSSVal;
  auto Val = (APInt(128, LHSVal) << 64).udiv(RHSVal) &
             std::numeric_limits<uint64_t>::max();
  Res = MCValue::get(Val.getZExtValue());
  return true;
}

void MMIXMCFracDivExpr::visitUsedExpr(MCStreamer &Streamer) const {
  Streamer.visitUsedExpr(*LHS);
  Streamer.visitUsedExpr(*RHS);
}

MCFragment *MMIXMCFracDivExpr::findAssociatedFragment() const {
  return LHS->findAssociatedFragment();
}

void MMIXMCFracDivExpr::printImpl(raw_ostream &OS, const MCAsmInfo *MAI) const {
  MAI->printExpr(OS, *LHS);
  OS << " // ";
  MAI->printExpr(OS, *RHS);
}

const MMIXMCFracDivExpr *MMIXMCFracDivExpr::create(const MCExpr *LHS,
                                                   const MCExpr *RHS,
                                                   MCContext &Ctx) {
  return new (Ctx) MMIXMCFracDivExpr(LHS, RHS);
}
