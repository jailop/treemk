#pragma once

#include <string>
#include <vector>

// pandoc export argument construction per docs/specs/export.md §2. Pure
// argv building (execution lives in the UI layer); exact match against the
// captured baseline arg lists is asserted in tests.
namespace treemk::core::exportpipeline {

struct ExportArgs {
    std::vector<std::string> argv;  // starts with "pandoc"
    int timeoutSec = 30;
};

// mermaidFilterAvailable = reference's `which mermaid-filter` probe result.
ExportArgs htmlArgs(const std::string& in, const std::string& out,
                    bool mermaidFilterAvailable);
ExportArgs pdfArgs(const std::string& in, const std::string& out,
                   bool mermaidFilterAvailable);
ExportArgs docxArgs(const std::string& in, const std::string& out,
                    bool mermaidFilterAvailable);

// Default output path: same dir, extension swapped (lowercased input ext
// replaced; appends when absent).
std::string defaultOutput(const std::string& in, const std::string& ext);

}  // namespace treemk::core::exportpipeline
