# MMIX ASM Parser

The official assembler language is MMIX assembly language, the official
implementation can be found in [mmixal.pdf](https://mmix.cs.hm.edu/doc/mmixal.pdf).
GNU Binutils also provide a MMIXAL implementaiton, but it is slightly diffent from
the official one.

Due to limitaitons of LLVM MC framework, MMIX backend provide two variant `AsmParser`
for MMIX.

- MMIXAsmParser
- MMIXALParser

## MMIXAsmParser - LLVM MC style ASM parser

Due to limitations of LLVM MC, several features are not supported:

1. `PREFIX` directive is not supported, `MCContext` doesn't provide
    method to "mangling" symbol name.
1. `IS` is not supported, use variable assignment instead, because
    label has always been emitted before `IS` directive is parsed.

## MMIXALParser - Knuth's MMIXAL style ASM parser

As a compensation, MMIX backend in LLVM provide a MMIXAL style
assembler in `MMIXALParser.cpp`. It strives to be compatible with
official MMIXAL, but still has limitations:

1. Immediate can't convert to register implicitly, because it reuses
   TableGened asm matcher.
