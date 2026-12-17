// ExportFunctions.java: writes one line per function to the given path:
// entry<TAB>size<TAB>name<TAB>string1|string2|... (strings it references,
// directly or through one pointer). Run headless: -postScript
// ExportFunctions.java <output path>
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.data.StringDataInstance;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.Reference;
import java.io.PrintWriter;
import java.util.LinkedHashSet;

public class ExportFunctions extends GhidraScript {
    // The string at an address (a defined string), or null.
    private String stringAt(Address address) {
        Data data = getDataAt(address);
        if (data == null || !data.hasStringValue())
            return null;
        String value = StringDataInstance.getStringDataInstance(data).getStringValue();
        return value == null ? null : value.replace('\t', ' ').replace('\n', ' ').replace('|', '/');
    }

    @Override
    protected void run() throws Exception {
        String path = getScriptArgs()[0];
        Listing listing = currentProgram.getListing();
        int count = 0;
        try (PrintWriter out = new PrintWriter(path)) {
            for (Function function : listing.getFunctions(true)) {
                LinkedHashSet<String> strings = new LinkedHashSet<>();
                for (Instruction instruction : listing.getInstructions(function.getBody(), true)) {
                    for (Reference reference : instruction.getReferencesFrom()) {
                        Address to = reference.getToAddress();
                        String s = stringAt(to);
                        if (s == null) {
                            Data data = getDataAt(to);
                            if (data != null && data.isPointer() && data.getValue() instanceof Address)
                                s = stringAt((Address) data.getValue());
                        }
                        if (s != null && s.length() >= 4)
                            strings.add(s.length() > 120 ? s.substring(0, 120) : s);
                    }
                }
                out.println(function.getEntryPoint() + "\t" + function.getBody().getNumAddresses() + "\t" + function.getName() + "\t"
                    + String.join("|", strings));
                count++;
            }
        }
        println("ExportFunctions: " + count + " functions");
    }
}
