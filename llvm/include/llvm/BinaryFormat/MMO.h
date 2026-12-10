//===-- llvm/BinaryFormat/MMO.h -------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file defines manifest constants for the MMIX object file format.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_BINARYFORMAT_MMO_H
#define LLVM_BINARYFORMAT_MMO_H

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/BitmaskEnum.h"
#include "llvm/Support/Chrono.h"
#include "llvm/Support/Compiler.h"

#include <cstdint>

namespace llvm::MMO {

constexpr unsigned char MM = 0x98;

enum LoaderOpcode : unsigned char {
  LOP_QUOTE = 0x0,
  LOP_LOC = 0x1,
  LOP_SKIP = 0x2,
  LOP_FIXO = 0x3,
  LOP_FIXR = 0x4,
  LOP_FIXRX = 0x5,
  LOP_FILE = 0x6,
  LOP_LINE = 0x7,
  LOP_SPEC = 0x8,
  LOP_PRE = 0x9,
  LOP_POST = 0xa,
  LOP_STAB = 0xb,
  LOP_END = 0xc,
};

enum MainCtrlFlags : unsigned char {
  MMO3_WCHAR = 0x80,
  MMO3_LEFT = 0x40,
  MMO3_MIDDLE = 0x20,
  MMO3_SYMBITS = 0x2f,
  MMO3_DATA = 0x08,
  MMO3_TYPEBITS = 0x0f,
  MMO3_REGQUAL_BITS = 0x0f,
  MMO3_RIGHT = 0x10,
};

constexpr std::uint64_t DATA_SEGMENT_BEGIN = 0x2000'0000'0000'0000;
constexpr std::uint64_t DATA_SEGMENT_SIZE = 0x1'0000'0000'0000;
constexpr std::uint64_t DATA_SEGMENT_END =
    DATA_SEGMENT_BEGIN + DATA_SEGMENT_SIZE;

using Byte = std::uint8_t;
using Wyde = std::uint16_t;
using Tetra = std::uint32_t;
using Octa = std::uint64_t;

using Timestamp = sys::UtcTime<std::chrono::seconds>;

} // namespace llvm::MMO

#endif // LLVM_BINARYFORMAT_MMO_H
