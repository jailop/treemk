// S2.5 gate: recursive fuzzy filter over 10k paths < 120 ms (plan §5 S2).
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

#include "treemk/fuzzy.hpp"

int main() {
    std::vector<std::string> paths;
    for (int i = 0; i < 10000; ++i) {
        paths.push_back("folder" + std::to_string(i % 50) + "/notes/deep/" +
                        "note number " + std::to_string(i) + ".md");
    }
    const char* queries[] = {"nn5", "deon123", "f1n2", "xyzzy"};
    for (const char* q : queries) {
        auto t0 = std::chrono::steady_clock::now();
        auto hits = treemk::core::fuzzyFilter(paths, q, 500);
        auto t1 = std::chrono::steady_clock::now();
        double ms =
            std::chrono::duration<double, std::milli>(t1 - t0).count();
        std::printf("query '%s': %zu hits, %.1f ms\n", q, hits.size(), ms);
        if (ms > 120.0) {
            std::printf("FAIL: over 120 ms budget\n");
            return 1;
        }
    }
    std::printf("PASS: 10k-path filter under 120 ms\n");
    return 0;
}
