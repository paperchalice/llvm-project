//===- MMO.cpp - MMIX object file implementation --------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/Object/MMO.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringTable.h"
#include "llvm/Support/Allocator.h"
#include "llvm/Support/ConvertUTF.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/MathExtras.h"
#include "llvm/TargetParser/SubtargetFeature.h"

#include <type_traits>
#include <variant>

using namespace llvm;
using namespace llvm::object;
using namespace support::endian;

// MMO symbol trie

namespace {

struct SymNode {
  MMO::Tetra Serial;
  uint64_t Equiv; //< the equivalent value
  bool IsReg = false;

  SymNode(const MMOSymbol &Sym)
      : Serial(Sym.Serial), Equiv(Sym.Equiv), IsReg(Sym.IsReg) {}
};

struct TrieNode {
  uint16_t Ch = 0; //< the (possibly wyde) character stored here
  TrieNode *Left = nullptr;
  TrieNode *Mid = nullptr;
  TrieNode *Right = nullptr;  //< downward in the ternary trie
  std::optional<SymNode> Sym; //< equivalents of symbols

  TrieNode(char C) : Ch(C) {}
  TrieNode(uint16_t C) : Ch(C) {}
};

static_assert(std::is_trivially_destructible_v<TrieNode>,
              "TrieNode should be trivially destructible.");

static TrieNode &searchNode(TrieNode *&T, uint16_t C, BumpPtrAllocator &Alloc) {
  if (!T)
    T = new (Alloc) TrieNode(C);
  if (T->Ch == C)
    return *T;
  if (C < T->Ch)
    return searchNode(T->Left, C, Alloc);
  return searchNode(T->Right, C, Alloc);
}

static TrieNode *pruneNode(TrieNode *T) {
  bool Useful = T->Sym.has_value();

  if (T->Left) {
    T->Left = pruneNode(T->Left);
    Useful |= (bool)T->Left;
  }
  if (T->Mid) {
    T->Mid = pruneNode(T->Mid);
    Useful |= (bool)T->Mid;
  }
  if (T->Right) {
    T->Right = pruneNode(T->Right);
    Useful |= (bool)T->Right;
  }

  if (Useful)
    return T;
  return nullptr;
}

static SmallVector<uint16_t, 0> getNameEncoding(StringRef Name) {
  const UTF8 *SourceBegin = Name.bytes_begin();
  SmallVector<UTF32, 0> CodePoints(Name.size());
  UTF32 *TargetBegin = CodePoints.begin();
  UTF32 *TargetEnd = CodePoints.end();
  ConvertUTF8toUTF32(&SourceBegin, Name.bytes_end(), &TargetBegin, TargetEnd,
                     lenientConversion);

  SmallVector<uint16_t, 0> Chars;
  for (UTF32 C : CodePoints) {
    if (0x0800 <= C && C <= 0xFFFF) {
      // in this case UTF16 is cheaper than UTF8
      const UTF32 *CStart = &C;
      UTF16 UTF16C;
      UTF16 *UTF16CStart = &UTF16C;
      ConvertUTF32toUTF16(&CStart, CStart + 1, &UTF16CStart, UTF16CStart + 1,
                          lenientConversion);
      Chars.push_back(UTF16C);
    } else {
      char Buf[UNI_MAX_UTF8_BYTES_PER_CODE_POINT] = {};
      char *ResultPtr = Buf;
      ConvertCodePointToUTF8(C, ResultPtr);
      for (char *I = Buf; I != ResultPtr; ++I)
        Chars.push_back((uint8_t)*I);
    }
  }
  return Chars;
}

static unsigned encodeUBEB128(uint64_t Value, raw_ostream &OS) {
  unsigned Len = Value ? alignTo(64 - llvm::countl_zero(Value), 7) / 7 : 1;
  for (unsigned I = Len - 1; I != 0; --I)
    OS.write(Value & (0x7fUL << I * 7));
  // Mark this byte is the end.
  OS << char((Value & 0x7f) | 0x80);
  return Len;
}

static void outStabImpl(const TrieNode &T, raw_ostream &OS) {
  MMO::Byte M = 0;
  if (T.Ch > 0xff)
    M |= MMO::MMO3_WCHAR;
  if (T.Left)
    M |= MMO::MMO3_LEFT;
  if (T.Mid)
    M += MMO::MMO3_MIDDLE;
  if (T.Right)
    M |= MMO::MMO3_RIGHT;

  MMO::Octa X;
  if (T.Sym) {
    const SymNode &Sym = *T.Sym;
    X = Sym.Equiv;
    if (Sym.IsReg) {
      M |= MMO::MMO3_REGQUAL_BITS;
    } else {
      // Encode the length of Equiv
      if (MMO::DATA_SEGMENT_BEGIN <= X && X < MMO::DATA_SEGMENT_END) {
        X -= MMO::DATA_SEGMENT_BEGIN;
        M += MMO::MMO3_DATA;
      }

      M += (64 + 7 - llvm::countl_zero(X)) / 8;
    }
  }

  OS << M;
  if (T.Left)
    outStabImpl(*T.Left, OS);
  if (M & MMO::MMO3_SYMBITS) {
    // Visit T and traverse T->Mid
    if (M & MMO::MMO3_WCHAR)
      OS.write(T.Ch >> 8);
    OS.write(T.Ch);
    M &= MMO::MMO3_TYPEBITS;
    if (T.Sym) {
      const SymNode &Sym = *T.Sym;
      if (M == MMO::MMO3_REGQUAL_BITS)
        M = 1;
      if (M > MMO::MMO3_DATA)
        M -= MMO::MMO3_DATA;

      for (int I = M - 1; I >= 0; --I)
        OS.write(X >> (I * 8));

      encodeUBEB128(Sym.Serial, OS);
    }
  }
  if (T.Mid)
    outStabImpl(*T.Mid, OS);
  if (T.Right)
    outStabImpl(*T.Right, OS);
}

class Trie {
public:
  Trie() {
    Root = new (Alloc) TrieNode(':');
    Root->Mid = new (Alloc) TrieNode('^');

    // build initial trie to be compatible with mmixal
    static constexpr StringTable SpecialName(
        "\0rB\0rD\0rE\0rH\0rJ\0rM\0rR\0rBB\0rC\0rN\0rO\0rS\0rI\0rT\0rTT\0rK\0rQ"
        "\0"
        "rU\0rV\0rG\0rL\0rA\0rF\0rP\0rW\0rX\0rY\0rZ\0rWW\0rXX\0rYY\0rZZ\0ROUND_"
        "CURRENT\0ROUND_OFF\0ROUND_UP\0ROUND_DOWN\0ROUND_NEAR\0Inf\0Data_"
        "Segment\0Pool_Segment\0Stack_Segment\0D_BIT\0V_BIT\0W_BIT\0I_BIT\0O_"
        "BIT\0U_BIT\0Z_BIT\0X_BIT\0D_Handler\0V_Handler\0W_Handler\0I_"
        "Handler\0O_"
        "Handler\0U_Handler\0Z_Handler\0X_"
        "Handler\0StdIn\0StdOut\0StdErr\0TextRead\0TextWrite\0BinaryRead\0Binar"
        "yW"
        "rite\0BinaryReadWrite\0Halt\0Fopen\0Fclose\0Fread\0Fgets\0Fgetws\0Fwri"
        "te"
        "\0Fputs\0Fputws\0Fseek\0Ftell\0Main\0");
    for (auto Name : SpecialName)
      search(Name);
  }

  TrieNode &search(StringRef Name) { return search(Root, Name); }
  void outStab(raw_ostream &OS) {
    Root = pruneNode(std::move(Root));
    uint64_t BeforeCnt = OS.tell();
    outStabImpl(*Root, OS);
    uint64_t AfterCnt = OS.tell();
    OS.write_zeros(offsetToAlignment(AfterCnt - BeforeCnt, Align(4)));
  }

private:
  TrieNode &search(TrieNode *&T, StringRef Name) {
    // get code points.
    SmallVector<uint16_t, 0> NameEncoding = getNameEncoding(Name);
    TrieNode *TT = T;
    for (uint16_t C : NameEncoding)
      TT = &searchNode(TT->Mid, C, Alloc);
    return *TT;
  }

private:
  // in vanilla mmixal, symbol table is implemented by memory pool,
  // let's mimic it.
  BumpPtrAllocator Alloc;
  TrieNode *Root;
};
} // namespace

void MMOObjectFile::writeSymbolTable(ArrayRef<MMOSymbol> Symbols,
                                     raw_ostream &OS) {
  Trie T;
  std::vector<MMOSymbol> Syms = Symbols;
  llvm::sort(Syms, [](const MMOSymbol &LHS, const MMOSymbol &RHS) {
    return LHS.Serial < RHS.Serial;
  });
  for (const auto &Sym : Syms) {
    TrieNode &TN = T.search(Sym.Name);
    TN.Sym = SymNode(Sym);
  }
  T.outStab(OS);
}

static std::vector<MMOSymbol> parseStab(DataExtractor Data,
                                        DataExtractor::Cursor &Cur);

Error MMOObjectFile::parseContent(DataExtractor Data,
                                  DataExtractor::Cursor &Cur) {
  bool ShouldContinue = true;
  while (ShouldContinue) {
    ArrayRef Buf = arrayRefFromStringRef(Data.getBytes(Cur, 4));

    if (Buf[0] == MMO::MM) {
      const uint8_t Y = Buf[2];
      const uint8_t Z = Buf[3];
      const uint16_t YZ = read16be(Buf.data() + 2);
      const uint32_t LOpTetra = read32be(Buf.data());

      uint8_t LOpc = Buf[1];
      switch (LOpc) {
      case MMO::LOP_QUOTE: {
        if (YZ != 1) {
          if (Error Err =
                  genErrFrag(LOpTetra, "YZ field of lop_quote should be 1"))
            return Err;
        }
        Frags.emplace_back(std::make_unique<Quote>(Data.getU32(Cur)));
        break;
      }
      case MMO::LOP_LOC:
      case MMO::LOP_FIXO: {
        uint64_t HighByte = Y;
        uint8_t Cnt = Z;
        if (Cnt != 1 && Cnt != 2) {
          return make_error<StringError>(
              "Z field should be 1 or 2 in lop_loc/lop_fixo",
              object_error::parse_failed);
        }
        uint64_t Offset = Cnt == 1 ? Data.getU32(Cur) : Data.getU64(Cur);
        uint64_t Address = (HighByte << 56) | Offset;
        if (LOpc == MMO::LOP_LOC)
          Frags.emplace_back(std::make_unique<Loc>(Address));
        else
          Frags.emplace_back(std::make_unique<Fixo>(Address));
        break;
      }
      case MMO::LOP_SKIP:
      case MMO::LOP_FIXR: {
        uint16_t Delta = read16be(Buf.data() + 2);
        if (LOpc == MMO::LOP_SKIP)
          Frags.emplace_back(std::make_unique<Skip>(Delta));
        else
          Frags.emplace_back(std::make_unique<Fixr>(Delta));
        break;
      }
      case MMO::LOP_FIXRX: {
        if (Z != 16 && Z != 24) {
          if (Error Err = genErrFrag(
                  LOpTetra, "YZ field of lop_fixrx should be 16 or 24"))
            return Err;
        }
        const bool FixJmp = Z == 24;
        uint32_t DeltaU = Data.getU32(Cur);
        // NOTE: mmixal.pdf defines the leading byte should be 0 or 1,
        // but mmotype.pdf only checks whether it equals to zero.
        uint8_t LeadingByte = bool(DeltaU >> 24);
        DeltaU &= 0xffffff;
        auto Mask = maskLeadingOnes<uint32_t>(LeadingByte * (FixJmp ? 8 : 16));
        int32_t Delta = DeltaU | Mask;
        Frags.emplace_back(std::make_unique<Fixrx>(Delta, FixJmp));
        break;
      }
      case MMO::LOP_FILE: {
        uint8_t Number = Y;
        size_t Len = Z * 4;
        StringRef Name = Data.getBytes(Cur, Len);
        while (Name.ends_with('\0'))
          Name = Name.drop_back();
        Frags.emplace_back(std::make_unique<File>(Number, Name));
        break;
      }
      case MMO::LOP_LINE: {
        uint16_t Number = YZ;
        Frags.emplace_back(std::make_unique<Line>(Number));
        break;
      }
      case MMO::LOP_SPEC:
        Frags.emplace_back(std::make_unique<Spec>(YZ));
        break;

      case MMO::LOP_PRE:
        if (Error Err = genErrFrag(LOpTetra, "Can't have another preamble"))
          return Err;
        break;

      case MMO::LOP_POST: {
        uint8_t Cnt = 0x100 - Z;
        ShouldContinue = false;
        for (int I = 0; I != Cnt; ++I)
          Post.push_back(Data.getU64(Cur));
        break;
      }

      case MMO::LOP_STAB:
        if (Error Err =
                genErrFrag(LOpTetra, "Symbol table must follow postamble"))
          return Err;
        break;
      case MMO::LOP_END:
        if (Error Err =
                genErrFrag(LOpTetra, "Symbol table can't end before it begins"))
          return Err;
        break;
      default:
        if (Error Err = genErrFrag(LOpTetra, "Unknown lopcode"))
          return Err;
        break;
      }
      if (LOpc == MMO::LOP_STAB)
        break;
    } else {
      // normal binary data
      uint64_t Begin = Cur.tell() - 4;
      while (Data.getU8(Cur) != MMO::MM)
        Data.skip(Cur, 3);
      uint64_t End = Cur.tell() - 1;
      Cur.seek(End);
      Frags.emplace_back(std::make_unique<BinFrag>(
          getBytes().take_front(End).drop_front(Begin)));
    }
  }
  if (!Cur)
    return Cur.takeError();
  return Error::success();
}

void MMOObjectFile::parsePreamble(DataExtractor Data,
                                  DataExtractor::Cursor &Cur) {
  Data.skip(Cur, 2);
  Pre.Version = Data.getU8(Cur);
  uint8_t Cnt = Data.getU8(Cur);
  if (Cnt >= 1)
    Pre.CreationTime = sys::toUtcTime(Data.getU32(Cur));
  if (Cnt > 1)
    Pre.AdditionalData =
        arrayRefFromStringRef(Data.getBytes(Cur, 4 * (Cnt - 1)));
}

void MMOObjectFile::Frag::anchor() {}

MMOObjectFile::MMOObjectFile(MemoryBufferRef Buffer, Error &Err,
                             bool GenerateErrFrag)
    : ObjectFile(Binary::ID_MMO, Buffer), GenerateErrFrag(GenerateErrFrag) {
  ErrorAsOutParameter ErrAsOutParam(Err);
  if (!getData().starts_with("\x98\x09")) {
    Err = make_error<StringError>("invalid magic number",
                                  object_error::parse_failed);
    return;
  }

  DataExtractor Data(getData(), /*IsLittleEndian=*/false);
  DataExtractor::Cursor Cur(0);
  parsePreamble(Data, Cur);

  Error ContentErr = parseContent(Data, Cur);
  Error CurErr = Cur.takeError();
  if ((Err = joinErrors(std::move(ContentErr), std::move(CurErr))))
    return;

  Data.skip(Cur, 4);
  Symbols = parseStab(Data, Cur);
  if (Error StabErr = Cur.takeError())
    Err = joinErrors(std::move(Err), std::move(StabErr));
}

Error MMOObjectFile::genErrFrag(uint32_t Tetra, const Twine &Msg) {
  if (GenerateErrFrag) {
    Frags.emplace_back(std::make_unique<ErrFrag>(Tetra, Msg));
    return Error::success();
  }
  return make_error<StringError>(Msg, object_error::parse_failed);
}

namespace {
class StabParser {
public:
  StabParser(DataExtractor Data, DataExtractor::Cursor &Cur)
      : Data(Data), Cur(Cur) {}

  std::vector<MMOSymbol> getSymbols() {
    parse();
    llvm::sort(Symbols, [](const MMOSymbol &LHS, const MMOSymbol &RHS) {
      return LHS.Serial < RHS.Serial;
    });
    return Symbols;
  }

private:
  void parse() {
    uint8_t M = Data.getU8(Cur);
    if (M & MMO::MMO3_LEFT)
      parse();
    if (M & MMO::MMO3_SYMBITS) {
      // Read the character
      if (M & MMO::MMO3_WCHAR)
        CurStr.push_back(Data.getU16(Cur));
      else
        CurStr.push_back(Data.getU8(Cur));

      // Print the current symbol with its equivalent and serial number
      if (M & MMO::MMO3_TYPEBITS) {
        MMOSymbol Sym;
        uint8_t J = M & MMO::MMO3_TYPEBITS;
        if (J == MMO::MMO3_REGQUAL_BITS) {
          J = 1;
          Sym.IsReg = true;
        } else if (J > MMO::MMO3_DATA) {
          J -= 8;
          Sym.Equiv = MMO::DATA_SEGMENT_BEGIN;
        }
        Sym.Equiv += readOcta(J);
        Sym.Serial = decodeUBEB128();
        Sym.Name = getCurSymName();
        Sym.Offset = Cur.tell();
        Symbols.push_back(std::move(Sym));
      }

      if (M & MMO::MMO3_MIDDLE)
        parse();
      CurStr.pop_back();
    }
    if (M & MMO::MMO3_RIGHT)
      parse();
  }

  MMO::Octa readOcta(size_t Cnt) {
    MMO::Octa Val = 0;
    for (size_t I = 0; I != Cnt; ++I)
      Val = (Val << 8) | Data.getU8(Cur);
    return Val;
  }

  std::string getCurSymName() const {
    std::string Name;
    Name.reserve(CurStr.size() * 4);
    SmallVector<uint16_t, 2> WCBuf;
    for (auto V : CurStr) {
      if (uint8_t *C = std::get_if<uint8_t>(&V)) {
        Name.push_back(*C);
      } else {
        uint16_t WC = std::get<uint16_t>(V);
        WCBuf.push_back(WC);
        // continue if it is a surrogate pair
        if (0xd800 <= WC && WC <= 0xdfff && WCBuf.size() == 1)
          continue;

        std::string Out;
        bool Success = convertUTF16ToUTF8String(WCBuf, Out);
        if (Success)
          Name.append(std::move(Out));
        else
          Name.append("?");
        WCBuf.clear();
      }
    }

    // by default mmo symbols are mangled with prefix ':',
    // drop it to follow mmotype.
    if (!Name.empty() && Name[0] == ':')
      return Name.erase(0, 1);
    return Name;
  }

  uint32_t decodeUBEB128() {
    uint64_t V = 0;
    uint8_t C = Data.getU8(Cur);
    while (C < 0x80) {
      V = (V << 7) | C;
      C = Data.getU8(Cur);
    }
    V = ((V << 7) | C) ^ 0x80;
    return V;
  }

private:
  DataExtractor Data;
  DataExtractor::Cursor &Cur;
  std::vector<std::variant<UTF8, UTF16>> CurStr;
  std::vector<MMOSymbol> Symbols;
};
} // namespace

std::vector<MMOSymbol> parseStab(DataExtractor Data,
                                 DataExtractor::Cursor &Cur) {
  StabParser Parser(Data, Cur);
  return Parser.getSymbols();
}

Expected<SubtargetFeatures> MMOObjectFile::getFeatures() const {
  return SubtargetFeatures();
}

static const MMOSymbol *getMMOSym(DataRefImpl Symb) {
  return reinterpret_cast<const MMOSymbol *>(Symb.p);
}

StringRef MMOObjectFile::getFileFormatName() const { return "MMO"; }

Expected<StringRef> MMOObjectFile::getSymbolName(DataRefImpl Symb) const {
  const MMOSymbol &Sym = *getMMOSym(Symb);
  return Sym.Name;
}
Expected<uint64_t> MMOObjectFile::getSymbolAddress(DataRefImpl Symb) const {
  const MMOSymbol &Sym = *getMMOSym(Symb);
  return Sym.Equiv;
}
uint64_t MMOObjectFile::getSymbolValueImpl(DataRefImpl Symb) const { return 0; }
uint32_t MMOObjectFile::getSymbolAlignment(DataRefImpl Symb) const { return 8; }
uint64_t MMOObjectFile::getCommonSymbolSizeImpl(DataRefImpl Symb) const {
  return 8;
}
Expected<SymbolRef::Type> MMOObjectFile::getSymbolType(DataRefImpl Symb) const {
  const MMOSymbol &Sym = *getMMOSym(Symb);
  if (Sym.IsReg)
    return SymbolRef::ST_Other;
  if (MMO::DATA_SEGMENT_BEGIN <= Sym.Equiv && Sym.Equiv < MMO::DATA_SEGMENT_END)
    return SymbolRef::ST_Data;
  return SymbolRef::ST_Function;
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
void MMOObjectFile::moveSymbolNext(DataRefImpl &Symb) const {
  const auto *Sym = getMMOSym(Symb);
  Symb.p = reinterpret_cast<uintptr_t>(Sym + 1);
}
Expected<uint32_t> MMOObjectFile::getSymbolFlags(DataRefImpl Symb) const {
  return 0;
}
basic_symbol_iterator MMOObjectFile::symbol_begin() const {
  DataRefImpl Sym;
  Sym.p = reinterpret_cast<uintptr_t>(Symbols.data());
  return basic_symbol_iterator(SymbolRef(Sym, this));
}
basic_symbol_iterator MMOObjectFile::symbol_end() const {
  DataRefImpl Sym;
  Sym.p = reinterpret_cast<uintptr_t>(Symbols.data() + Symbols.size());
  return basic_symbol_iterator(SymbolRef(Sym, this));
}
