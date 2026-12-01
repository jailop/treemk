#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

// Word prediction model (plan S6.3; behavior ported from specs + reference:
// unigram prefix completion + bigram context, bigram wins when its count
// >= half the best unigram count). Toolkit-free; linear scans replaced by
// sorted indexes so per-keystory prediction is O(log n).
namespace treemk::core::predict {

class WordPredictor {
public:
    // (Re)train on a corpus text. Words = [A-Za-z]{2,} runs lowercased
    // (reference WORD_BOUNDARY pattern \b[a-zA-Z]{3,}\b is >=3; the old
    // predictUnigram required prefix >= 2 — both kept).
    void train(std::string_view text);

    // Merge another corpus (workspace scan calls train per file).
    // Bigrams across file boundaries are NOT added (reference parity).
    void trainMore(std::string_view text) { trainInto(text, false); }

    // Best suggestion completing `prefix` given the previous word, or "".
    std::string predict(std::string_view prefix,
                        std::string_view previousWord) const;

    std::size_t vocabularySize() const { return words_.size(); }

private:
    struct WordEntry {
        std::string word;  // original-cased best form
        int freq = 0;
    };
    void trainInto(std::string_view text, bool reset);
    std::string predictUnigram(std::string_view prefix) const;
    std::string predictBigram(std::string_view prev,
                              std::string_view prefix) const;
    int wordFreq(const std::string& lowerWord) const;

    std::map<std::string, int> words_;  // lower word -> freq
    std::map<std::pair<std::string, std::string>, int> bigrams_;
    // Sorted by (word, freq) so prefix search is a lower_bound scan.
    std::vector<std::pair<std::string, int>> wordsSorted_;
};

// Word tokenization used by both train and the editor (UTF-8 ASCII words).
std::vector<std::string> tokenizeWords(std::string_view text);

}  // namespace treemk::core::predict
