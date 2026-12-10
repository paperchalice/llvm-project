//===- MMOEmitter.cpp - Convert a YAML file to a MMO file -----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/Object/MMO.h"
#include "llvm/ObjectYAML/MMOYAML.h"
#include "llvm/ObjectYAML/yaml2obj.h"
#include "llvm/Support/Alignment.h"
#include "llvm/Support/EndianStream.h"
#include "llvm/Support/raw_ostream.h"

using namespace llvm;
using namespace llvm::MMO;
using namespace llvm::MMOYAML;

static const Align Align4(4);

class MMOWriter {
public:
  explicit MMOWriter(MMOYAML::Object &Obj, raw_ostream &Out)
      : Obj(Obj), Out(Out), Writer(Out, endianness::big) {}
  bool writeMMO() {
    writePreamble();
    writePostamble();
    return true;
  }

private:
  void writePreamble() {
    const Preamble &Pre = Obj.Pre;
    Out << MM << LOP_PRE << Pre.Version << Pre.getZ();
    if (Pre.CreationTime) {
      MMO::Tetra Timestamp = sys::toTimeT(*Pre.CreationTime);
      Writer.write(Timestamp);
    }
    size_t BinSize = Pre.ExtraData.binary_size();
    if (BinSize) {
      Pre.ExtraData.writeAsBinary(Out);
      Out.write_zeros(offsetToAlignment(BinSize, Align4));
    }
  }

  void writePostamble() {
    const Postamble &Post = Obj.Post;
    Out << MM << LOP_POST << '\0' << Post.getG();
    for (size_t G : Post.Gs)
      Writer.write(G);
  }

  void writeSymbolTable() {
    Out << MM << LOP_STAB;
    Writer.write<MMO::Wyde>(0);

    object::MMOSymbolTrie Trie = {};
    for (const auto &Sym : Obj.Symbols) {
      object::MMOTrieNode &TN = Trie.search(Sym.Name);
      object::MMOSymNode N = {Sym.Serial, Sym.Equiv, Sym.IsReg};
      TN.Sym = N;
    }
  }

private:
  MMOYAML::Object &Obj;
  raw_ostream &Out;
  support::endian::Writer Writer;
};

namespace llvm::yaml {
bool yaml2mmo(MMOYAML::Object &Obj, raw_ostream &Out, ErrorHandler /*EH*/) {
  MMOWriter Writer(Obj, Out);
  return Writer.writeMMO();
}
} // namespace llvm::yaml
