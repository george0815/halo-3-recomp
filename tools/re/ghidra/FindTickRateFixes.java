// Lists functions that divide the game tick rate by 30 (MCC's 60 fps fixes:
// a call to the ticks-per-second getter, then the /30 multiply 0x88888889),
// with the names of the strings each references (for identification).
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.scalar.Scalar;
import ghidra.program.model.symbol.*;
import ghidra.program.model.address.*;

public class FindTickRateFixes extends GhidraScript {
    @Override
    public void run() throws Exception {
        Address getter = toAddr(getScriptArgs()[0]);
        for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
            boolean calls = false; int divs = 0;
            StringBuilder strs = new StringBuilder();
            for (Instruction ins : currentProgram.getListing().getInstructions(f.getBody(), true)) {
                for (Reference r : ins.getReferencesFrom()) {
                    if (r.getToAddress().equals(getter)) calls = true;
                    Data d = getDataAt(r.getToAddress());
                    if (d != null && d.getValue() instanceof String && strs.length() < 200)
                        strs.append(" \"").append(((String) d.getValue()).replace("\n", " ")).append("\"");
                }
                for (int i = 0; i < ins.getNumOperands(); i++)
                    for (Object o : ins.getOpObjects(i))
                        if (o instanceof Scalar && ((Scalar) o).getUnsignedValue() == 0x88888889L) divs++;
            }
            if (calls && divs > 0)
                println("FIX " + f.getName() + " @ " + f.getEntryPoint() + " divs " + divs + strs);
        }
    }
}
