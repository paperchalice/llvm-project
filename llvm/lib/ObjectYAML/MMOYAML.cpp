//===- MMOYAML.cpp - MMO YAMLIO implementation ----------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/ObjectYAML/MMOYAML.h"

#include <ctime>
#include <iomanip>
#include <sstream>

using namespace llvm;
using namespace MMOYAML;

MMO::Byte Preamble::getZ() const {
  size_t BinSize = ExtraData.binary_size();
  MMO::Byte Z = (CreationTime || BinSize) + BinSize;
  return Z;
}

// yaml mappings

void yaml::MappingTraits<Preamble>::mapping(IO &IO, Preamble &Pre) {
  IO.mapOptional("Version", Pre.Version);
  std::optional<std::time_t> Timestamp;
  // TODO: map to string representation in C++ 20
  IO.mapOptional("CreationTime", Timestamp);
  if (Timestamp)
    Pre.CreationTime = sys::toUtcTime(*Timestamp);
  IO.mapOptional("ExtraData", Pre.ExtraData);
}

void yaml::MappingTraits<Symbol>::mapping(IO &IO, Symbol &Sym) {
  IO.mapRequired("Name", Sym.Name);
  IO.mapRequired("Serial", Sym.Serial);
  IO.mapRequired("Equiv", Sym.Equiv);
  IO.mapOptional("IsReg", Sym.IsReg);
}

void yaml::MappingTraits<Object>::mapping(IO &IO, Object &O) {
  IO.mapTag("!MMO", true);
  IO.mapRequired("Preamble", O.Pre);
  IO.mapRequired("Postamble", O.Post.Gs);
  IO.mapRequired("SymbolTable", O.Symbols);

  llvm::sort(O.Symbols, [](const Symbol &LHS, const Symbol &RHS) {
    return LHS.Serial < RHS.Serial;
  });
}
