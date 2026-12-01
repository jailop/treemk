#include "treemk/predict.hpp"

#include <algorithm>
#include <cctype>

namespace treemk::core::predict {
namespace {

bool isWordChar(unsigned char c) {
    return std::isalpha(c) != 0;  // reference: [A-Za-Z]{3,} runs
}

std::string lowerAscii(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

}  // namespace

std::vector<std::string> tokenizeWords(std::string_view text) {
    std::vector<std::string> out;
    std::size_t i = 0;
    while (i < text.size()) {
        if (!isWordChar(static_cast<unsigned char>(text[i]))) {
            ++i;
            continue;
        }
        std::size_t b = i;
        while (i < text.size() &&
               isWordChar(static_cast<unsigned char>(text[i]))) {
            ++i;
        }
        if (i - b >= 3) {  // reference WORD_BOUNDARY: {3,}
            out.emplace_back(text.substr(b, i - b));
        }
    }
    return out;
}

void WordPredictor::train(std::string_view text) {
    words_.clear();
    bigrams_.clear();
    trainInto(text, true);
}

void WordPredictor::trainInto(std::string_view text, bool /*reset*/) {
    const std::vector<std::string> words = tokenizeWords(text);
    for (const std::string& w : words) {
        ++words_[lowerAscii(w)];
    }
    for (std::size_t i = 0; i + 1 < words.size(); ++i) {
        ++bigrams_[{lowerAscii(words[i]), lowerAscii(words[i + 1])}];
    }
    wordsSorted_.clear();
    wordsSorted_.reserve(words_.size());
    for (const auto& [w, f] : words_) {
        wordsSorted_.emplace_back(w, f);
    }
    std::sort(wordsSorted_.begin(), wordsSorted_.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
}

int WordPredictor::wordFreq(const std::string& lowerWord) const {
    auto it = words_.find(lowerWord);
    return it == words_.end() ? 0 : it->second;
}

std::string WordPredictor::predictUnigram(std::string_view prefix) const {
    if (prefix.size() < 2) {  // reference requires >= 2
        return {};
    }
    const std::string p = lowerAscii(std::string(prefix));
    std::string best;
    int bestFreq = 0;
    auto it = std::lower_bound(
        wordsSorted_.begin(), wordsSorted_.end(), p,
        [](const std::pair<std::string, int>& e, const std::string& v) {
            return e.first < v;
        });
    for (; it != wordsSorted_.end() &&
           it->first.compare(0, p.size(), p) == 0;
         ++it) {
        if (it->first.size() > p.size() && it->second > bestFreq) {
            bestFreq = it->second;
            best = it->first;
        }
    }
    return best;
}

std::string WordPredictor::predictBigram(std::string_view prev,
                                         std::string_view prefix) const {
    if (prev.empty() || prefix.empty()) {
        return {};
    }
    const std::string p = lowerAscii(std::string(prev));
    const std::string pre = lowerAscii(std::string(prefix));
    std::string best;
    int bestFreq = 0;
    auto it = bigrams_.lower_bound({p, ""});
    for (; it != bigrams_.end() && it->first.first == p; ++it) {
        const std::string& w = it->first.second;
        if (w.size() > pre.size() && w.compare(0, pre.size(), pre) == 0 &&
            it->second > bestFreq) {
            bestFreq = it->second;
            best = w;
        }
    }
    return best;
}

std::string WordPredictor::predict(std::string_view prefix,
                                   std::string_view previousWord) const {
    if (prefix.empty()) {
        return {};
    }
    const std::string bi = predictBigram(previousWord, prefix);
    const std::string uni = predictUnigram(prefix);
    if (!bi.empty()) {
        const std::string pl = lowerAscii(std::string(previousWord));
        const int biFreq = bigrams_.count({pl, lowerAscii(bi)})
                               ? bigrams_.at({pl, lowerAscii(bi)})
                               : 0;
        const int uniFreq = wordFreq(lowerAscii(uni));
        // Reference rule: bigram wins if its count*2 >= best unigram count
        // (or there is no unigram).
        if (uni.empty() || biFreq * 2 >= uniFreq) {
            return bi;
        }
    }
    return uni;
}

}  // namespace treemk::core::predict
