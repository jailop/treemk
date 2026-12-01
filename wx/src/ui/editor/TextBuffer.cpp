#include "ui/editor/TextBuffer.hpp"

#include <algorithm>

namespace treemk::ui {

TextBuffer::TextBuffer() = default;

void TextBuffer::setText(std::string_view text) {
    m_text.assign(text);
    ++m_revision;
    m_undo.clear();
    m_redo.clear();
    m_step.clear();
    m_groupDepth = 0;
    resetTyping();
    m_lineStarts.clear();
    m_lineStarts.push_back(0);
    for (std::size_t i = 0; i < m_text.size(); ++i) {
        if (m_text[i] == '\n') {
            m_lineStarts.push_back(i + 1);
        }
    }
}

std::size_t TextBuffer::lineStart(std::size_t line) const {
    if (line >= m_lineStarts.size()) {
        return m_text.size();
    }
    return m_lineStarts[line];
}

std::size_t TextBuffer::lineEnd(std::size_t line) const {
    if (line + 1 >= m_lineStarts.size()) {
        return m_text.size();
    }
    return m_lineStarts[line + 1] - 1;  // before the '\n'
}

std::string_view TextBuffer::lineText(std::size_t line) const {
    if (line >= m_lineStarts.size()) {
        return {};
    }
    std::size_t b = lineStart(line);
    return std::string_view(m_text).substr(b, lineEnd(line) - b);
}

std::string TextBuffer::substring(std::size_t pos, std::size_t len) const {
    if (pos > m_text.size()) {
        return {};
    }
    return m_text.substr(pos, std::min(len, m_text.size() - pos));
}

std::size_t TextBuffer::lineOfPos(std::size_t pos) const {
    auto it = std::upper_bound(m_lineStarts.begin(), m_lineStarts.end(), pos);
    if (it == m_lineStarts.begin()) {
        return 0;
    }
    return static_cast<std::size_t>(it - m_lineStarts.begin()) - 1;
}

void TextBuffer::splice(std::size_t pos, std::size_t removedLen,
                        std::string_view inserted) {
    const std::size_t oldSize = m_text.size();
    pos = std::min(pos, oldSize);
    removedLen = std::min(removedLen, oldSize - pos);
    const std::size_t delta = inserted.size() - removedLen;

    const std::size_t anchor =
        lineStart(lineOfPos(std::min(pos, oldSize ? oldSize - 1 : 0)));

    // End of the affected region in OLD coordinates: one past the first
    // newline after the edit (that line's start may shift), or oldSize.
    std::size_t regionEndOld = oldSize;
    for (std::size_t i = std::min(pos + removedLen, oldSize); i < oldSize;
         ++i) {
        if (m_text[i] == '\n') {
            regionEndOld = i + 1;
            break;
        }
    }

    m_text.erase(pos, removedLen);
    m_text.insert(pos, inserted);
    const std::size_t regionEndNew = regionEndOld + delta;

    std::vector<std::size_t> next;
    next.reserve(m_lineStarts.size() + inserted.size() / 20 + 2);
    std::vector<std::size_t> shifted;
    for (std::size_t s : m_lineStarts) {
        if (s > regionEndOld) {
            shifted.push_back(s + delta);
        } else if (s <= anchor) {
            next.push_back(s);
        }
        // starts in (anchor, regionEndOld] are recomputed below
    }
    for (std::size_t i = anchor; i < regionEndNew; ++i) {
        if (m_text[i] == '\n') {
            next.push_back(i + 1);
        }
    }
    next.insert(next.end(), shifted.begin(), shifted.end());
    m_lineStarts = std::move(next);
}

void TextBuffer::applyForward(const Op& op) {
    splice(op.pos, op.removed.size(), op.inserted);
}

void TextBuffer::applyBackward(const Op& op) {
    splice(op.pos, op.inserted.size(), op.removed);
}

void TextBuffer::record(Op op) {
    ++m_revision;
    applyForward(op);
    m_step.push_back(std::move(op));
}

void TextBuffer::beginEdit() {
    ++m_groupDepth;
    resetTyping();
}

void TextBuffer::endEdit() {
    if (m_groupDepth > 0) {
        --m_groupDepth;
    }
    if (m_groupDepth == 0) {
        closeStep(false);
    }
}

void TextBuffer::closeStep(bool mergeTyped) {
    if (m_step.empty()) {
        return;
    }
    if (mergeTyped && !m_undo.empty()) {
        Step& last = m_undo.back();
        const Op& op = m_step.front();
        if (!last.empty() && last.back().removed.empty() &&
            op.removed.empty() &&
            last.back().pos + last.back().inserted.size() == op.pos) {
            for (Op& o : m_step) {
                last.push_back(std::move(o));
            }
            m_step.clear();
            return;
        }
    }
    m_undo.push_back(std::move(m_step));
    m_step.clear();
    m_redo.clear();
}

void TextBuffer::insert(std::size_t pos, std::string_view text) {
    resetTyping();
    if (text.empty()) {
        return;
    }
    record({pos, {}, std::string(text)});
    if (!inGroup()) {
        closeStep(false);
    }
}

void TextBuffer::remove(std::size_t pos, std::size_t len) {
    resetTyping();
    if (len == 0 || pos >= m_text.size()) {
        return;
    }
    record({pos, m_text.substr(pos, std::min(len, m_text.size() - pos)), {}});
    if (!inGroup()) {
        closeStep(false);
    }
}

void TextBuffer::replace(std::size_t pos, std::size_t len,
                         std::string_view text) {
    resetTyping();
    beginEdit();
    remove(pos, len);
    insert(pos, text);
    endEdit();
}

void TextBuffer::insertTyped(std::size_t pos, char c, std::uint64_t token) {
    const bool merge = token != 0 && token == m_typedToken &&
                       m_typedPos == pos;
    record({pos, {}, std::string(1, c)});
    m_typedPos = token != 0 ? pos + 1 : std::string::npos;
    m_typedToken = token;
    if (!inGroup()) {
        closeStep(merge);
    }
}

void TextBuffer::undo() {
    if (m_groupDepth != 0 || m_undo.empty()) {
        return;
    }
    Step step = std::move(m_undo.back());
    m_undo.pop_back();
    Step replay;
    replay.reserve(step.size());
    for (auto it = step.rbegin(); it != step.rend(); ++it) {
        applyBackward(*it);
        replay.push_back(std::move(*it));
    }
    m_redo.push_back(std::move(replay));
    resetTyping();
}

void TextBuffer::redo() {
    if (m_groupDepth != 0 || m_redo.empty()) {
        return;
    }
    Step step = std::move(m_redo.back());
    m_redo.pop_back();
    Step again;
    again.reserve(step.size());
    for (auto it = step.rbegin(); it != step.rend(); ++it) {
        applyForward(*it);
        again.push_back(std::move(*it));
    }
    m_undo.push_back(std::move(again));
    resetTyping();
}

}  // namespace treemk::ui
