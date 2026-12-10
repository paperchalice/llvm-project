//===- MMO.h - MMO object file implementation -----------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file declares the MMOObjectFile class.
// Record classes and derivatives are also declared and implemented.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_OBJECT_MMO_H
#define LLVM_OBJECT_MMO_H

#include "llvm/ADT/StringMap.h"
#include "llvm/BinaryFormat/MMO.h"
#include "llvm/Object/ObjectFile.h"
#include "llvm/Support/Casting.h"
#include "llvm/Support/DataExtractor.h"

#include <chrono>
#include <optional>
#include <vector>

namespace llvm::object {

struct MMOSymbol {
  std::string Name;
  MMO::Tetra Serial;
  MMO::Octa Equiv = 0;
  bool IsReg = false;
  size_t Offset; //< point to the end of the symbol when parsing symbol table
};

class LLVM_ABI MMOObjectFile : public ObjectFile {
public:
  struct Preamble {
    uint8_t Version = 1;
    std::optional<MMO::Timestamp> CreationTime;
    std::optional<ArrayRef<uint8_t>> AdditionalData;
    uint8_t getZ() const {
      if (AdditionalData)
        return 1 + AdditionalData->size() / 4;
      if (CreationTime)
        return 1;
      return 0;
    }
  };

  struct Frag {
    enum FragKind {
      Bin,
      Quote,
      Loc,
      Skip,
      Fixo,
      Fixr,
      Fixrx,
      File,
      Line,
      Spec,
      Err,
    } Kind;
    Frag(FragKind Kind) : Kind(Kind) {}
    // vtable anchor
    virtual void anchor();
    virtual ~Frag() = default;
  };

  struct BinFrag : Frag {
    ArrayRef<uint8_t> Data;
    BinFrag(ArrayRef<uint8_t> Data) : Frag(FragKind::Bin), Data(Data) {}
    static bool classof(const Frag *F) { return F->Kind == Frag::Bin; }
  };

  struct LoaderInst : Frag {
    LoaderInst(FragKind Kind) : Frag(Kind) {}
    static bool classof(const Frag *F) { return F->Kind != Frag::Bin; }
  };

  struct Quote : LoaderInst {
    uint32_t Value;
    Quote(uint32_t Value) : LoaderInst(Frag::Quote), Value(Value) {}
    static bool classof(const Frag *F) { return F->Kind == Frag::Quote; }
  };

  struct Loc : LoaderInst {
    uint64_t Address;
    Loc(uint64_t Address) : LoaderInst(Frag::Loc), Address(Address) {}
    static bool classof(const Frag *F) { return F->Kind == Frag::Loc; }
  };

  struct Skip : LoaderInst {
    uint16_t Delta;
    Skip(uint16_t Delta) : LoaderInst(Frag::Skip), Delta(Delta) {}
    static bool classof(const Frag *F) { return F->Kind == Frag::Skip; }
  };

  struct Fixo : LoaderInst {
    uint64_t Address;
    Fixo(uint64_t Address) : LoaderInst(Frag::Fixo), Address(Address) {}
    static bool classof(const Frag *F) { return F->Kind == Frag::Fixo; }
  };

  struct Fixr : LoaderInst {
    uint16_t Delta;
    Fixr(uint16_t Delta) : LoaderInst(Frag::Fixr), Delta(Delta) {}
    static bool classof(const Frag *F) { return F->Kind == Frag::Fixr; }
  };

  struct Fixrx : LoaderInst {
    int32_t Delta;
    bool FixJmp;
    Fixrx(int32_t Delta, bool FixJmp)
        : LoaderInst(Frag::Fixrx), Delta(Delta), FixJmp(FixJmp) {}
    static bool classof(const Frag *F) { return F->Kind == Frag::Fixrx; }
  };

  struct File : LoaderInst {
    uint8_t Number;
    StringRef Name;
    File(uint8_t Number, StringRef Name)
        : LoaderInst(Frag::File), Number(Number), Name(Name) {}
    static bool classof(const Frag *F) { return F->Kind == Frag::File; }
  };

  struct Line : LoaderInst {
    uint16_t Number;
    Line(uint16_t Number) : LoaderInst(Frag::Line), Number(Number) {}
    static bool classof(const Frag *F) { return F->Kind == Frag::Line; }
  };

  struct Spec : LoaderInst {
    uint16_t Type;
    Spec(uint16_t Type) : LoaderInst(Frag::Spec), Type(Type) {}
    static bool classof(const Frag *F) { return F->Kind == Frag::Spec; }
  };

  // special frag for error case
  struct ErrFrag : Frag {
    uint32_t Tetra;  //< the problematic tetra
    std::string Msg; //< error message
    ErrFrag(uint32_t Tetra, const Twine &Msg)
        : Frag(FragKind::Err), Tetra(Tetra), Msg(Msg.str()) {}
    static bool classof(const Frag *F) { return F->Kind == Frag::Err; }
  };

public:
  MMOObjectFile(MemoryBufferRef Object, Error &Err,
                bool InitPrintPoints = false);

public:
  Expected<SubtargetFeatures> getFeatures() const override;
  StringRef getFileFormatName() const override;
  // MMO is non relocatable by definition
  bool isRelocatableObject() const override { return false; }

  // ObjectFile interface
  // SymbolRef related interface
  Expected<StringRef> getSymbolName(DataRefImpl Symb) const override;
  Expected<uint64_t> getSymbolAddress(DataRefImpl Symb) const override;
  uint64_t getSymbolValueImpl(DataRefImpl Symb) const override;
  uint32_t getSymbolAlignment(DataRefImpl Symb) const override;
  uint64_t getCommonSymbolSizeImpl(DataRefImpl Symb) const override;
  Expected<SymbolRef::Type> getSymbolType(DataRefImpl Symb) const override;
  Expected<section_iterator> getSymbolSection(DataRefImpl Symb) const override;

  // SectionRef related interface
  void moveSectionNext(DataRefImpl &Sec) const override;
  Expected<StringRef> getSectionName(DataRefImpl Sec) const override;
  uint64_t getSectionAddress(DataRefImpl Sec) const override;
  uint64_t getSectionIndex(DataRefImpl Sec) const override;
  uint64_t getSectionSize(DataRefImpl Sec) const override;
  Expected<ArrayRef<uint8_t>>
  getSectionContents(DataRefImpl Sec) const override;
  uint64_t getSectionAlignment(DataRefImpl Sec) const override;
  bool isSectionCompressed(DataRefImpl Sec) const override;
  bool isSectionText(DataRefImpl Sec) const override;
  bool isSectionData(DataRefImpl Sec) const override;
  bool isSectionBSS(DataRefImpl Sec) const override;
  // A section is 'virtual' if its contents aren't present in the object image.
  bool isSectionVirtual(DataRefImpl Sec) const override;
  section_iterator section_begin() const override;
  section_iterator section_end() const override;

  // RelocationRef related interface
  void moveRelocationNext(DataRefImpl &Rel) const override;
  uint64_t getRelocationOffset(DataRefImpl Rel) const override;
  symbol_iterator getRelocationSymbol(DataRefImpl Rel) const override;
  uint64_t getRelocationType(DataRefImpl Rel) const override;
  void getRelocationTypeName(DataRefImpl Rel,
                             SmallVectorImpl<char> &Result) const override;
  relocation_iterator section_rel_begin(DataRefImpl Sec) const override;
  relocation_iterator section_rel_end(DataRefImpl Sec) const override;

  Triple::ArchType getArch() const override { return Triple::mmix; }
  uint8_t getBytesInAddress() const override { return 8; }

  // SymbolicFile interface
  void moveSymbolNext(DataRefImpl &Symb) const override;
  Expected<uint32_t> getSymbolFlags(DataRefImpl Symb) const override;
  bool is64Bit() const override { return true; }
  basic_symbol_iterator symbol_begin() const override;
  basic_symbol_iterator symbol_end() const override;

  static bool classof(const Binary *v) { return v->isMMO(); }

public:
  const Preamble &getPreamble() const { return Pre; }
  ArrayRef<uint64_t> getPostamble() const { return Post; }
  ArrayRef<MMOSymbol> getSymbols() const { return Symbols; }

  // dump symbol table, used by yaml2obj
  LLVM_ABI static void writeSymbolTable(ArrayRef<MMOSymbol> Symbols,
                                        raw_ostream &OS);

  auto getFrags() const {
    return llvm::make_pointer_range(llvm::make_pointee_range(Frags));
  }
  auto getFrags() {
    return llvm::make_pointer_range(llvm::make_pointee_range(Frags));
  }

  ArrayRef<uint8_t> getBytes() const { return getData().bytes(); }

private:
  LLVM_ABI void parsePreamble(DataExtractor Data, DataExtractor::Cursor &Cur);
  LLVM_ABI Error parseContent(DataExtractor Data, DataExtractor::Cursor &Cur);
  LLVM_ABI Error genErrFrag(uint32_t Tetra, const Twine &Msg);

private:
  Preamble Pre;
  // these frags tracks mmo file data 1:1 faithfully
  std::vector<std::unique_ptr<Frag>> Frags;
  SmallVector<uint64_t> Post;
  std::vector<MMOSymbol> Symbols;
  bool GenerateErrFrag; //< if true, errors are represented in ErrFrag instead
                        // of out Err parameter
};

} // namespace llvm::object

#endif // LLVM_OBJECT_MMO_H
