#include "treemk/export.hpp"

#include <filesystem>

namespace treemk::core::exportpipeline {

ExportArgs htmlArgs(const std::string& in, const std::string& out,
                    bool mermaid) {
    ExportArgs a;
    a.timeoutSec = 30;
    a.argv = {"pandoc", in, "-o", out, "--standalone", "--mathjax"};
    if (mermaid) {
        a.argv.push_back("--filter");
        a.argv.push_back("mermaid-filter");
    }
    return a;
}

ExportArgs pdfArgs(const std::string& in, const std::string& out,
                   bool mermaid) {
    ExportArgs a;
    a.timeoutSec = 60;
    a.argv = {"pandoc", in};
    if (mermaid) {
        a.argv.push_back("--filter");
        a.argv.push_back("mermaid-filter");
    }
    a.argv.insert(a.argv.end(), {"-o", out, "--pdf-engine=xelatex"});
    return a;
}

ExportArgs docxArgs(const std::string& in, const std::string& out,
                    bool mermaid) {
    ExportArgs a;
    a.timeoutSec = 30;
    a.argv = {"pandoc", in};
    if (mermaid) {
        a.argv.push_back("--filter");
        a.argv.push_back("mermaid-filter");
    }
    a.argv.insert(a.argv.end(), {"-o", out});
    return a;
}

std::string defaultOutput(const std::string& in, const std::string& ext) {
    std::filesystem::path p(in);
    p.replace_extension(ext);
    return p.string();
}

}  // namespace treemk::core::exportpipeline
