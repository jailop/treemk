#pragma once

#include <optional>
#include <string>
#include <vector>

namespace treemk::core::history {

// Per-tab list of visited file paths (plan S2.3, spec: navigation only —
// content loading stays in the UI layer).
class NavigationHistory {
public:
    // Record a visit; truncates any forward entries. Consecutive duplicates
    // and empty paths are ignored.
    void push(const std::string& path);

    bool canBack() const { return !m_items.empty() && m_cursor > 0; }
    bool canForward() const {
        return !m_items.empty() && m_cursor + 1 < m_items.size();
    }
    std::optional<std::string> peekBack() const {
        return canBack() ? std::optional{m_items[m_cursor - 1]} : std::nullopt;
    }
    std::optional<std::string> peekForward() const {
        return canForward() ? std::optional{m_items[m_cursor + 1]}
                            : std::nullopt;
    }
    std::optional<std::string> back();
    std::optional<std::string> forward();
    std::optional<std::string> current() const {
        return m_items.empty() ? std::nullopt
                               : std::optional{m_items[m_cursor]};
    }

    std::size_t size() const { return m_items.size(); }

    // Cursor-agnostic snapshot of the visited list (used by the history panel).
    const std::vector<std::string>& items() const { return m_items; }
    std::size_t cursor() const { return m_items.empty() ? 0 : m_cursor; }
    // Item at an absolute list index, or nullopt if out of range.
    std::optional<std::string> peekAt(std::size_t idx) const {
        return idx < m_items.size() ? std::optional{m_items[idx]}
                                    : std::nullopt;
    }
    // Move the cursor to an absolute index (history-panel jump). Returns the
    // item, or nullopt if out of range (cursor unchanged).
    std::optional<std::string> jumpTo(std::size_t idx) {
        if (idx >= m_items.size()) {
            return std::nullopt;
        }
        m_cursor = idx;
        return m_items[m_cursor];
    }

private:
    std::vector<std::string> m_items;
    std::size_t m_cursor = 0;
};

}  // namespace treemk::core::history
