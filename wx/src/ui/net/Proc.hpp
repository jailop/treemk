#pragma once

#include <functional>
#include <string>
#include <vector>

namespace treemk::ui {

// Run argv to completion on a worker thread (POSIX only; no wx event loop
// involvement in the child). Used by pandoc export (S7.3) with cwd + stderr
// capture. Callback always invoked (on the worker; caller marshals).
struct ProcResult {
    int code = -1;  // exit code; -1 = spawn/timeout failure
    bool timedOut = false;
    std::string err;  // captured stderr
};

void runProc(const std::vector<std::string>& argv, const std::string& cwd,
             int timeoutSec, std::function<void(ProcResult)> done);

}  // namespace treemk::ui
