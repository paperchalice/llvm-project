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
    writeFrags();
    writePostamble();

    size_t StabBegin = Out.tell();
    writeSymbolTable();
    size_t StabSize = Out.tell() - StabBegin - 4;
    size_t AlignedStabSize = alignTo(StabSize, 4);
    Out.write_zeros(AlignedStabSize - StabSize);
    Out << MM << LOP_END;
    Writer.write<Wyde>(AlignedStabSize / 4);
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

    if (Pre.ExtraData) {
      Pre.ExtraData->writeAsBinary(Out);
      Out.write_zeros(offsetToAlignment(Pre.ExtraData->binary_size(), Align4));
    }
  }

  void writeFrags() {
    for (auto &Frag : Obj.Fragments)
      Frag->write(Writer);
  }

  void writePostamble() {
    const Postamble &Post = Obj.Post;
    Out << MM << LOP_POST << '\0' << Post.getG();
    for (uint64_t G : Post.Gs)
      Writer.write(G);
  }

  void writeSymbolTable() {
    Out << MM << LOP_STAB;
    Writer.write<MMO::Wyde>(0);

    object::MMOObjectFile::writeSymbolTable(Obj.Symbols, Out);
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
