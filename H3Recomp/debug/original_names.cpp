// H3_ORIGINAL_FILE=<file>: like H3_ORIGINAL (H3Native/native.h), but the names of the functions that shall run as
// originals come from a file, one per line or with commas between them.
//
// One variable that is handed to a program can hold 128 KB at most. That is about 5,000 names, and we have three times
// as many functions. The search for a faulty one (which half of them has to be original before the game runs right?)
// needs longer lists.
//
// How it works: H3_ORIGINAL is read once, while the program's global variables are set up. So the function below has to
// run even before that (that's what "constructor" with a low number asks for). It reads the file and puts its text
// into H3_ORIGINAL itself; inside a running program a variable can be as long as it likes.

#include <cstdio>
#include <cstdlib>
#include <string>

#if defined(__linux__)
namespace
{
    // 0 to 100 belong to the compiler; the global variables have no number and come after all numbers
    __attribute__((constructor(101))) void ReadOriginalNames()
    {
        const char* path = std::getenv("H3_ORIGINAL_FILE");
        if (!path)
            return;
        std::FILE* file = std::fopen(path, "rb");
        if (!file)
        {
            std::fprintf(stderr, "H3_ORIGINAL_FILE: can't open %s\n", path);
            std::exit(1);  // without the list the run would tell something wrong
        }
        // Whatever stands between two names (a comma, a space, the end of a line) becomes one comma
        std::string names;
        for (int letter; (letter = std::fgetc(file)) != EOF;)
        {
            const bool partOfName = letter > ' ' && letter != ',';
            if (partOfName)
                names += char(letter);
            else if (!names.empty() && names.back() != ',')
                names += ',';
        }
        std::fclose(file);
        if (!names.empty() && names.back() == ',')
            names.pop_back();
        setenv("H3_ORIGINAL", names.c_str(), 1);
    }
}
#endif
