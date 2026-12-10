//===- MMOYAML.cpp - MMO YAMLIO implementation ----------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/ObjectYAML/MMOYAML.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/Support/MathExtras.h"

#include <ctime>
#include <iomanip>
#include <sstream>

using namespace llvm;
using namespace yaml;
using namespace MMOYAML;
using object::MMOObjectFile;
using support::endian::Writer;

void ScalarTraits<SHex32>::output(const SHex32 &Val, void *, raw_ostream &Out) {
  int32_t V = Val;
  if (V < 0)
    Out << '-';
  V = std::abs(V);
  Out << format("0x%" PRIX32, (uint32_t)V);
}

StringRef ScalarTraits<SHex32>::input(StringRef Scalar, void *, SHex32 &Val) {
  long long Num;
  if (getAsSignedInteger(Scalar, 0, Num))
    return "invalid signed hex64 number";
  Val = Num;
  return StringRef();
}

MMO::Byte Preamble::getZ() const {
  if (ExtraData)
    return ExtraData->binary_size() / 4 + 1;
  if (CreationTime)
    return 1;
  return 0;
}

// frag mappings

void Fragment::anchor() {}

namespace {

struct BinFrag : Fragment {
  yaml::BinaryRef Bin;
  BinFrag() = default;
  BinFrag(const MMOObjectFile::BinFrag &Frag) : Bin(Frag.Data) {}
  void mapping(yaml::IO &IO) override { IO.mapRequired("Bin", Bin); }
  void write(Writer &Writer) const override { Bin.writeAsBinary(Writer.OS); }
};

struct ErrFrag : Fragment {
  yaml::Hex32 Tetra;
  ErrFrag() = default;
  void mapping(yaml::IO &IO) override { IO.mapRequired("Error", Tetra); }
  void write(Writer &Writer) const override { Writer.write(Tetra.value); }
};

struct LoaderInstruction : Fragment {
  LOpcode LOpc;
  LoaderInstruction() = default;
  LoaderInstruction(MMO::LoaderOpcode LOpc) : LOpc(LOpc) {}
  void mapping(yaml::IO &IO) override {
    IO.mapRequired("LOpcode", LOpc);
    mapOps(IO);
  }
  virtual void mapOps(yaml::IO &IO) = 0;
};

#define MAP(field) IO.mapRequired(#field, field)
struct LOpQuote : LoaderInstruction {
  yaml::Hex32 Value;
  LOpQuote() = default;
  LOpQuote(const object::MMOObjectFile::Quote &LOp)
      : LoaderInstruction(MMO::LOP_QUOTE), Value(LOp.Value) {}
  void mapOps(yaml::IO &IO) override { MAP(Value); }
  void write(Writer &Writer) const override;
};

struct LOpLoc : LoaderInstruction {
  yaml::Hex64 Address;
  LOpLoc() = default;
  LOpLoc(const object::MMOObjectFile::Loc &LOp)
      : LoaderInstruction(MMO::LOP_LOC), Address(LOp.Address) {}
  void mapOps(yaml::IO &IO) override { MAP(Address); }
  void write(Writer &Writer) const override {
    Writer.OS << MMO::MM << MMO::LOP_LOC;
    uint64_t Addr = Address;
    Writer.write<uint8_t>(Addr >> 56);
    Addr &= 0x00ff'ffff'ffff'ffff;
    if (Hi_32(Addr)) {
      Writer.write<uint8_t>(2);
      Writer.write(Addr);
    } else {
      Writer.write<uint8_t>(1);
      Writer.write(Lo_32(Addr));
    }
  }
};

struct LOpSkip : LoaderInstruction {
  yaml::Hex16 Delta;
  LOpSkip() = default;
  LOpSkip(const object::MMOObjectFile::Skip &LOp)
      : LoaderInstruction(MMO::LOP_SKIP), Delta(LOp.Delta) {}
  void mapOps(yaml::IO &IO) override { MAP(Delta); }
  void write(Writer &Writer) const override {
    Writer.OS << MMO::MM << MMO::LOP_SKIP;
    Writer.write(Delta);
  }
};

struct LOpFixo : LoaderInstruction {
  yaml::Hex64 Address;
  LOpFixo() = default;
  LOpFixo(const object::MMOObjectFile::Fixo &LOp)
      : LoaderInstruction(MMO::LOP_FIXO), Address(LOp.Address) {}
  void mapOps(yaml::IO &IO) override { MAP(Address); }
  void write(Writer &Writer) const override {
    Writer.OS << MMO::MM << MMO::LOP_FIXO;
    uint64_t Addr = Address;
    Writer.write<uint8_t>(Addr >> 56);
    Addr &= 0x00ff'ffff'ffff'ffff;
    if (Hi_32(Addr)) {
      Writer.write<uint8_t>(2);
      Writer.write(Addr);
    } else {
      Writer.write<uint8_t>(1);
      Writer.write(Lo_32(Addr));
    }
  }
};

struct LOpFixr : LoaderInstruction {
  yaml::Hex16 Delta;
  LOpFixr() = default;
  LOpFixr(const object::MMOObjectFile::Fixr &LOp)
      : LoaderInstruction(MMO::LOP_FIXR), Delta(LOp.Delta) {}
  void mapOps(yaml::IO &IO) override { MAP(Delta); }
  void write(Writer &Writer) const override {
    Writer.OS << MMO::MM << MMO::LOP_FIXR;
    Writer.write(Delta);
  }
};

struct LOpFixrx : LoaderInstruction {
  SHex32 Delta;
  bool FixJmp;
  LOpFixrx() = default;
  LOpFixrx(const object::MMOObjectFile::Fixrx &LOp)
      : LoaderInstruction(MMO::LOP_FIXRX), Delta(LOp.Delta),
        FixJmp(LOp.FixJmp) {}
  void mapOps(yaml::IO &IO) override {
    MAP(Delta);
    MAP(FixJmp);
  }
  void write(Writer &Writer) const override {
    Writer.OS << MMO::MM << MMO::LOP_FIXRX << '\0';
    const uint8_t Z = FixJmp ? 24 : 16;
    Writer.write(Z);
    const uint32_t ZMask = maskTrailingOnes<uint32_t>(Z);
    const int32_t DeltaVal = Delta;
    int32_t EncVal = Delta & ZMask;
    if (DeltaVal < 0)
      EncVal |= 1 << 24;
    Writer.write(EncVal);
  }
};

struct LOpFile : LoaderInstruction {
  uint8_t Number;
  StringRef Name;
  LOpFile() = default;
  LOpFile(const object::MMOObjectFile::File &LOp)
      : LoaderInstruction(MMO::LOP_FILE), Number(LOp.Number), Name(LOp.Name) {}
  void mapOps(yaml::IO &IO) override {
    MAP(Number);
    MAP(Name);
  }
  void write(Writer &Writer) const override {
    Writer.OS << MMO::MM << MMO::LOP_FILE << Number;
    uint32_t AlignedLen = alignTo(Name.size(), 4);
    Writer.write<uint8_t>(AlignedLen / 4);
    Writer.OS << Name;
    Writer.OS.write_zeros(AlignedLen - Name.size());
  }
};

struct LOpLine : LoaderInstruction {
  uint16_t Number;
  LOpLine() = default;
  LOpLine(const object::MMOObjectFile::Line &LOp)
      : LoaderInstruction(MMO::LOP_LINE), Number(LOp.Number) {}
  void mapOps(yaml::IO &IO) override { MAP(Number); }
  void write(Writer &Writer) const override {
    Writer.OS << MMO::MM << MMO::LOP_LINE;
    Writer.write(Number);
  }
};

struct LOpSpec : LoaderInstruction {
  uint16_t Type;
  LOpSpec() = default;
  LOpSpec(const object::MMOObjectFile::Spec &LOp)
      : LoaderInstruction(MMO::LOP_SPEC), Type(LOp.Type) {}
  void mapOps(yaml::IO &IO) override { MAP(Type); }
  void write(Writer &Writer) const override {
    Writer.OS << MMO::MM << MMO::LOP_SPEC;
    Writer.write(Type);
  }
};

#undef MAP

} // namespace

void LOpQuote::write(Writer &Writer) const {
  Writer.OS << MMO::MM << MMO::LOP_QUOTE << '\0' << '\x1';
  Writer.write(Value);
}

// yaml mappings

void ScalarEnumerationTraits<LOpcode>::enumeration(IO &IO, LOpcode &Value) {
#define ECase(X) IO.enumCase(Value, #X, MMO::LOP_##X)
  ECase(QUOTE);
  ECase(LOC);
  ECase(SKIP);
  ECase(FIXO);
  ECase(FIXR);
  ECase(FIXRX);
  ECase(FILE);
  ECase(LINE);
  ECase(SPEC);
#undef ECase
}

void MappingTraits<Preamble>::mapping(IO &IO, Preamble &Pre) {
  IO.mapOptional("Version", Pre.Version);
  // TODO: map to string representation in C++ 20
  if (IO.outputting()) {
    if (Pre.CreationTime) {
      time_t T = sys::toTimeT(*Pre.CreationTime);
      IO.mapOptional("CreationTime", T);
    }
  } else {
    std::optional<std::time_t> Timestamp;
    IO.mapOptional("CreationTime", Timestamp);
    if (Timestamp)
      Pre.CreationTime = sys::toUtcTime(*Timestamp);
  }

  IO.mapOptional("ExtraData", Pre.ExtraData);
}

void MappingTraits<std::unique_ptr<Fragment>>::mapping(
    IO &IO, std::unique_ptr<Fragment> &Frag) {
  if (IO.outputting()) {
    Frag->mapping(IO);
    return;
  }

  StringSet<> Keys;
  Keys.insert_range(IO.keys());
  if (Keys.contains("LOpcode")) {
    LOpcode LOpc;
    IO.mapRequired("LOpcode", LOpc);
    switch (LOpc) {
    case MMO::LOP_QUOTE:
      Frag = std::make_unique<LOpQuote>();
      Frag->mapping(IO);
      break;
    case MMO::LOP_LOC:
      Frag = std::make_unique<LOpLoc>();
      Frag->mapping(IO);
      break;
    case MMO::LOP_SKIP:
      Frag = std::make_unique<LOpSkip>();
      Frag->mapping(IO);
      break;
    case MMO::LOP_FIXO:
      Frag = std::make_unique<LOpFixo>();
      Frag->mapping(IO);
      break;
    case MMO::LOP_FIXR:
      Frag = std::make_unique<LOpFixr>();
      Frag->mapping(IO);
      break;
    case MMO::LOP_FIXRX:
      Frag = std::make_unique<LOpFixrx>();
      Frag->mapping(IO);
      break;
    case MMO::LOP_FILE:
      Frag = std::make_unique<LOpFile>();
      Frag->mapping(IO);
      break;
    case MMO::LOP_LINE:
      Frag = std::make_unique<LOpLine>();
      Frag->mapping(IO);
      break;
    case MMO::LOP_SPEC:
      Frag = std::make_unique<LOpSpec>();
      Frag->mapping(IO);
      break;
    default:
      break;
    }
    return;
  }

  if (Keys.contains("Bin")) {
    Frag = std::make_unique<BinFrag>();
    Frag->mapping(IO);
    return;
  }

  if (Keys.contains("Error")) {
    Frag = std::make_unique<ErrFrag>();
    Frag->mapping(IO);
    return;
  }
}

void MappingTraits<Symbol>::mapping(IO &IO, Symbol &Sym) {
  if (IO.outputting())
    IO.mapTag("!Reg", Sym.IsReg);
  else
    Sym.IsReg = IO.mapTag("!Reg");
  IO.mapRequired("Name", Sym.Name);
  IO.mapRequired("Serial", Sym.Serial);
  if (IO.outputting() && !Sym.IsReg) {
    Hex64 H64 = Sym.Equiv;
    IO.mapRequired("Equiv", H64);
  } else {
    IO.mapRequired("Equiv", Sym.Equiv);
  }
}

void MappingTraits<Object>::mapping(IO &IO, Object &O) {
  IO.mapTag("!MMO", true);
  IO.mapRequired("Preamble", O.Pre);
  IO.mapRequired("Fragments", O.Fragments);
  IO.mapRequired("Postamble", O.Post.Gs);
  IO.mapRequired("SymbolTable", O.Symbols);

  llvm::sort(O.Symbols, [](const Symbol &LHS, const Symbol &RHS) {
    return LHS.Serial < RHS.Serial;
  });
}

std::unique_ptr<Fragment>
llvm::MMOYAML::dumpFrag(const object::MMOObjectFile::Frag *Frag) {
  using namespace object;
  if (auto *BF = dyn_cast<MMOObjectFile::BinFrag>(Frag))
    return std::make_unique<BinFrag>(*BF);
#define HANDLE_LOP(op)                                                         \
  if (auto *LOp = dyn_cast<MMOObjectFile::op>(Frag))                           \
    return std::make_unique<LOp##op>(*LOp);
  HANDLE_LOP(Quote)
  HANDLE_LOP(Loc)
  HANDLE_LOP(Skip)
  HANDLE_LOP(Fixo)
  HANDLE_LOP(Fixr)
  HANDLE_LOP(Fixrx)
  HANDLE_LOP(File)
  HANDLE_LOP(Line)
  HANDLE_LOP(Spec)
#undef HANDLE_LOP
  llvm_unreachable("unexpected frag kind");
}
