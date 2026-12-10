//===- MMOYAML.h - MMO YAMLIO implementation ------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_OBJECTYAML_MMOYAML_H
#define LLVM_OBJECTYAML_MMOYAML_H

#include "llvm/BinaryFormat/MMO.h"
#include "llvm/Object/MMO.h"
#include "llvm/ObjectYAML/YAML.h"
#include "llvm/Support/YAMLTraits.h"

namespace llvm {

namespace MMOYAML {

struct Preamble {
  MMO::Byte Version = 1;
  std::optional<MMO::Timestamp> CreationTime;
  yaml::BinaryRef ExtraData;

  MMO::Byte getZ() const;
};

struct Postamble {
  std::vector<MMO::Octa> Gs;

  MMO::Byte getG() const { return 0x100 - Gs.size(); }
};

struct Symbol {
  std::string Name;
  int Serial;
  MMO::Octa Equiv;
  bool IsReg;
};

struct Object {
  Preamble Pre;
  Postamble Post;
  std::vector<Symbol> Symbols;
};

} // namespace MMOYAML

namespace yaml {}

} // namespace llvm

LLVM_YAML_DECLARE_MAPPING_TRAITS(llvm::MMOYAML::Preamble)
LLVM_YAML_DECLARE_MAPPING_TRAITS(llvm::MMOYAML::Symbol)
LLVM_YAML_IS_SEQUENCE_VECTOR(llvm::MMOYAML::Symbol)

LLVM_YAML_DECLARE_MAPPING_TRAITS(llvm::MMOYAML::Object)

#endif // LLVM_OBJECTYAML_MMOYAML_H
