#include "mini_test.h"
#include "test_env.h"

#include <cstdlib>
#include <cstring>

// Default fixture root, overridden by the last --root argument.
std::string g_repoRoot = "..";

// usage: tests.exe [--root <repo root>] [filter]
// Pass the selected repo root and filter to the harness, then cap its failure status at 255.
int main(int argc, char** argv)
{
    std::string filter;
    for (int i = 1; i < argc; ++i)
    {
        if (!std::strcmp(argv[i], "--root") && i + 1 < argc)
            g_repoRoot = argv[++i];
        else
            filter = argv[i];
    }
    const int failed = mini::RunAll(filter);
    return failed > 255 ? 255 : failed;
}
