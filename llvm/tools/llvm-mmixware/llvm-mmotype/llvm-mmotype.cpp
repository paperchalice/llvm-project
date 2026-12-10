//===-- llvm-mmotype.cpp - List MMO file in human-readable form -----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/ADT/StringExtras.h"
#include "llvm/BinaryFormat/MMO.h"
#include "llvm/Object/MMO.h"
#include "llvm/Option/Arg.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Option/Option.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/Driver.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/FormatAdapters.h"
#include "llvm/Support/FormatVariadic.h"
#include "llvm/Support/WithColor.h"

#include <cstdlib>

using namespace llvm;
using namespace opt;
using object::MMOObjectFile;

namespace {

enum ID {
  OPT_INVALID = 0, // This is not an option ID.
#define OPTION(...) LLVM_MAKE_OPT_ID(__VA_ARGS__),
#include "Opts.inc"
#undef OPTION
};

#define OPTTABLE_CODE
#include "Opts.inc"

class MMOTypeOptTable : public OptTable {
public:
  MMOTypeOptTable() : OptTable(optionTables(), /*IgnoreCase=*/false) {}
};

class MMOType {

public:
  MMOType(MMOObjectFile &Obj, bool Listing, bool Verbose)
      : Obj(Obj), Listing(Listing), Verbose(Verbose) {
    Iter = Obj.getData().bytes_begin();
  }

  int run() {
    listPreamble();
    listContent();
    listPostamble();
    listSymbolTable();

    if (!toStringRef(ArrayRef<uint8_t>(Iter, 4)).starts_with("\x98\x0c")) {
      warning() << "The symbol table isn't followed by lop_end!\n";
    } else {
      size_t StabLen = (size_t)support::endian::read16be(Iter + 2) * 4;
      if (Iter - StabLen != StabBegin) {
        warning() << formatv("YZ field at lop_end should have been {0}!\n",
                             (Iter - StabBegin) / 4);
      } else {
        outCurTet();
        vbs() << "Symbol table ends at tetra " << getCurTetCnt() << ".\n";
        if (Iter != Obj.getBytes().end())
          warning() << "Extra bytes follow the lop_end!";
      }
    }
    return 0;
  }

private:
  void listPreamble() {
    MMOObjectFile::Preamble Pre = Obj.getPreamble();
    outCurTet();
    if (Pre.Version != 1) {
      warning() << formatv(
          "I'm reading this file as version 1, not version {0}!\n",
          Pre.Version);
    }
    if (Pre.CreationTime) {
      outCurTet();
      // TODO: Use C++ 20 to print time.
      std::time_t CreationTime = sys::toTimeT(*Pre.CreationTime);
      lsts() << "File was created "
             << std::asctime(std::localtime(&CreationTime));
    }
    if (Pre.AdditionalData) {
      size_t TetCnt = Pre.AdditionalData->size() / 4;
      for (size_t I = 0; I != TetCnt; ++I) {
        uint32_t Tet = outCurTet();
        lsts() << formatv("Preamble data {0:x-8}\n", Tet);
      }
    }
  }

  void listContent() {
    for (const auto *Frag : Obj.getFrags()) {
      if (IsSpec) {
        IsSpec = isa<MMOObjectFile::BinFrag>(Frag) ||
                 isa<MMOObjectFile::Quote>(Frag);
      }
      if (auto *B = dyn_cast<MMOObjectFile::BinFrag>(Frag)) {
        Iter = B->Data.begin();
        auto End = B->Data.end();
        while (Iter != End) {
          uint32_t Tet = outCurTet();
          outTetraItem(Tet);
          ++CurLine;
          CurLoc += 4;
          // ensure 4 byte alignment
          CurLoc = alignDown(CurLoc, 4);
        }
        continue;
      } else if (isa<MMOObjectFile::Quote>(Frag)) {
        outCurTet();
        outTetraItem(outCurTet());
      } else if (auto *LOp = dyn_cast<MMOObjectFile::Loc>(Frag)) {
        CurLoc = LOp->Address;
        uint8_t TetCnt = Iter[3];
        for (int I = 0; I != TetCnt + 1; ++I)
          outCurTet();
      } else if (auto *LOp = dyn_cast<MMOObjectFile::Skip>(Frag)) {
        outCurTet();
        CurLoc += LOp->Delta;
      } else if (auto *LOp = dyn_cast<MMOObjectFile::Fixo>(Frag)) {
        uint8_t Z = Iter[3];
        outCurTet();
        outCurTet();
        if (Z == 2)
          outCurTet();
        lsts() << formatv("{0:x-16}: {1:x-16}\n", LOp->Address, CurLoc);
      } else if (auto *LOp = dyn_cast<MMOObjectFile::Fixr>(Frag)) {
        outCurTet();
        lsts() << formatv("{0:x-16}: {1:x-8}\n", CurLoc - LOp->Delta * 4,
                          LOp->Delta);
      } else if (auto *LOp = dyn_cast<MMOObjectFile::Fixrx>(Frag)) {
        outCurTet();
        const uint32_t Tet = outCurTet();
        lsts() << formatv("{0:x-16}: {1:x-8}\n", CurLoc - LOp->Delta * 4, Tet);
      } else if (auto *LOp = dyn_cast<MMOObjectFile::File>(Frag)) {
        uint8_t TetCnt = Iter[3];
        for (int I = 0; I != TetCnt + 1; ++I)
          outCurTet();
        CurFile = LOp->Number;
        Files[CurFile] = LOp->Name;
        CurLine = 0;
      } else if (auto *LOp = dyn_cast<MMOObjectFile::Line>(Frag)) {
        outCurTet();
        CurLine = LOp->Number;
        continue;
      } else if (auto *LOp = dyn_cast<MMOObjectFile::Spec>(Frag)) {
        outCurTet();
        IsSpec = true;
        lsts() << formatv("Special data {0} at loc {1:x-16}", LOp->Type,
                          CurLoc);
        if (!CurLine) {
          lsts() << '\n';
        } else if (CurFile == ListedFile) {
          lsts() << formatv(" (line {0})\n", CurLine);
        } else {
          lsts() << formatv(" (\"{0}\", line {1})\n", Files[CurFile], CurLine);
          ListedFile = CurFile;
        }
      }
    }
  }

  void listFileInfo() {
    if (!CurLine || IsSpec || Hi_32(CurLoc) & 0xe000'0000) {
      lsts() << '\n';
    } else if (CurFile == ListedFile) {
      lsts() << formatv(" (line {0})\n", CurLine);
    } else {
      lsts() << formatv(" (\"{0}\", line {1})\n", Files[CurFile], CurLine);
      ListedFile = CurFile;
    }
  }

  void outTetraItem(uint32_t Tet) {
    if (IsSpec)
      lsts() << formatv("{0}{1:x-8}", fmt_repeat(' ', 19), Tet);
    else
      lsts() << formatv("{0:x-16}: {1:x-8}", CurLoc, Tet);

    listFileInfo();
  }

  void listPostamble() {
    outCurTet();
    ArrayRef<uint64_t> Post = Obj.getPostamble();
    uint8_t StartIdx = 0x100 - Post.size();
    for (auto [Idx, G] : llvm::enumerate(Post)) {
      outCurTet();
      outCurTet();
      lsts() << formatv("g{0:3}: {1:x-16}\n", StartIdx + Idx, G);
    }
  }

  void listSymbolTable() {
    using object::MMOSymbol;
    outCurTet();
    StabBegin = Iter;
    outs() << "Symbol table (beginning at tetra "
           << (Iter - getData().begin()) / 4 << "):\n";
    std::vector<MMOSymbol> Symbols = Obj.getSymbols();
    // sort them by offset descend so it can use pop_back
    llvm::sort(Symbols, [](const MMOSymbol &LHS, const MMOSymbol &RHS) {
      return LHS.Offset > RHS.Offset;
    });
    while (!Symbols.empty()) {
      const MMOSymbol &CurSym = Symbols.back();
      if (CurSym.Offset < (size_t)(Iter - getData().begin())) {
        std::string EquivStr;
        EquivStr.reserve(18); // '#' + len of 64-bit hex + '\0'
        if (CurSym.IsReg) {
          EquivStr = formatv("${0:3}", CurSym.Equiv);
        } else {
          // format as same as mmixware mmotype
          EquivStr += '#';
          uint32_t Width = (64 + llvm::countl_zero(CurSym.Equiv)) / 4;
          if (Width % 2)
            EquivStr += '0';
          EquivStr += formatv("{0:x-}", CurSym.Equiv);
        }

        outs() << formatv("    {0} = {1} ({2})\n", CurSym.Name, EquivStr,
                          CurSym.Serial);

        Symbols.pop_back();
      } else {
        outCurTet();
      }
    }
  }

  uint32_t outCurTet() {
    uint32_t Tet = support::endian::read32be(Iter);
    vbs() << formatv("  {0:x-8}\n", Tet);
    Iter += 4;
    return Tet;
  }

  size_t getCurTetCnt() const { return getIterOffset() / 4; }

  raw_ostream &lsts() const { return Listing ? outs() : nulls(); }
  raw_ostream &vbs() const { return Verbose ? outs() : nulls(); }

  size_t getIterOffset() const { return Iter - Obj.getData().bytes_begin(); }

  raw_ostream &warning() { return WithColor::warning(errs()); }
  raw_ostream &error() {
    return WithColor::error(errs())
           << "Error in tetra " << getCurTetCnt() << ": ";
  }

  ArrayRef<uint8_t> getData() const {
    return arrayRefFromStringRef(Obj.getData());
  }

private:
  MMOObjectFile &Obj;
  const uint8_t *Iter;
  const uint8_t *StabBegin = nullptr;
  bool Listing, Verbose;
  int CurFile = -2;
  int ListedFile = -1;
  uint16_t CurLine = 0;
  uint64_t CurLoc = 0;
  bool IsSpec = false;
  DenseMap<int, StringRef> Files;
};
} // namespace

using namespace llvm;

static int listMMO(StringRef FileName, bool Listing, bool Verbose) {
  using namespace object;

  ErrorOr<std::unique_ptr<MemoryBuffer>> BufferOrErr =
      MemoryBuffer::getFileOrSTDIN(FileName);
  if (BufferOrErr.getError()) {
    WithColor::error(errs()) << "Can't open file " << FileName << "!\n";
    return -1;
  }

  MemoryBuffer &MemBuf = **BufferOrErr;
  if (identify_magic(MemBuf.getBuffer()) != file_magic::mmo) {
    WithColor::error(errs())
        << "Input is not an MMO file (first two bytes are wrong)!\n";
    return -5;
  }

  Error Err = Error::success();
  (bool)Err;
  MMOObjectFile Obj(MemBuf, Err, /*GenerateErrFrag=*/true);
  (bool)Err;
  MMOType TheMMOType(Obj, Listing, Verbose);
  return TheMMOType.run();
}

int llvm_mmotype_main(int Argc, char *Argv[], const llvm::ToolContext &) {
  MMOTypeOptTable TheOptTable;
  unsigned MissingArgIndex, MissingArgCount;
  ArrayRef<const char *> ArgsArr = ArrayRef(Argv + 1, Argc - 1);
  InputArgList InputArgs =
      TheOptTable.ParseArgs(ArgsArr, MissingArgIndex, MissingArgCount);

  bool Listing = !InputArgs.hasArg(OPT_StabOnly);
  bool Verbose = InputArgs.hasArg(OPT_Verbose);

  if (!InputArgs.hasArg(OPT_INPUT)) {
    std::string Usage = Argv[0] + std::string(" [-s] [-v] mmofile");
    TheOptTable.printHelp(errs(), Usage.c_str(), Argv[0]);
    return -1;
  }

  std::string InputFile =
      InputArgs.getLastArg(OPT_INPUT)->getAsString(InputArgs);
  return listMMO(InputFile, Listing, Verbose);
}
