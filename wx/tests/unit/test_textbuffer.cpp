#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include <random>
#include <string>

#include "ui/editor/TextBuffer.hpp"

using treemk::ui::TextBuffer;

namespace {

struct Naive {  // reference model for fuzz: plain string, full line rebuild
    std::string text;
    std::vector<std::size_t> starts() const {
        std::vector<std::size_t> s{0};
        for (std::size_t i = 0; i < text.size(); ++i) {
            if (text[i] == '\n') {
                s.push_back(i + 1);
            }
        }
        return s;
    }
};

}  // namespace

TEST_CASE("buffer: set/text/lines basics") {
    TextBuffer b;
    b.setText("one\ntwo\nthree");
    CHECK(b.size() == 13);
    CHECK(b.lineCount() == 3);
    CHECK(b.lineText(0) == "one");
    CHECK(b.lineText(2) == "three");
    CHECK(b.lineStart(1) == 4);
    CHECK(b.lineEnd(1) == 7);
    CHECK(b.lineOfPos(0) == 0);
    CHECK(b.lineOfPos(4) == 1);
    CHECK(b.lineOfPos(6) == 1);
    CHECK(b.lineOfPos(7) == 1);  // pos 7 is the newline of line 1
    CHECK(b.lineOfPos(8) == 2);
    CHECK(b.charAt(100) == '\0');
    CHECK(b.substring(4, 3) == "two");
}

TEST_CASE("buffer: empty and single newline") {
    TextBuffer b;
    b.setText("");
    CHECK(b.lineCount() == 1);
    CHECK(b.lineText(0).empty());
    b.setText("\n");
    CHECK(b.lineCount() == 2);
    CHECK(b.lineStart(1) == 1);
}

TEST_CASE("buffer: insert updates index incrementally") {
    TextBuffer b;
    b.setText("ab\ncd");
    b.insert(3, "x\ny\n");  // ab\nx\ny\ncd
    CHECK(b.text() == "ab\nx\ny\ncd");
    CHECK(b.lineCount() == 4);
    CHECK(b.lineText(1) == "x");
    CHECK(b.lineText(3) == "cd");
    b.remove(2, 4);  // remove chars 2..5 ("\nx\ny") -> "ab\ncd"
    CHECK(b.text() == "ab\ncd");
    CHECK(b.lineCount() == 2);
}

TEST_CASE("buffer: remove newline merges lines") {
    TextBuffer b;
    b.setText("aa\nbb\ncc");
    b.remove(2, 1);  // remove first \n
    CHECK(b.text() == "aabb\ncc");
    CHECK(b.lineCount() == 2);
    CHECK(b.lineText(0) == "aabb");
}

TEST_CASE("buffer: undo/redo single ops") {
    TextBuffer b;
    b.setText("hello");
    b.insert(5, " world");
    CHECK(b.text() == "hello world");
    REQUIRE(b.canUndo());
    b.undo();
    CHECK(b.text() == "hello");
    REQUIRE(b.canRedo());
    b.redo();
    CHECK(b.text() == "hello world");
    b.remove(0, 5);
    CHECK(b.text() == " world");
    b.undo();
    CHECK(b.text() == "hello world");
}

TEST_CASE("buffer: group coalescing = one undo step") {
    TextBuffer b;
    b.setText("line");
    b.beginEdit();
    b.insert(4, "s");
    b.insert(0, "T");
    b.remove(5, 1);
    b.endEdit();
    CHECK(b.text() == "Tline");
    const std::size_t steps = b.undoSteps();
    b.undo();
    CHECK(b.undoSteps() == steps - 1);
    CHECK(b.text() == "line");
    b.redo();
    CHECK(b.text() == "Tline");
}

TEST_CASE("buffer: typed run merges, then separates on other edits") {
    TextBuffer b;
    b.setText("");
    b.insertTyped(0, 'a', 1);
    b.insertTyped(1, 'b', 1);
    b.insertTyped(2, 'c', 1);
    CHECK(b.text() == "abc");
    CHECK(b.undoSteps() == 1);  // merged
    b.insert(3, "!");            // different op breaks the run
    CHECK(b.undoSteps() == 2);
    b.undo();
    CHECK(b.text() == "abc");
    b.undo();
    CHECK(b.text() == "");
}

TEST_CASE("buffer: token change breaks merge") {
    TextBuffer b;
    b.setText("");
    b.insertTyped(0, 'a', 7);
    b.insertTyped(1, 'b', 9);  // different token -> new step
    CHECK(b.undoSteps() == 2);
}

TEST_CASE("buffer: text change resets undo history") {
    TextBuffer b;
    b.setText("x");
    b.insert(1, "y");
    b.setText("fresh");
    CHECK(!b.canUndo());
    CHECK(!b.canRedo());
    CHECK(b.text() == "fresh");
}

TEST_CASE("buffer: fuzz 100k edits vs naive reference + index") {
    TextBuffer b;
    Naive n;
    std::mt19937 rng(20261130);
    const std::string alphabet = "ab c\n\nde";

    b.setText("seed\ntext");
    n.text = b.text();

    for (int i = 0; i < 100000; ++i) {
        const std::size_t size = n.text.size();
        std::uniform_int_distribution<std::size_t> posDist(0, size);
        std::size_t pos = posDist(rng);
        std::uniform_int_distribution<int> opDist(0, 2);
        int op = opDist(rng);
        if (op == 0 || (op == 1 && size == 0)) {  // insert
            std::uniform_int_distribution<int> lenDist(0, 4);
            std::string chunk;
            std::uniform_int_distribution<int> chDist(0, 6);
            for (int k = lenDist(rng); k > 0; --k) {
                chunk += alphabet[chDist(rng) + 1];
            }
            b.insert(pos, chunk);
            n.text.insert(pos, chunk);
        } else if (op == 1) {  // remove
            std::uniform_int_distribution<std::size_t> lenDist(0, 5);
            std::size_t len = std::min(lenDist(rng), size - pos);
            b.remove(pos, len);
            n.text.erase(pos, len);
        } else {  // typed char
            std::uniform_int_distribution<int> chDist(0, 6);
            char c = alphabet[chDist(rng) + 1];
            std::uniform_int_distribution<int> tokenDist(0, 3);
            b.insertTyped(pos, c, static_cast<std::uint64_t>(tokenDist(rng)));
            n.text.insert(pos, 1, c);
        }

        if ((i & 1023) == 0) {  // periodic full comparison
            CHECK(b.text() == n.text);
            CHECK(b.lineStarts() == n.starts());
        }
    }
    CHECK(b.text() == n.text);
    CHECK(b.lineStarts() == n.starts());

    // undo the whole typed history to empty, comparing every step
    std::string target = b.text();
    int guard = 0;
    while (b.canUndo() && guard++ < 1000000) {
        b.undo();
    }
    CHECK(b.text() == "seed\ntext");
    guard = 0;
    while (b.canRedo() && guard++ < 1000000) {
        b.redo();
    }
    CHECK(b.text() == target);
    CHECK(b.lineStarts() == [&] { Naive t{target}; return t.starts(); }());
}
