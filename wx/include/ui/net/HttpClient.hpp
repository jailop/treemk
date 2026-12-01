#pragma once

#include <wx/window.h>

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace treemk::ui {

// Async HTTP via the curl binary (runtime-as-tool, like pandoc/node — no
// library link; plan §6.4 replaces the reference's QEventLoop sync hack).
// Worker threads exchange PLAIN BYTES only (no wxString off the UI thread);
// results are marshalled back with wxWindow::CallAfter. Dropped silently if
// the owner is destroyed.
struct HttpResponse {
    long status = 0;
    std::string body;   // raw bytes (utf8 json typically)
    std::string error;  // transport error text ("" = none)
    bool ok() const { return error.empty() && status >= 200 && status < 300; }
};

class HttpClient {
public:
    using Callback = std::function<void(HttpResponse)>;

    explicit HttpClient(wxWindow* owner);
    ~HttpClient();  // drops any in-flight callbacks

    void postJson(const std::string& url, const std::string& jsonBody,
                  const std::string& bearer, int timeoutSec, Callback cb);
    void get(const std::string& url, int timeoutSec, Callback cb);

    static bool available();  // curl on PATH

private:
    void run(std::vector<std::string> argv, const std::string* requestBody,
             int timeoutSec, Callback cb);

    wxWindow* m_owner;
    std::shared_ptr<std::atomic<bool>> m_alive;
};

}  // namespace treemk::ui
