#include "treemk/regex.hpp"

#define PCRE2_CODE_UNIT_WIDTH 8
#include <pcre2.h>

#include <cstdint>

namespace treemk::core {

struct Regex::Pcre2Data {
    pcre2_code* code = nullptr;
    std::string pattern;
    std::string compileError;

    explicit Pcre2Data(std::string_view pat) : pattern(pat) {
        int errcode = 0;
        PCRE2_SIZE erroffset = 0;
        code = pcre2_compile(
            reinterpret_cast<PCRE2_SPTR>(pat.data()), pat.size(),
            PCRE2_MULTILINE | PCRE2_UTF | PCRE2_NO_UTF_CHECK, &errcode,
            &erroffset, nullptr);
        if (!code) {
            PCRE2_UCHAR buf[256];
            pcre2_get_error_message(errcode, buf, sizeof(buf));
            compileError = "regex compile failed: " + std::string(pat) +
                           " (" + reinterpret_cast<char*>(buf) + ")";
        }
    }

    ~Pcre2Data() {
        if (code) {
            pcre2_code_free(code);
        }
    }
};

Regex::Regex(std::string_view pattern) : m_code(new Pcre2Data(pattern)) {
    if (!m_code->code) {
        m_error = m_code->compileError;
        delete m_code;
        m_code = nullptr;
    }
}

Regex::~Regex() { delete m_code; }

Regex::Regex(const Regex& other) : m_error(other.m_error) {
    if (other.m_code) {
        m_code = new Pcre2Data(other.m_code->pattern);
        if (!m_code->code) {
            m_error = other.m_error;
            delete m_code;
            m_code = nullptr;
        }
    }
}

Regex& Regex::operator=(const Regex& other) {
    if (this != &other) {
        Regex tmp(other);
        std::swap(m_code, tmp.m_code);
        std::swap(m_error, tmp.m_error);
    }
    return *this;
}

Regex::Regex(Regex&& other) noexcept
    : m_code(other.m_code), m_error(std::move(other.m_error)) {
    other.m_code = nullptr;
}

Regex& Regex::operator=(Regex&& other) noexcept {
    if (this != &other) {
        delete m_code;
        m_code = other.m_code;
        m_error = std::move(other.m_error);
        other.m_code = nullptr;
    }
    return *this;
}

namespace {

constexpr PCRE2_SIZE kNoMatch = static_cast<PCRE2_SIZE>(-1);

struct MatchData {
    pcre2_match_data* md;
    explicit MatchData(const pcre2_code* code)
        : md(pcre2_match_data_create_from_pattern(code, nullptr)) {}
    ~MatchData() { pcre2_match_data_free(md); }
    PCRE2_SIZE* ovector() const { return pcre2_get_ovector_pointer(md); }
    std::uint32_t count() const { return pcre2_get_ovector_count(md); }
};

}  // namespace

bool Regex::matches(std::string_view subject) const {
    return !match(subject).empty();
}

Match Regex::match(std::string_view subject) const {
    if (!m_code || !m_code->code) {
        return {};
    }
    MatchData ovs(m_code->code);
    int rc = pcre2_match(m_code->code, reinterpret_cast<PCRE2_SPTR>(subject.data()),
                         subject.size(), 0, PCRE2_NO_UTF_CHECK, ovs.md,
                         nullptr);
    if (rc < 0) {
        return {};
    }
    std::vector<std::size_t> offsets;
    PCRE2_SIZE* ov = ovs.ovector();
    for (std::size_t i = 0; i < static_cast<std::size_t>(rc) * 2; ++i) {
        offsets.push_back(ov[i] == kNoMatch ? static_cast<std::size_t>(-1)
                                            : ov[i]);
    }
    return Match(subject, std::move(offsets));
}

Match Regex::searchFrom(std::string_view subject, std::size_t from) const {
    if (!m_code || !m_code->code || from > subject.size()) {
        return {};
    }
    MatchData ovs(m_code->code);
    int rc = pcre2_match(m_code->code, reinterpret_cast<PCRE2_SPTR>(subject.data()),
                         subject.size(), from, PCRE2_NO_UTF_CHECK | PCRE2_NOTBOL,
                         ovs.md, nullptr);
    if (rc < 0) {
        return {};
    }
    std::vector<std::size_t> offsets;
    PCRE2_SIZE* ov = ovs.ovector();
    for (std::size_t i = 0; i < static_cast<std::size_t>(rc) * 2; ++i) {
        offsets.push_back(ov[i] == kNoMatch ? static_cast<std::size_t>(-1)
                                            : ov[i]);
    }
    return Match(subject, std::move(offsets));
}

std::vector<Match> Regex::findAll(std::string_view subject) const {
    std::vector<Match> out;
    if (!m_code || !m_code->code) {
        return out;
    }
    MatchData ovs(m_code->code);
    std::size_t offset = 0;
    while (offset <= subject.size()) {
        int rc = pcre2_match(m_code->code,
                             reinterpret_cast<PCRE2_SPTR>(subject.data()),
                             subject.size(), offset,
                             PCRE2_NO_UTF_CHECK | (offset ? PCRE2_NOTBOL : 0),
                             ovs.md, nullptr);
        if (rc < 0) {
            break;
        }
        std::size_t matchEnd = ovs.ovector()[1];
        std::vector<std::size_t> offsets;
        PCRE2_SIZE* ov = ovs.ovector();
        // rc = groups+1 of THIS match; groupEnd() returns -1 (size_t max) for
        // unmatched groups, so any later comparison with it must be guarded.
        const std::size_t groupCount =
            static_cast<std::size_t>(rc > 0 ? rc : 1);
        for (std::size_t i = 0; i < groupCount * 2; ++i) {
            offsets.push_back(ov[i] == kNoMatch ? static_cast<std::size_t>(-1)
                                                : ov[i]);
        }
        out.emplace_back(subject, std::move(offsets));
        offset = matchEnd > offset ? matchEnd : offset + 1;
    }
    return out;
}

}  // namespace treemk::core
