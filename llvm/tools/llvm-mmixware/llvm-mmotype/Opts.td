include "llvm/Option/OptParser.td"

def StabOnly : Flag<["-"], "s"> {
  let HelpText = "lists only the symbol table";
}
def Verbose : Flag<["-"], "v"> {
  let HelpText = "lists also the tetrabytes of input";
}
