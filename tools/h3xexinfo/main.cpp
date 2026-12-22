// In short: Looks into the game's program file and prints what we need to translate it.
//
// h3xexinfo: inspect an Xbox 360 XEX and produce the bits of the XenonRecomp
// config that can be found mechanically.
//
//   h3xexinfo <xex> [--imports] [--stubs <out.cpp>] [--dump <out.bin>]
//
// Always prints the image layout and scans code sections for the register
// save/restore helpers, printing ready-to-paste TOML lines. --imports lists
// every kernel/XAM import. --stubs writes weak stub definitions for every
// import so the runtime links before the real implementations exist; imports
// from other title modules (DLLs) get stubs that call into the loaded module.
// --dump writes the decrypted, decompressed image (loaded at the image base)
// for analysis scripts, plus its layout as <out.bin>.json. It's game code:
// keep it in private/.

#include <file.h>
#include <image.h>
#include <xex.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    // A setting XenonRecomp needs (a register save/restore helper's address)
    // and the instruction bytes that find it.
    struct HelperPattern
    {
        const char* key;
        std::vector<uint8_t> bytes;
    };

    // Byte patterns from XenonRecomp's README.
    const HelperPattern kHelperPatterns[] =
    {
        { "restgprlr_14_address", { 0xE9, 0xC1, 0xFF, 0x68 } },
        { "savegprlr_14_address", { 0xF9, 0xC1, 0xFF, 0x68 } },
        { "restfpr_14_address",   { 0xC9, 0xCC, 0xFF, 0x70 } },
        { "savefpr_14_address",   { 0xD9, 0xCC, 0xFF, 0x70 } },
        { "restvmx_14_address",   { 0x39, 0x60, 0xFE, 0xE0, 0x7D, 0xCB, 0x60, 0xCE } },
        { "savevmx_14_address",   { 0x39, 0x60, 0xFE, 0xE0, 0x7D, 0xCB, 0x61, 0xCE } },
        { "restvmx_64_address",   { 0x39, 0x60, 0xFC, 0x00, 0x10, 0x0B, 0x60, 0xCB } },
        { "savevmx_64_address",   { 0x39, 0x60, 0xFC, 0x00, 0x10, 0x0B, 0x61, 0xCB } },
    };

    constexpr std::string_view kImportPrefix = "__imp__";

    // Every 4-byte-aligned address in the code sections where the pattern
    // starts.
    std::vector<size_t> FindPattern(const Image& image, const std::vector<uint8_t>& pattern)
    {
        std::vector<size_t> matches;
        for (const auto& section : image.sections)
        {
            if ((section.flags & SectionFlags_Code) == 0 || section.size < pattern.size())
                continue;

            // PPC instructions are 4-byte aligned.
            for (size_t offset = 0; offset + pattern.size() <= section.size; offset += 4)
            {
                if (memcmp(section.data + offset, pattern.data(), pattern.size()) == 0)
                    matches.push_back(section.base + offset);
            }
        }
        return matches;
    }

    // The image's import thunks (XenonRecomp names them __imp__<name>).
    std::vector<const Symbol*> CollectImports(const Image& image)
    {
        std::vector<const Symbol*> imports;
        for (const auto& symbol : image.symbols)
        {
            if (std::string_view(symbol.name).starts_with(kImportPrefix))
                imports.push_back(&symbol);
        }
        return imports;
    }

    // Thunk address -> library name, for imports from libraries other than
    // the kernel and XAM. XenonUtils names those __imp__<module>_<ordinal>.
    std::map<size_t, std::string> ModuleImportLibraries(const uint8_t* xex)
    {
        std::map<size_t, std::string> libraries;
        auto* header = static_cast<const Xex2ImportHeader*>(getOptHeaderPtr(xex, XEX_HEADER_IMPORT_LIBRARIES));
        if (header == nullptr)
            return libraries;

        // First the names of the modules, one after the other (each filled up to 4 bytes)...
        std::vector<std::string_view> names;
        auto* strings = reinterpret_cast<const char*>(header + 1);
        for (size_t offset = 0; names.size() < header->numImports;)
        {
            names.emplace_back(strings + offset);
            offset += (names.back().size() + 1 + 3) & ~size_t(3);
        }

        // ...then for each of them the functions that the game takes from it
        auto* library = reinterpret_cast<const Xex2ImportLibrary*>(strings + header->sizeOfStringTable);
        for (std::string_view name : names)
        {
            auto* descriptors = reinterpret_cast<const Xex2ImportDescriptor*>(library + 1);
            if (name != "xboxkrnl.exe" && name != "xam.xex")
            {
                for (uint32_t i = 0; i < library->numberOfImports; i++)
                    libraries.emplace(descriptors[i].firstThunk, name);
            }
            library = reinterpret_cast<const Xex2ImportLibrary*>(descriptors + library->numberOfImports);
        }
        return libraries;
    }

    // --stubs: one weak definition per import, so the build links before the
    // runtime implements them (strong definitions in kernel/ win). Imports
    // from the game's own DLLs call into the loaded module instead.
    bool WriteStubs(const std::vector<const Symbol*>& imports, const std::map<size_t, std::string>& moduleImports,
        const char* path)
    {
        std::ofstream out(path);
        if (!out)
            return false;

        out << "// Generated by h3xexinfo. Do not edit; implement imports in H3Recomp/kernel/ instead.\n"
               "// Strong definitions there override these weak fallbacks.\n\n"
               "#include \"ppc_recomp_shared.h\"\n"
               "#include <kernel/imports.h>\n\n";

        for (const Symbol* symbol : imports)
        {
            std::string_view name = std::string_view(symbol->name).substr(kImportPrefix.size());
            auto library = moduleImports.find(symbol->address);
            if (library != moduleImports.end())
            {
                std::string_view ordinal = name.substr(name.rfind('_') + 1);
                out << "PPC_WEAK_FUNC(" << symbol->name << ") { h3::kernel::CallModuleImport(\""
                    << library->second << "\", " << ordinal << ", ctx, base); }\n";
            }
            else
            {
                out << "PPC_WEAK_FUNC(" << symbol->name << ") { h3::kernel::UnimplementedImport(\""
                    << name << "\", ctx); }\n";
            }
        }
        return true;
    }

}

// Prints the image layout and the helper addresses, then does whatever
// the options ask (--imports, --stubs, --dump).
int main(int argc, char* argv[])
{
    if (argc < 2)
    {
        fprintf(stderr, "Usage: h3xexinfo <xex> [--imports] [--stubs <out.cpp>] [--dump <out.bin>]\n");
        return 1;
    }

    const char* xexPath = argv[1];
    bool listImports = false;
    const char* stubsPath = nullptr;
    const char* dumpPath = nullptr;

    // What has been asked for?
    for (int i = 2; i < argc; i++)
    {
        if (strcmp(argv[i], "--imports") == 0)
            listImports = true;
        else if (strcmp(argv[i], "--stubs") == 0 && i + 1 < argc)
            stubsPath = argv[++i];
        else if (strcmp(argv[i], "--dump") == 0 && i + 1 < argc)
            dumpPath = argv[++i];
        else
        {
            fprintf(stderr, "Unknown argument: %s\n", argv[i]);
            return 1;
        }
    }

    // Read the file, and take it apart
    std::vector<uint8_t> file = LoadFile(xexPath);
    if (file.empty())
    {
        fprintf(stderr, "Failed to read %s\n", xexPath);
        return 1;
    }

    Image image = Image::ParseImage(file.data(), file.size());
    if (image.data == nullptr)
    {
        fprintf(stderr, "Failed to parse %s as an XEX (encrypted with an unsupported key?)\n", xexPath);
        return 1;
    }

    printf("Image base:  0x%08zX\n", image.base);
    printf("Image size:  0x%08X\n", image.size);
    printf("Entry point: 0x%08zX\n\n", image.entry_point);

    printf("Sections:\n");
    for (const auto& section : image.sections)
    {
        // PE section names are char[8] with no terminator when all 8 are used,
        // and XenonRecomp's loader doesn't clamp them.
        std::string_view name = std::string_view(section.name).substr(0, 8);
        printf("  %-10.*s 0x%08zX - 0x%08zX  %s%s\n", int(name.size()), name.data(), section.base,
            section.base + section.size,
            (section.flags & SectionFlags_Code) ? "code " : "",
            (section.flags & SectionFlags_Data) ? "data" : "");
    }

    std::vector<const Symbol*> imports = CollectImports(image);
    printf("\nImports: %zu (use --imports to list)\n", imports.size());
    if (listImports)
    {
        for (const Symbol* symbol : imports)
            printf("  0x%08zX  %s\n", symbol->address, symbol->name.c_str() + kImportPrefix.size());
    }

    // Some small functions of the console's compiler have to be known. Look for them by their bytes
    printf("\n# Paste into H3RecompLib/config/halo3.toml [main]:\n");
    for (const auto& helper : kHelperPatterns)
    {
        std::vector<size_t> matches = FindPattern(image, helper.bytes);
        if (matches.size() == 1)
        {
            printf("%s = 0x%08zX\n", helper.key, matches[0]);
        }
        else
        {
            printf("# %s: %zu matches, check in Ghidra:", helper.key, matches.size());
            for (size_t match : matches)
                printf(" 0x%08zX", match);
            printf("\n");
        }
    }

    if (dumpPath != nullptr)
    {
        // The loader's buffer can be shorter than image.size (trailing BSS);
        // the rest is zero.
        std::vector<char> flat(image.size);
        memcpy(flat.data(), image.data.get(), std::min<size_t>(image.dataSize, flat.size()));

        std::ofstream out(dumpPath, std::ios::binary);
        out.write(flat.data(), flat.size());
        if (!out)
        {
            fprintf(stderr, "Failed to write %s\n", dumpPath);
            return 1;
        }

        // Layout for tools/h3analysis.py, which can't recover it from the
        // flat image (XenonRecomp's loader doesn't keep the PE headers).
        // Also write down where the pieces are
        std::ofstream layout(std::string(dumpPath) + ".json");
        layout << "{\n  \"base\": " << image.base << ",\n  \"size\": " << image.size << ",\n  \"sections\": [";
        const char* separator = "\n";
        for (const auto& section : image.sections)
        {
            std::string_view name = std::string_view(section.name).substr(0, 8);
            name = name.substr(0, name.find('\0'));
            layout << separator << "    { \"name\": \"" << name << "\", \"base\": " << section.base
                   << ", \"size\": " << section.size << ", \"code\": "
                   << ((section.flags & SectionFlags_Code) ? "true" : "false") << " }";
            separator = ",\n";
        }
        layout << "\n  ]\n}\n";
        if (!layout)
        {
            fprintf(stderr, "Failed to write %s.json\n", dumpPath);
            return 1;
        }
        printf("\nWrote image (0x%08X bytes) to %s\n", image.size, dumpPath);
    }

    // Write an empty function for each one that the game takes from the console
    if (stubsPath != nullptr)
    {
        if (!WriteStubs(imports, ModuleImportLibraries(file.data()), stubsPath))
        {
            fprintf(stderr, "Failed to write %s\n", stubsPath);
            return 1;
        }
        printf("\nWrote %zu import stubs to %s\n", imports.size(), stubsPath);
    }

    return 0;
}
