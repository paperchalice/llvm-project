//===- MMO.cpp - MMIX object file implementation --------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/Object/MMO.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/MathExtras.h"
#include "llvm/TargetParser/SubtargetFeature.h"

using namespace llvm;
using namespace llvm::object;

// MMO symbol trie

MMOSymbolTrie::MMOSymbolTrie() : Root(std::make_unique<MMOTrieNode>(':')) {
  Root->Mid = std::make_unique<MMOTrieNode>('^');
}

MMOTrieNode &MMOSymbolTrie::search(StringRef Name) {
  return search(*Root, Name);
}

MMOTrieNode &MMOSymbolTrie::search(MMOTrieNode &T, StringRef Name) {
  MMOTrieNode *TT = &T; // previous trie node
  for (auto P = Name.begin(), E = Name.end(); P != E;) {
    if (TT->Mid) {
      TT = TT->Mid.get();
      while (*P != TT->Ch) {
        if (*P < TT->Ch) {
          if (!TT->Left)
            TT->Left = std::make_unique<MMOTrieNode>(*P++);
          TT = TT->Left.get();
        } else {
          if (!TT->Right)
            TT->Right = std::make_unique<MMOTrieNode>(*P++);
          TT = TT->Right.get();
        }
      }
    } else {
      TT->Mid = std::make_unique<MMOTrieNode>(*P++);
      TT = TT->Mid.get();
    }
  }
  return *TT;
}

void MMOSymbolTrie::outStab(raw_ostream &OS) const { outStab(Root.get(), OS); }

void MMOSymbolTrie::outStab(const MMOTrieNode *T, raw_ostream &OS) const {
  unsigned char M = 0;
  if (T->Ch > 0xff)
    M += MMO::MMO3_WCHAR;
  if (T->Left)
    M += MMO::MMO3_LEFT;
  if (T->Mid)
    M += MMO::MMO3_MIDDLE;
  if (T->Right)
    M += MMO::MMO3_RIGHT;

  MMO::Octa X;
  if (T->Sym) {
    const MMOSymNode &Sym = *T->Sym;
    X = Sym.Equiv;
    if (Sym.IsReg) {
      M += 0xf;
    } else {
      // Encode the length of Equiv
      if (MMO::DATA_SEGMENT_START <= X &&
          X < MMO::DATA_SEGMENT_START + MMO::DATA_SEGMENT_SIZE) {
        X -= MMO::DATA_SEGMENT_START;
        M += 8;
      }
      int Len = alignTo(64 - llvm::countl_zero(X), 8) / 8;
      if (Len == 0)
        Len = 1;
      M += Len;
    }
  }

  OS << M;
  if (T->Left)
    outStab(T->Left.get(), OS);
  if (M & 0x2f) {
    // Visit T and traverse T->Mid
    if (M & MMO::MMO3_WCHAR)
      OS.write((unsigned char)(T->Ch >> 8));
    OS.write((unsigned char)T->Ch);
    M &= 0xf;
    if (M > 8)
      M -= 8;

    if (M == 0xf) {
      OS.write(X);
    } else {
      unsigned char Buf[8];
      support::endian::write64be(Buf, X);
      for(int I = 8 - M; I != 8; ++I)
        OS.write(Buf[I]);
    }

    if (T->Mid)
      outStab(T->Mid.get(), OS);
  }
  if (T->Right)
    outStab(T->Right.get(), OS);
}

MMOObjectFile::MMOObjectFile(MemoryBufferRef Buffer, Error &Err)
    : ObjectFile(Binary::ID_MMO, Buffer) {
  ErrorAsOutParameter ErrAsOutParam(Err);
  if (!getData().starts_with("\x98\x09")) {
    Err = make_error<StringError>("invalid magic number",
                                  object_error::parse_failed);
    return;
  }

  // make sure buffer size is 4 byte aligned
  StringRef Data = getData();
  Data = Data.drop_back(Data.size() & 3);
  StringRef Post = Data.take_back(4);
  if (!Post.starts_with("\x98\x0c")) {
    Err = make_error<StringError>("invalid file postamble",
                                  object_error::parse_failed);
    return;
  }

  using namespace llvm::support::endian;
  size_t STabSize = read16be(Post.drop_front(2).data()) * 4;
  STabData = StringRef(Post.data() - STabSize, STabSize);
}

Expected<SubtargetFeatures> MMOObjectFile::getFeatures() const {
  return SubtargetFeatures();
}

StringRef MMOObjectFile::getFileFormatName() const { return "MMO"; }

Expected<StringRef> MMOObjectFile::getSymbolName(DataRefImpl Symb) const {
  return "";
}
Expected<uint64_t> MMOObjectFile::getSymbolAddress(DataRefImpl Symb) const {
  return 0;
}
uint64_t MMOObjectFile::getSymbolValueImpl(DataRefImpl Symb) const { return 0; }
uint32_t MMOObjectFile::getSymbolAlignment(DataRefImpl Symb) const { return 8; }
uint64_t MMOObjectFile::getCommonSymbolSizeImpl(DataRefImpl Symb) const {
  return 8;
}
Expected<SymbolRef::Type> MMOObjectFile::getSymbolType(DataRefImpl Symb) const {
  return SymbolRef::ST_Unknown;
}
Expected<section_iterator>
MMOObjectFile::getSymbolSection(DataRefImpl Symb) const {
  DataRefImpl Ret;
  return section_iterator(SectionRef(Ret, this));
}

Expected<std::unique_ptr<ObjectFile>>
ObjectFile::createMMOObjectFile(MemoryBufferRef Buffer) {
  Error Err = Error::success();
  auto ObjectFile = std::make_unique<MMOObjectFile>(Buffer, Err);
  if (Err)
    return std::move(Err);

  return std::move(ObjectFile);
}

// SectionRef related interface
void MMOObjectFile::moveSectionNext(DataRefImpl &Sec) const {}

Expected<StringRef> MMOObjectFile::getSectionName(DataRefImpl Sec) const {
  return "";
}

uint64_t MMOObjectFile::getSectionAddress(DataRefImpl Sec) const { return 0; }
uint64_t MMOObjectFile::getSectionIndex(DataRefImpl Sec) const { return 0; }
uint64_t MMOObjectFile::getSectionSize(DataRefImpl Sec) const { return 0; }
Expected<ArrayRef<uint8_t>>
MMOObjectFile::getSectionContents(DataRefImpl Sec) const {
  static uint8_t Dummy[1];
  return Dummy;
}
uint64_t MMOObjectFile::getSectionAlignment(DataRefImpl Sec) const { return 8; }
bool MMOObjectFile::isSectionCompressed(DataRefImpl Sec) const { return false; }
bool MMOObjectFile::isSectionText(DataRefImpl Sec) const { return false; }
bool MMOObjectFile::isSectionData(DataRefImpl Sec) const { return false; }
bool MMOObjectFile::isSectionBSS(DataRefImpl Sec) const { return false; }
bool MMOObjectFile::isSectionVirtual(DataRefImpl Sec) const { return false; }
section_iterator MMOObjectFile::section_begin() const {
  DataRefImpl DRI;
  return section_iterator(SectionRef(DRI, this));
}
section_iterator MMOObjectFile::section_end() const {
  DataRefImpl DRI;
  return section_iterator(SectionRef(DRI, this));
}

// RelocationRef related interface
void MMOObjectFile::moveRelocationNext(DataRefImpl &Rel) const {}
uint64_t MMOObjectFile::getRelocationOffset(DataRefImpl Rel) const { return 0; }
symbol_iterator MMOObjectFile::getRelocationSymbol(DataRefImpl Rel) const {
  return symbol_iterator(SymbolRef(Rel, this));
}
uint64_t MMOObjectFile::getRelocationType(DataRefImpl Rel) const { return 0; }
void MMOObjectFile::getRelocationTypeName(DataRefImpl Rel,
                                          SmallVectorImpl<char> &Result) const {
  Result.clear();
}

relocation_iterator MMOObjectFile::section_rel_begin(DataRefImpl Sec) const {
  DataRefImpl Ret;
  return relocation_iterator(RelocationRef(Ret, this));
}
relocation_iterator MMOObjectFile::section_rel_end(DataRefImpl Sec) const {
  DataRefImpl Ret;
  return relocation_iterator(RelocationRef(Ret, this));
}

// SymbolicFile interface
void MMOObjectFile::moveSymbolNext(DataRefImpl &Symb) const {}
Expected<uint32_t> MMOObjectFile::getSymbolFlags(DataRefImpl Symb) const {
  return 0;
}
basic_symbol_iterator MMOObjectFile::symbol_begin() const {
  return basic_symbol_iterator(BasicSymbolRef());
}
basic_symbol_iterator MMOObjectFile::symbol_end() const {
  return basic_symbol_iterator(BasicSymbolRef());
}
