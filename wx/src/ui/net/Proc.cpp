#include "ui/net/Proc.hpp"

#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <fstream>
#include <sstream>
#include <thread>

namespace treemk::ui {

void runProc(const std::vector<std::string>& argv, const std::string& cwd,
             int timeoutSec, std::function<void(ProcResult)> done) {
    std::thread([argv, cwd, timeoutSec, done]() {
        ProcResult res;
        std::vector<char*> cargv;
        cargv.reserve(argv.size() + 1);
        for (const std::string& a : argv) {
            cargv.push_back(const_cast<char*>(a.c_str()));
        }
        cargv.push_back(nullptr);

        std::string errPath =
            "/tmp/treemk-proc-" + std::to_string(::getpid()) + "-" +
            std::to_string(reinterpret_cast<std::uintptr_t>(&res)) + ".err";
        int errFd = ::open(errPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC,
                           0600);

        pid_t pid = fork();
        if (pid < 0) {
            if (errFd >= 0) {
                close(errFd);
            }
            res.err = "fork failed";
            if (done) {
                done(std::move(res));
            }
            return;
        }
        if (pid == 0) {
            if (!cwd.empty() && chdir(cwd.c_str()) != 0) {
                _exit(126);
            }
            if (errFd >= 0) {
                dup2(errFd, STDERR_FILENO);
                close(errFd);
            }
            int devnull = ::open("/dev/null", O_WRONLY);
            if (devnull >= 0) {
                dup2(devnull, STDOUT_FILENO);
                close(devnull);
            }
            execvp(cargv[0], cargv.data());
            _exit(127);
        }
        if (errFd >= 0) {
            close(errFd);
        }

        for (int tick = 0; tick < timeoutSec * 10; ++tick) {
            int status = 0;
            pid_t r = waitpid(pid, &status, WNOHANG);
            if (r == pid) {
                res.code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        if (res.code == -1 && !res.timedOut) {
            // still running after budget -> terminate
            int status = 0;
            if (waitpid(pid, &status, WNOHANG) == 0) {
                kill(pid, SIGTERM);
                waitpid(pid, &status, 0);
                res.timedOut = true;
            }
        }
        {
            std::ifstream in(errPath);
            std::ostringstream ss;
            ss << in.rdbuf();
            res.err = ss.str();
        }
        std::remove(errPath.c_str());
        if (done) {
            done(std::move(res));
        }
    }).detach();
}

}  // namespace treemk::ui
