// Prints the disassembly of the functions at the given hex addresses.
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;

public class Disassemble extends GhidraScript {
    @Override
    public void run() throws Exception {
        for (String a : getScriptArgs()) {
            Function f = getFunctionContaining(toAddr(a));
            println("==== " + f.getName());
            for (Instruction ins : currentProgram.getListing().getInstructions(f.getBody(), true))
                println(ins.getAddress() + "  " + ins);
        }
    }
}
