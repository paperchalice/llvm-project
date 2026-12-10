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

#include <chrono>
#include <optional>
#include <vector>

namespace llvm::object {

struct MMOSymbol {
  std::string Name;
  MMO::Tetra Serial;
  MMO::Octa Equiv;
  bool IsReg = false;
};

struct MMOSymNode {
  int Serial;
  uint64_t Equiv; //< the equivalent value
  bool IsReg = false;
};

struct MMOTrieNode {
  uint16_t Ch; //< the (possibly wyde) character stored here
  std::unique_ptr<MMOTrieNode> Left, Mid,
      Right;                       //< downward in the ternary trie
  std::optional<MMOSymNode> Sym;   //< equivalents of symbols

  MMOTrieNode(char C) : Ch(C) {}
};

class MMOSymbolTrie {
public:
  LLVM_ABI MMOSymbolTrie();

  LLVM_ABI MMOTrieNode &search(StringRef Name);

  LLVM_ABI void outStab(raw_ostream &OS) const;

private:
  LLVM_ABI MMOTrieNode &search(MMOTrieNode &N, StringRef Name);
  LLVM_ABI void outStab(const MMOTrieNode *T, raw_ostream &OS) const;

private:
  std::unique_ptr<MMOTrieNode> Root;
  int SerialCnt = 0;
};

class LLVM_ABI MMOObjectFile : public ObjectFile {
public:
  MMOObjectFile(MemoryBufferRef Object, Error &Err);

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
  std::optional<MMO::Timestamp> getCreationTime() const { return CreationTime; }

private:
  std::vector<uint64_t> Postamble;
  StringRef STabData;
  StringMap<MMOSymbol> SymbolTable;
  std::optional<MMO::Timestamp> CreationTime;
};

} // namespace llvm::object

#endif // LLVM_OBJECT_MMO_H
