//===-- llvm-mmotype.cpp - MMIX assembler for LLVM
//-------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/BinaryFormat/MMO.h"
#include "llvm/Object/MMO.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/Driver.h"

using namespace llvm;

int llvm_mmo_main(int argc, char *argv[], const llvm::ToolContext &) {
  cl::ParseCommandLineOptions(argc, argv, "llvm mmotype\n");

  return 0;
}
