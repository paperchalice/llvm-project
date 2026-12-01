//==- MMIXRegisterInfo.h - MMIX Register Information Impl ------------------==//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file contains the MMIX implementation of the MRegisterInfo class.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_MMIX_MMIXREGISTERINFO_H
#define LLVM_LIB_TARGET_MMIX_MMIXREGISTERINFO_H

#include "llvm/CodeGen/TargetRegisterInfo.h"

#define GET_REGINFO_HEADER
#include "MMIXGenRegisterInfo.inc"

namespace llvm {

class MMIXSubtarget;

class MMIXRegisterInfo final : public MMIXGenRegisterInfo {
public:
  MMIXRegisterInfo(const MMIXSubtarget &STI);

public:
  const MCPhysReg *getCalleeSavedRegs(const MachineFunction *MF) const override;
  BitVector getReservedRegs(const MachineFunction &MF) const override;
  bool eliminateFrameIndex(MachineBasicBlock::iterator MI, int SPAdj,
                           unsigned FIOperandNum,
                           RegScavenger *RS = nullptr) const override;
  Register getFrameRegister(const MachineFunction &MF) const override;

public:
  unsigned getLocalThreshold() const { return LocalThreshold; }
  unsigned getReturnThreshold() const { return ReturnThreshold; }
  unsigned getParamThreshold() const { return ParamThreshold; }

private:
  unsigned LocalThreshold, ReturnThreshold, ParamThreshold;
};

} // namespace llvm

#endif // LLVM_LIB_TARGET_MMIX_MMIXREGISTERINFO_H
