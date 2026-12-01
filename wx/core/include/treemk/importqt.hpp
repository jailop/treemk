#pragma once

#include <map>
#include <string>
#include <vector>

// One-time Qt-settings import (plan S7.7, D5): the reference app stored
// plain INI at ~/.config/TreeMk/TreeMk.conf via QSettings. Parsing lives in
// core (testable); applying goes through app/Settings (S7 UI side). Keys
// with Qt type markers (ByteArray geometry blobs) are skipped per
// tests/baselines/settings/keys.md importer rules.
namespace treemk::core::importqt {

struct KeyValue {
    std::string key;    // normalized path, e.g. "editor/fontSize"
    std::string value;  // plain string (numbers as text)
};

// Parse QSettings INI text. Handles: [General]/[editor] sections (Qt writes
// groups as sections when keys use '/', plus a leading [General] block whose
// bare keys are top-level), %-escapes (%2F = '/'), quoted values,
// @ByteArray(...) / @Invalid / @DateTime( skip-markers, ; comments.
std::vector<KeyValue> parse(const std::string& iniText);

// Keys the importer must NOT copy (Qt blobs / superseded, keys.md).
bool skipKey(const std::string& key);

}  // namespace treemk::core::importqt
