// ApplyTypes.java: the type database's data array elements (private/re/types.json, written by
// tools/re/type_db.py fields) as Ghidra structures in the /h3/game_state category: one structure per
// data array, its element size, each field the native replacements use at its offset (byte, word,
// dword, float or qword; unknown bytes stay undefined). Existing structures of the same name are
// replaced. Run headless: -postScript ApplyTypes.java <path to types.json>
import com.google.gson.JsonArray;
import com.google.gson.JsonElement;
import com.google.gson.JsonObject;
import com.google.gson.JsonParser;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.data.ByteDataType;
import ghidra.program.model.data.CategoryPath;
import ghidra.program.model.data.DataType;
import ghidra.program.model.data.DataTypeConflictHandler;
import ghidra.program.model.data.DataTypeManager;
import ghidra.program.model.data.DWordDataType;
import ghidra.program.model.data.FloatDataType;
import ghidra.program.model.data.QWordDataType;
import ghidra.program.model.data.StructureDataType;
import ghidra.program.model.data.WordDataType;
import java.io.FileReader;

public class ApplyTypes extends GhidraScript {
    @Override
    protected void run() throws Exception {
        String path = getScriptArgs().length > 0 ? getScriptArgs()[0] : askFile("types.json", "Apply").getPath();
        DataTypeManager manager = currentProgram.getDataTypeManager();
        CategoryPath category = new CategoryPath("/h3/game_state");
        int structures = 0, fields = 0, skipped = 0;
        JsonArray arrays;
        try (FileReader reader = new FileReader(path)) {
            arrays = JsonParser.parseReader(reader).getAsJsonArray();
        }
        int transaction = currentProgram.startTransaction("ApplyTypes");
        try {
            for (JsonElement element : arrays) {
                JsonObject array = element.getAsJsonObject();
                String name = array.get("name").getAsString();
                int size = array.get("size").getAsInt();
                StructureDataType structure = new StructureDataType(category, name, size, manager);
                structure.setDescription("TLS slot " + array.get("slot").getAsInt() + " data array element (type_db.py fields)");
                int placedEnd = 0;  // fields come sorted by offset: one inside the last placed is skipped
                for (JsonElement f : array.getAsJsonArray("fields")) {
                    JsonObject field = f.getAsJsonObject();
                    int offset = field.get("offset").getAsInt(), bytes = field.get("bytes").getAsInt();
                    boolean real = field.get("real").getAsBoolean();
                    DataType type = bytes == 1 ? ByteDataType.dataType
                        : bytes == 2 ? WordDataType.dataType
                        : bytes == 8 ? QWordDataType.dataType
                        : real ? FloatDataType.dataType : DWordDataType.dataType;
                    if (offset + bytes > size || offset < placedEnd) {
                        skipped++;
                        continue;
                    }
                    try {
                        structure.replaceAtOffset(offset, type, bytes, String.format("f_%d", offset), null);
                        placedEnd = offset + bytes;
                        fields++;
                    } catch (IllegalArgumentException e) {  // overlaps a wider field already placed
                        skipped++;
                    }
                }
                manager.addDataType(structure, DataTypeConflictHandler.REPLACE_HANDLER);
                structures++;
            }
        } finally {
            currentProgram.endTransaction(transaction, true);
        }
        println("ApplyTypes: " + structures + " structures, " + fields + " fields, " + skipped + " skipped");
    }
}
