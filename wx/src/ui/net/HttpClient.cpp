#include "ui/net/HttpClient.hpp"

#include <wx/filename.h>
#include <wx/stdpaths.h>
#include <wx/utils.h>

#include <cstdlib>
#include <thread>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sys/wait.h>
#include <unistd.h>

namespace fs = std::filesystem;

namespace treemk::ui {
namespace {

// Run argv to completion off the UI thread. If stdinData != nullptr it is
// written to the child's stdin. Captures stdout via a temp file. Returns
// exit code (-1 on spawn failure). Pure POSIX: no wx objects touched.
int runCapture(const std::vector<std::string>& argv,
               const std::string* stdinData, const std::string& outPath,
               int timeoutSec) {
    std::vector<char*> cargv;
    cargv.reserve(argv.size() + 1);
    for (const std::string& a : argv) {
        cargv.push_back(const_cast<char*>(a.c_str()));
    }
    cargv.push_back(nullptr);

    int inPipe[2] = {-1, -1};
    if (stdinData && pipe(inPipe) != 0) {
        return -1;
    }
    pid_t pid = fork();
    if (pid < 0) {
        return -1;
    }
    if (pid == 0) {
        if (stdinData) {
            close(inPipe[1]);
            dup2(inPipe[0], STDIN_FILENO);
            close(inPipe[0]);
        }
        int out = ::open(outPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (out >= 0) {
            dup2(out, STDOUT_FILENO);
            close(out);
        }
        int devnull = ::open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            dup2(devnull, STDERR_FILENO);
            close(devnull);
        }
        execvp(cargv[0], cargv.data());
        _exit(127);
    }
    // parent
    if (stdinData) {
        close(inPipe[0]);
        ssize_t written = 0;
        const char* data = stdinData->data();
        size_t left = stdinData->size();
        while (left > 0) {
            ssize_t n = write(inPipe[1], data + written, left);
            if (n <= 0) {
                break;
            }
            written += n;
            left -= static_cast<size_t>(n);
        }
        close(inPipe[1]);
    }
    // Bounded wait: SIGTERM after timeoutSec, then reap.
    for (int waited = 0; waited < timeoutSec * 10; ++waited) {
        int status = 0;
        pid_t r = waitpid(pid, &status, WNOHANG);
        if (r == pid) {
            return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        }
        usleep(100 * 1000);
    }
    kill(pid, SIGTERM);
    int status = 0;
    waitpid(pid, &status, 0);
    return -1;  // timed out
}

std::string readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return {};
    }
    std::string s;
    in.seekg(0, std::ios::end);
    s.resize(static_cast<size_t>(in.tellg()));
    in.seekg(0, std::ios::beg);
    in.read(s.data(), static_cast<std::streamsize>(s.size()));
    return s;
}

}  // namespace

HttpClient::HttpClient(wxWindow* owner) : m_owner(owner) {
    m_alive = std::make_shared<std::atomic<bool>>(true);
}

HttpClient::~HttpClient() {
    m_alive->store(false);
}

bool HttpClient::available() {
    // curl on PATH (stat-based; thread-safe, no wxExecute).
    const wxString path = wxGetenv("PATH");
    for (const wxString& dir : wxSplit(path, ':')) {
        if (dir.empty()) {
            continue;
        }
        wxFileName f(dir + "/curl");
        if (f.FileExists() && f.IsFileExecutable()) {
            return true;
        }
    }
    return false;
}

void HttpClient::postJson(const std::string& url, const std::string& jsonBody,
                          const std::string& bearer, int timeoutSec,
                          Callback cb) {
    std::vector<std::string> argv{"curl", "-s",   "-S",     "-X",  "POST",
                                  "-w",   "\\n%{http_code}",  "-m",
                                  std::to_string(timeoutSec), "-H",
                                  "Content-Type: application/json",
                                  "--data-binary", "@"};
    if (!bearer.empty()) {
        argv.insert(argv.begin() + 2, "-H");
        argv.insert(argv.begin() + 3, "Authorization: Bearer " + bearer);
    }
    argv.push_back(url);
    run(argv, &jsonBody, timeoutSec + 2, std::move(cb));
}

void HttpClient::get(const std::string& url, int timeoutSec, Callback cb) {
    std::vector<std::string> argv{"curl", "-s", "-S", "-w", "\\n%{http_code}",
                                  "-m",   std::to_string(timeoutSec), url};
    run(argv, nullptr, timeoutSec + 2, std::move(cb));
}

void HttpClient::run(std::vector<std::string> argv,
                     const std::string* requestBody, int timeoutSec,
                     Callback cb) {
    std::string body = requestBody ? *requestBody : std::string();
    std::shared_ptr<std::atomic<bool>> alive = m_alive;
    wxWindow* owner = m_owner;
    std::string tmpOut =
        (fs::temp_directory_path() /
         ("treemk-http-" + std::to_string(::getpid()) + "-" +
          std::to_string(reinterpret_cast<uintptr_t>(&body)) + ".out"))
            .string();

    // curl --data-binary @- reads stdin; adjust argv marker '@' -> '@-'.
    for (std::string& a : argv) {
        if (a == "@") {
            a = "@-";
        }
    }

    std::thread([argv, body, hasBody = requestBody != nullptr, tmpOut,
                 timeoutSec, alive, owner, cb]() {
        HttpResponse resp;
        int rc = runCapture(argv, hasBody ? &body : nullptr, tmpOut,
                            timeoutSec);
        std::string raw = readFile(tmpOut);
        std::remove(tmpOut.c_str());
        if (rc == -1) {
            resp.error = "request failed or timed out";
        } else {
            // status = last numeric line from -w
            std::size_t nl = raw.find_last_of('\n');
            if (nl != std::string::npos) {
                std::string code = raw.substr(nl + 1);
                while (!code.empty() &&
                       (code.back() == '\r' || code.back() == '\n')) {
                    code.pop_back();
                }
                resp.status = std::strtol(code.c_str(), nullptr, 10);
                resp.body = raw.substr(0, nl);
            } else {
                resp.body = raw;
                resp.status = rc == 0 ? 200 : 0;
                if (rc != 0) {
                    resp.error = "curl exit " + std::to_string(rc);
                }
            }
        }
        if (alive->load() && owner && cb) {
            owner->CallAfter([alive, cb, resp]() {
                if (alive->load()) {
                    cb(resp);
                }
            });
        }
    }).detach();
}

}  // namespace treemk::ui
