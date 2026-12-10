//===- mmo2yaml.cpp - MMO to yaml conversion tool -------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "obj2yaml.h"
#include "llvm/Object/MMO.h"
#include "llvm/ObjectYAML/MMOYAML.h"
#include "llvm/Support/YAMLTraits.h"

using namespace llvm;

namespace {

class MMODumper {
public:
  MMODumper(const object::MMOObjectFile &Obj) : Obj(Obj) {}

  MMOYAML::Object &getYAMLObj() { return YAMLObj; }

  Error dump() {
    YAMLObj.Pre.Version = Obj.getPreamble().Version;
    YAMLObj.Pre.CreationTime = Obj.getPreamble().CreationTime;
    if (auto ExtraData = Obj.getPreamble().AdditionalData)
      YAMLObj.Pre.ExtraData = *ExtraData;

    using namespace object;
    using namespace MMOYAML;
    for (const auto *Frag : Obj.getFrags())
      YAMLObj.Fragments.emplace_back(MMOYAML::dumpFrag(Frag));

    YAMLObj.Post.Gs = llvm::to_vector_of<yaml::Hex64>(Obj.getPostamble());
    YAMLObj.Symbols = Obj.getSymbols();
    return Error::success();
  }

private:
  const object::MMOObjectFile &Obj;
  MMOYAML::Object YAMLObj;
};

} // namespace

Error mmo2yaml(raw_ostream &Out, const object::MMOObjectFile &Obj) {
  MMODumper Dumper(Obj);
  if (Error E = Dumper.dump())
    return E;

  yaml::Output Yout(Out);
  Yout << Dumper.getYAMLObj();
  return llvm::Error::success();
}
