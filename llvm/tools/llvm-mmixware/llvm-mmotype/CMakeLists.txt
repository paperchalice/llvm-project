set(LLVM_LINK_COMPONENTS BinaryFormat Object Option Support)

set(LLVM_TARGET_DEFINITIONS Opts.td)
llvm_tablegen(Opts.inc -gen-opt-parser-defs)
add_public_tablegen_target(MMOTypeTableGen)

add_llvm_tool(llvm-mmotype llvm-mmotype.cpp DEPENDS MMOTypeTableGen
              GENERATE_DRIVER)

if(LLVM_INSTALL_BINUTILS_SYMLINKS)
  add_llvm_tool_symlink(mmotype llvm-mmotype)
endif()
