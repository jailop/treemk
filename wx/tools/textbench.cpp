// Typing-latency bench (plan S1.6 gate: < 8 ms/edit on 1 MB).
// Headless: drives TextBuffer + wrapLine with a mono measurer — the widget's
// relayout is one wrapLine per line + index ops, so this bounds the model
// cost the widget pays per keystroke.
#include <chrono>
#include <cstdio>
#include <random>
#include <cstdint>
#include <cstdint>
#include <string>
#include <vector>
#include <vector>

#include "ui/editor/Layout.hpp"
#include "ui/editor/TextBuffer.hpp"

using namespace treemk::ui;
using Clock = std::chrono::steady_clock;

namespace {

class MonoMeasurer : public ITextMeasurer {
public:
    int textWidth(std::string_view t, LineStyle) const override {
        return cps(t) * 8;
    }
    int prefixWidth(std::string_view t, std::size_t n,
                    LineStyle s) const override {
        return static_cast<int>(std::min(n, cps(t))) * 8;
    }
    int lineHeight(LineStyle) const override { return 20; }
    static std::size_t cps(std::string_view t) {
        std::size_t n = 0;
        for (char c : t) {
            if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) ++n;
        }
        return n;
    }
};

}  // namespace

int main() {
    const std::string word = "lorem ipsum dolor sit amet consectetur ";
    std::string doc;
    doc.reserve(1 << 20);
    int ln = 0;
    while (doc.size() < (1 << 20)) {
        doc += word + word + "\n";
        if (++ln % 40 == 0) {
            doc += "# heading every fortieth line\n";
        }
    }
    std::printf("doc size: %zu bytes, %d lines\n", doc.size(), ln);

    TextBuffer buf;
    auto t0 = Clock::now();
    buf.setText(doc);
    auto t1 = Clock::now();
    std::printf("setText: %.1f ms\n",
                std::chrono::duration<double, std::milli>(t1 - t0).count());

    MonoMeasurer m;
    // full relayout equivalent: wrap every line
    t0 = Clock::now();
    for (std::size_t i = 0; i < buf.lineCount(); ++i) {
        wrapLine(buf.lineText(i), buf.lineStart(i), LineStyle::Text, m, 1000);
    }
    t1 = Clock::now();
    std::printf("full relayout: %.1f ms\n",
                std::chrono::duration<double, std::milli>(t1 - t0).count());

    // 10k single-char inserts at random positions (typing worst case)
    std::mt19937 rng(7);
    double worst = 0, total = 0;
    int over8 = 0;
    t0 = Clock::now();
    for (int i = 0; i < 10000; ++i) {
        std::size_t pos =
            std::uniform_int_distribution<std::size_t>(0, buf.size())(rng);
        auto a = Clock::now();
        buf.insert(pos, "x");
        // per-keystroke widget work approximated: wrap the touched line only
        auto line = buf.lineOfPos(pos);
        wrapLine(buf.lineText(line), buf.lineStart(line), LineStyle::Text, m,
                 1000);
        auto b = Clock::now();
        double ms = std::chrono::duration<double, std::milli>(b - a).count();
        total += ms;
        if (ms > worst) worst = ms;
        if (ms > 8.0) ++over8;
    }
    t1 = Clock::now();
    std::printf("10k edits (insert + line wrap): %.1f ms total, %.3f ms avg, "
                "%.3f ms worst, %d over 8 ms\n",
                std::chrono::duration<double, std::milli>(t1 - t0).count(),
                total / 10000.0, worst, over8);
    // S3 incremental relayout model: per keystroke the widget hashes every
    // line (fnv1a) and re-wraps only changed lines.
    auto fnv = [](std::string_view t) {
        std::uint64_t h = 1469598103934665603ULL;
        for (unsigned char c : t) h = (h ^ c) * 1099511628211ULL;
        return h;
    };
    std::vector<std::uint64_t> hashes(buf.lineCount());
    double htotal = 0, hworst = 0;
    int hover8 = 0;
    for (int i = 0; i < 10000; ++i) {
        std::size_t pos =
            std::uniform_int_distribution<std::size_t>(0, buf.size())(rng);
        auto a = Clock::now();
        buf.insert(pos, "x");
        std::size_t changedLine = buf.lineOfPos(pos);
        for (std::size_t l = 0; l < buf.lineCount(); ++l) {
            hashes[l] = fnv(buf.lineText(l));
        }
        wrapLine(buf.lineText(changedLine), buf.lineStart(changedLine),
                 LineStyle::Text, m, 1000);
        auto b = Clock::now();
        double ms = std::chrono::duration<double, std::milli>(b - a).count();
        htotal += ms;
        if (ms > hworst) hworst = ms;
        if (ms > 8.0) ++hover8;
    }
    std::printf("S3 incremental (hash-all + 1 wrap): %.3f ms avg, %.3f ms "
                "worst, %d over 8 ms\n",
                htotal / 10000.0, hworst, hover8);
    return (over8 > 100 || hover8 > 100) ? 1 : 0;
}
// Result 2026-11-30 (Void, -O2): 1MB doc setText 0.7ms, full relayout 0.7ms,
// 10k random edits avg 0.023ms worst 0.308ms — S1 gate <8ms PASS, std::string
// backing kept over gap buffer (decision recorded; interface unchanged).
