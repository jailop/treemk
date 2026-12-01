#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include <chrono>
#include <cstdio>
#include <string>

#include "treemk/predict.hpp"

using treemk::core::predict::WordPredictor;
using treemk::core::predict::tokenizeWords;

TEST_CASE("predict: tokenizer keeps [A-Za-z]{3,} runs") {
    auto w = tokenizeWords("The quick, fox jumped over 123 boxes!");
    // runs of letters >=3: The quick fox jumped over boxes (123 excluded)
    CHECK(w.size() == 6);
    bool hasQuick = false, noDigits = true;
    for (auto& x : w) {
        hasQuick = hasQuick || x == "quick";
        for (char c : x) {
            noDigits = noDigits && !(c >= '0' && c <= '9');
        }
    }
    CHECK(hasQuick);
    CHECK(noDigits);
}

TEST_CASE("predict: unigram completion by frequency") {
    WordPredictor p;
    p.train("markdown markdown markdown markdown note notes");
    CHECK(p.predict("mark", "") == "markdown");
    CHECK(p.predict("no", "") == "note");  // freq tie -> alphabetically first
    CHECK(p.predict("n", "").empty());      // too short for unigram
    CHECK(p.predict("zzz", "").empty());
}

TEST_CASE("predict: bigram wins when context is strong") {
    WordPredictor p;
    // "open" followed by "markdown" 4x; "markdown" appears 4x only here,
    // "note" appears 10x globally so unigram for "no" would be "note".
    std::string text;
    for (int i = 0; i < 4; ++i) {
        text += "open markdown ";
    }
    for (int i = 0; i < 10; ++i) {
        text += "note ";
    }
    p.train(text);
    // no context -> best "ma*" is markdown (freq 4)
    CHECK(p.predict("ma", "") == "markdown");
    // with context: open->markdown bigram (4*2 >= 4)
    CHECK(p.predict("mar", "open") == "markdown");
}

TEST_CASE("predict: case-insensitive, suggestion completes prefix") {
    WordPredictor p;
    p.train("Documentation documentation documents");
    auto s = p.predict("docu", "");
    CHECK(s == "documentation");
    CHECK(p.predict("DOC", "") == "documentation");  // case-insensitive
}

TEST_CASE("predict: 1MB corpus train < 200ms, predict < 1ms") {
    std::string big;
    const std::string unit =
        "the quick brown markdown editor renders notes and links "
        "while typing documentation about documentation tools ";
    while (big.size() < (1u << 20)) {
        big += unit;
    }
    WordPredictor p;
    auto t0 = std::chrono::steady_clock::now();
    p.train(big);
    auto t1 = std::chrono::steady_clock::now();
    double trainMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    std::printf("train 1MB: %.1f ms vocab=%zu\n", trainMs,
                p.vocabularySize());
    CHECK(trainMs < 200.0);

    t0 = std::chrono::steady_clock::now();
    double worst = 0;
    for (int i = 0; i < 10000; ++i) {
        auto a = std::chrono::steady_clock::now();
        volatile size_t sink = p.predict("docu", "about").size();
        (void)sink;
        auto b = std::chrono::steady_clock::now();
        worst = std::max(
            worst, std::chrono::duration<double, std::milli>(b - a).count());
    }
    std::printf("predict worst: %.3f ms\n", worst);
    CHECK(worst < 1.0);
}
