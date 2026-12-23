#include <cstdlib>
#include <cstring>

#include "core/paths.hpp"
#include "test_framework.hpp"

namespace testing {

std::string gameDataDir() {
    auto dir = rcsc::paths::defaultGameDataDir();
    return std::filesystem::exists(dir / "data") ? dir.string() : std::string();
}

} // namespace testing

int main(int argc, char** argv) {
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int run = 0;
    for (const auto& t : testing::registry()) {
        if (filter && !std::strstr(t.name, filter)) continue;
        int before = testing::failures();
        t.body();
        ++run;
        std::printf("%s %s\n", testing::failures() == before ? "[ ok ]" : "[FAIL]", t.name);
    }
    std::printf("%d tests, %d failed checks\n", run, testing::failures());
    return testing::failures() == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
