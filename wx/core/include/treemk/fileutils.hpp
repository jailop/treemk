#pragma once

#include <optional>
#include <string>
#include <vector>

namespace treemk::core {

struct FileResult {
    bool success = false;
    std::string error;
};

// UTF-8 text with normalized LF line endings (CRLF/CR -> LF); a leading
// UTF-8 BOM is stripped and reported so writers can preserve it.
std::optional<std::string> readTextFile(const std::string& path,
                                        bool* hadBom = nullptr,
                                        std::string* error = nullptr);

// Atomic write: temp file in the same directory + rename. LF -> CRLF when
// `crlf` (the original file had CRLF). BOM restored when `bom`.
FileResult writeTextFile(const std::string& path, std::string_view text,
                         bool bom = false, bool crlf = false);

// Create file + any missing parent dirs; only when the file does not exist
// (create-on-missing-link flow, docs/specs/links.md §4).
FileResult createFileWithDirectories(const std::string& path,
                                     std::string_view initialContent);

bool ensureDirectoryExists(const std::string& path);

bool fileExists(const std::string& path);
std::string absolutePath(const std::string& path);
std::string parentDir(const std::string& path);
std::string fileName(const std::string& path);
// Name without final extension (completeBaseName): "archive.tar.gz" ->
// "archive.tar" would be wrong for basename matching, so this strips only
// the last ".md"-style suffix: "deep note.md" -> "deep note".
std::string baseName(const std::string& path);
std::string fileSuffix(const std::string& path);  // "md", lowercased, no dot

bool isMarkdownFile(const std::string& path);
bool isImageFile(const std::string& path);

// ASCII-whitespace trim of a UTF-8 string (bytes >= 0x80 kept).
std::string trim(std::string_view s);

// Join path segments with the native separator, skipping empty ones.
std::string joinPath(const std::string& a, const std::string& b);

std::vector<std::string> listSubDirectories(const std::string& path);
std::vector<std::string> listFilesMatching(const std::string& dir,
                                           const std::vector<std::string>& suffixes);

}  // namespace treemk::core
