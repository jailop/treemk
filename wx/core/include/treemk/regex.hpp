#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace treemk::core {

// A single match of a Regex against a subject: byte offsets, with group access.
class Match {
public:
    Match() = default;
    Match(std::string_view subject, std::vector<std::size_t> offsets)
        : m_subject(subject), m_offsets(std::move(offsets)) {}

    bool empty() const { return m_offsets.empty(); }
    std::size_t start() const { return m_offsets[0]; }
    std::size_t end() const { return m_offsets[1]; }
    std::string_view text() const {
        return empty() ? std::string_view{} : m_subject.substr(start(), end() - start());
    }

    std::size_t groupCount() const { return m_offsets.size() / 2 - 1; }
    bool hasGroup(std::size_t n) const {
        return n <= groupCount() && m_offsets[2 * n] != std::string_view::npos &&
               m_offsets[2 * n] != npos();
    }
    std::size_t groupStart(std::size_t n) const { return m_offsets[2 * n]; }
    std::size_t groupEnd(std::size_t n) const { return m_offsets[2 * n + 1]; }
    std::string_view group(std::size_t n) const {
        if (!hasGroup(n)) {
            return {};
        }
        return m_subject.substr(groupStart(n), groupEnd(n) - groupStart(n));
    }

private:
    static std::size_t npos() { return static_cast<std::size_t>(-1); }
    std::string_view m_subject;
    std::vector<std::size_t> m_offsets;
};

// PCRE2 (8-bit) wrapper. Patterns use lookbehind/lookahead, which std::regex
// and wxRegEx do not support, so PCRE2 is the core's regex engine (plan §4.6).
// Compiled once; matching is read-only and thread-safe on const objects.
class Regex {
public:
    Regex() = default;
    explicit Regex(std::string_view pattern);
    Regex(const Regex& other);
    Regex& operator=(const Regex& other);
    Regex(Regex&& other) noexcept;
    Regex& operator=(Regex&& other) noexcept;
    ~Regex();

    bool valid() const { return m_code != nullptr; }
    const std::string& error() const { return m_error; }

    bool matches(std::string_view subject) const;
    Match match(std::string_view subject) const;
    std::vector<Match> findAll(std::string_view subject) const;

    // Search starting at byte offset `from`; the first hit, or empty Match.
    Match searchFrom(std::string_view subject, std::size_t from) const;

private:
    friend class RegexSession;
    struct Pcre2Data;
    Pcre2Data* m_code = nullptr;
    std::string m_error;
};

}  // namespace treemk::core
