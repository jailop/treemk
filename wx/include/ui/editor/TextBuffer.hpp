#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace treemk::ui {

// Text model with incremental line index and coalescing undo. Toolkit-free
// (no wx includes): fully testable headless (plan D4). MarkdownView is the
// thin wx widget on top.
//
// S1 notes:
// - Backing store is std::string, not a gap buffer: the interface is
//   storage-agnostic and the 1MB/8ms bench (plan S1.6) decides if a gap
//   buffer is warranted.
// - Undo stores operation groups (pos/removed/inserted); inverse applied in
//   reverse order — memory per step is proportional to the edit, not the doc.
//
// Positions are byte offsets; lines separated by '\n'. lineEnd excludes the
// newline; last line ends at size().
class TextBuffer {
public:
    TextBuffer();

    void setText(std::string_view text);
    const std::string& text() const { return m_text; }
    std::string_view lineText(std::size_t line) const;
    std::string substring(std::size_t pos, std::size_t len) const;
    char charAt(std::size_t pos) const {
        return pos < m_text.size() ? m_text[pos] : '\0';
    }
    std::size_t size() const { return m_text.size(); }

    // One undo step per call unless inside beginEdit()/endEdit().
    void insert(std::size_t pos, std::string_view text);
    void remove(std::size_t pos, std::size_t len);
    void replace(std::size_t pos, std::size_t len, std::string_view text);

    void beginEdit();
    void endEdit();
    bool inGroup() const { return m_groupDepth > 0; }

    // Consecutive single-char inserts with the same nonzero token merge into
    // one undo step (typing runs). Any other edit resets the run.
    void insertTyped(std::size_t pos, char c, std::uint64_t token);
    void resetTyping() {
        m_typedPos = std::string::npos;
        m_typedToken = 0;
    }

    bool canUndo() const { return !m_undo.empty(); }
    bool canRedo() const { return !m_redo.empty(); }
    void undo();
    void redo();
    std::size_t undoSteps() const { return m_undo.size(); }
    std::uint64_t revision() const { return m_revision; }

    std::size_t lineCount() const { return m_lineStarts.size(); }
    std::size_t lineStart(std::size_t line) const;
    std::size_t lineEnd(std::size_t line) const;
    std::size_t lineOfPos(std::size_t pos) const;

    const std::vector<std::size_t>& lineStarts() const { return m_lineStarts; }

private:
    struct Op {
        std::size_t pos = 0;
        std::string removed;
        std::string inserted;
    };
    using Step = std::vector<Op>;

    void record(Op op);  // apply + index update + add to current step
    void applyForward(const Op& op);
    void applyBackward(const Op& op);
    void splice(std::size_t pos, std::size_t removedLen,
                std::string_view added);  // text + incremental line index
    void closeStep(bool mergeTyped);

    std::string m_text;
    std::vector<std::size_t> m_lineStarts{0};

    std::vector<Step> m_undo;
    std::vector<Step> m_redo;
    std::size_t m_groupDepth = 0;
    Step m_step;  // ops of the step being built

    std::uint64_t m_revision = 0;
    std::size_t m_typedPos = std::string::npos;  // merge cursor (insert point)
    std::uint64_t m_typedToken = 0;
};

}  // namespace treemk::ui
