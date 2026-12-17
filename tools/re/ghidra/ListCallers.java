// Lists the callers of each function at the given hex addresses.
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;

public class ListCallers extends GhidraScript {
    @Override
    public void run() throws Exception {
        for (String a : getScriptArgs()) {
            Function f = getFunctionAt(toAddr(a));
            for (Function c : f.getCallingFunctions(monitor))
                println("CALLER " + a + " <- " + c.getName() + " size " + c.getBody().getNumAddresses());
        }
    }
}
