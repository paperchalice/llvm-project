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
#include "llvm/Support/Casting.h"
#include "llvm/Support/EndianStream.h"
#include "llvm/Support/YAMLTraits.h"

namespace llvm {
namespace MMOYAML {

LLVM_YAML_STRONG_TYPEDEF(uint8_t, FragmentKind)
LLVM_YAML_STRONG_TYPEDEF(uint8_t, LOpcode)
LLVM_YAML_STRONG_TYPEDEF(int32_t, SHex32)

struct Preamble {
  MMO::Byte Version = 1;
  std::optional<MMO::Timestamp> CreationTime;
  std::optional<yaml::BinaryRef> ExtraData;

  LLVM_ABI MMO::Byte getZ() const;
};

struct Postamble {
  SmallVector<yaml::Hex64> Gs;

  MMO::Byte getG() const { return 0x100 - Gs.size(); }
};

using Symbol = object::MMOSymbol;

struct Fragment {
  virtual void anchor();
  virtual ~Fragment() = default;
  virtual void mapping(yaml::IO &IO) = 0;
  virtual void write(support::endian::Writer &Writer) const = 0;
};

LLVM_ABI std::unique_ptr<Fragment>
dumpFrag(const object::MMOObjectFile::Frag *Frag);

struct Object {
  Preamble Pre;
  std::vector<std::unique_ptr<Fragment>> Fragments;
  Postamble Post;
  std::vector<Symbol> Symbols;
};

} // namespace MMOYAML

namespace yaml {

template <> struct ScalarEnumerationTraits<MMOYAML::LOpcode> {
  LLVM_ABI static void enumeration(IO &IO, MMOYAML::LOpcode &Kind);
};

template <> struct ScalarTraits<MMOYAML::SHex32> {
  LLVM_ABI static void output(const MMOYAML::SHex32 &, void *, raw_ostream &);
  LLVM_ABI static StringRef input(StringRef, void *, MMOYAML::SHex32 &);
  static QuotingType mustQuote(StringRef) { return QuotingType::None; }
};

} // namespace yaml

} // namespace llvm

LLVM_YAML_DECLARE_MAPPING_TRAITS(llvm::MMOYAML::Preamble)
LLVM_YAML_DECLARE_MAPPING_TRAITS(std::unique_ptr<llvm::MMOYAML::Fragment>)
LLVM_YAML_DECLARE_MAPPING_TRAITS(llvm::MMOYAML::Symbol)
LLVM_YAML_IS_SEQUENCE_VECTOR(std::unique_ptr<llvm::MMOYAML::Fragment>)
LLVM_YAML_IS_SEQUENCE_VECTOR(llvm::MMOYAML::Symbol)

LLVM_YAML_DECLARE_MAPPING_TRAITS(llvm::MMOYAML::Object)

#endif // LLVM_OBJECTYAML_MMOYAML_H
