#include "treemk/history.hpp"

namespace treemk::core::history {

void NavigationHistory::push(const std::string& path) {
    if (path.empty()) {
        return;
    }
    if (!m_items.empty() && m_items[m_cursor] == path) {
        return;
    }
    if (m_cursor + 1 < m_items.size()) {
        m_items.resize(m_cursor + 1);  // truncate forward entries
    }
    m_items.push_back(path);
    m_cursor = m_items.size() - 1;
}

std::optional<std::string> NavigationHistory::back() {
    if (!canBack()) {
        return std::nullopt;
    }
    return m_items[--m_cursor];
}

std::optional<std::string> NavigationHistory::forward() {
    if (!canForward()) {
        return std::nullopt;
    }
    return m_items[++m_cursor];
}

}  // namespace treemk::core::history
