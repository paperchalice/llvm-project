//===-- MMIXMCExpr.cpp - MMIX specific MC expression classes --------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_MMIX_MCTARGETDESC_MMIXMCEXPR_H
#define LLVM_LIB_TARGET_MMIX_MCTARGETDESC_MMIXMCEXPR_H

#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCRegister.h"
#include <tuple>
#include <variant>

namespace llvm {

class MCContext;

class MMIXMCExpr : public MCTargetExpr {
  using FracDivType = std::tuple<const MCExpr *, const MCExpr *>;

public:
  enum MMIXMCExprKind {
    FracDiv,
    Reg,
  };

  MMIXMCExprKind getExprKind() const { return ExprKind; }

  static bool classof(const MCExpr *E);

  static bool isResultRegExpr(const MCExpr *E);

protected:
  MMIXMCExpr(MMIXMCExprKind EK) : ExprKind(EK) {}

private:
  MMIXMCExprKind ExprKind;

private:
  void anchor() override;
};

// expression with form $(...), for mmixal
// style asm parser
class MMIXMCRegExpr : public MMIXMCExpr {
public:
  static const MMIXMCRegExpr *create(const MCExpr *E, MCContext &Ctx);
  static bool classof(const MCExpr *E);

public:
  void printImpl(raw_ostream &OS, const MCAsmInfo *MAI) const override;
  bool evaluateAsRelocatableImpl(MCValue &Res,
                                 const MCAssembler *Asm) const override;
  void visitUsedExpr(MCStreamer &Streamer) const override;
  MCFragment *findAssociatedFragment() const override;

private:
  MMIXMCRegExpr(const MCExpr *E) : MMIXMCExpr(MMIXMCExprKind::Reg), Expr(E) {}

private:
  const MCExpr *Expr;
};

// mmixal '//' operator
class MMIXMCFracDivExpr : public MMIXMCExpr {
public:
  static const MMIXMCFracDivExpr *create(const MCExpr *LHS, const MCExpr *RHS,
                                         MCContext &Ctx);
  static bool classof(const MCExpr *E);

public:
  void printImpl(raw_ostream &OS, const MCAsmInfo *MAI) const override;
  bool evaluateAsRelocatableImpl(MCValue &Res,
                                 const MCAssembler *Asm) const override;
  void visitUsedExpr(MCStreamer &Streamer) const override;
  MCFragment *findAssociatedFragment() const override;

private:
  MMIXMCFracDivExpr(const MCExpr *LHS, const MCExpr *RHS)
      : MMIXMCExpr(MMIXMCExprKind::FracDiv), LHS(LHS), RHS(RHS) {}

private:
  const MCExpr *LHS, *RHS;
};

} // namespace llvm

#endif // LLVM_LIB_TARGET_MMIX_MCTARGETDESC_MMIXMCEXPR_H
