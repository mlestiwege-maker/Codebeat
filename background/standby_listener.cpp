#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <fcntl.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {

std::atomic_bool g_running{true};

std::string trim(const std::string& s) {
    auto begin = std::find_if_not(s.begin(), s.end(), [](unsigned char ch) { return std::isspace(ch) != 0; });
    auto rbegin = std::find_if_not(s.rbegin(), s.rend(), [](unsigned char ch) { return std::isspace(ch) != 0; }).base();
    if (begin >= rbegin) {
        return {};
    }
    return std::string(begin, rbegin);
}

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return s;
}

std::string runAndCapture(const std::filesystem::path& scriptPath) {
    if (scriptPath.empty()) {
        return {};
    }

    int pipefd[2];
    if (pipe(pipefd) != 0) {
        return {};
    }

    pid_t pid = fork();
    if (pid == 0) {
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        dup2(pipefd[1], STDERR_FILENO);
        close(pipefd[1]);

        const char* bash = "bash";
        char* const argv[] = {const_cast<char*>(bash), const_cast<char*>("-lc"), const_cast<char*>(scriptPath.c_str()), nullptr};
        execvp(bash, argv);
        _exit(127);
    }

    close(pipefd[1]);

    std::string out;
    std::array<char, 4096> buf{};
    ssize_t n = 0;
    while ((n = read(pipefd[0], buf.data(), buf.size())) > 0) {
        out.append(buf.data(), static_cast<std::size_t>(n));
    }
    close(pipefd[0]);

    int status = 0;
    waitpid(pid, &status, 0);
    if (status != 0) {
        return {};
    }

    return trim(out);
}

std::vector<std::string> splitCsv(const std::string& s) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    std::string tok;
    while (std::getline(ss, tok, ',')) {
        auto t = trim(lower(tok));
        if (!t.empty()) {
            out.push_back(t);
        }
    }
    return out;
}

std::vector<std::string> wakeAliasesFromEnv() {
    const char* raw = std::getenv("CODEBEAT_WAKE_ALIASES");
    if (raw == nullptr || std::string(raw).empty()) {
        return {"codebeat", "hey codebeat", "hello codebeat", "hello friend", "dad's son"};
    }

    auto aliases = splitCsv(raw);
    if (aliases.empty()) {
        return {"codebeat", "hey codebeat", "hello codebeat", "hello friend", "dad's son"};
    }
    return aliases;
}

bool containsWakeAlias(const std::string& transcript, const std::vector<std::string>& aliases) {
    const auto t = lower(trim(transcript));
    if (t.empty()) {
        return false;
    }
    for (const auto& alias : aliases) {
        if (alias.empty()) {
            continue;
        }
        if (t.find(alias) != std::string::npos) {
            return true;
        }
    }
    return false;
}

bool shouldIgnoreCommand(const std::string& cmd) {
    const auto t = lower(trim(cmd));
    return t.empty() || t == "codebeat" || t == "hey codebeat" || t == "hello codebeat" || t == "hello friend";
}

void handleSignal(int) {
    g_running.store(false);
}

std::filesystem::path resolveRoot(const char* argv0) {
    std::error_code ec;
    auto exe = std::filesystem::canonical(std::filesystem::path(argv0), ec);
    if (ec) {
        exe = std::filesystem::absolute(std::filesystem::path(argv0));
    }

    auto dir = exe.parent_path();
    // If launched from build_gui/codebeat_standby_listener -> root is parent of build_gui.
    auto candidate = dir.parent_path();
    if (std::filesystem::exists(candidate / "voice_recognize.sh")) {
        return candidate;
    }
    // Fallback to current working directory.
    return std::filesystem::current_path();
}

int acquireSingletonLock() {
    const char* lockPath = "/tmp/codebeat_standby_listener.lock";
    const int fd = ::open(lockPath, O_CREAT | O_RDWR, 0644);
    if (fd < 0) {
        return -1;
    }
    if (flock(fd, LOCK_EX | LOCK_NB) != 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

void enqueueCommand(const std::filesystem::path& queueDir, const std::string& cmd) {
    std::error_code ec;
    std::filesystem::create_directories(queueDir, ec);

    const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
                         std::chrono::system_clock::now().time_since_epoch())
                         .count();
    const auto tidHash = std::hash<std::thread::id>{}(std::this_thread::get_id());

    const auto filePath = queueDir / ("command_" + std::to_string(now) + "_" + std::to_string(tidHash) + ".txt");
    std::ofstream out(filePath);
    if (!out.is_open()) {
        return;
    }
    out << trim(cmd) << '\n';
}

void writeHeartbeat(const std::filesystem::path& heartbeatPath, const std::string& state) {
    std::ofstream out(heartbeatPath, std::ios::trunc);
    if (!out.is_open()) {
        return;
    }

    const auto now = std::chrono::duration_cast<std::chrono::seconds>(
                         std::chrono::system_clock::now().time_since_epoch())
                         .count();
    out << now << "\n" << state << "\n";
}

} // namespace

int main(int argc, char* argv[]) {
    (void)argc;

    const int lockFd = acquireSingletonLock();
    if (lockFd < 0) {
        std::cerr << "codebeat_standby_listener: already running or lock unavailable\n";
        return 0;
    }

    std::signal(SIGINT, handleSignal);
    std::signal(SIGTERM, handleSignal);

    const auto rootDir = resolveRoot(argv[0]);
    const auto recognizeScript = rootDir / "voice_recognize.sh";
    const auto queueDir = rootDir / "data" / "processed" / "standby_queue";
    const auto heartbeatPath = rootDir / "data" / "processed" / "standby_listener.heartbeat";

    std::error_code ec;
    std::filesystem::create_directories((rootDir / "data" / "processed"), ec);
    writeHeartbeat(heartbeatPath, "starting");

    if (!std::filesystem::exists(recognizeScript)) {
        std::cerr << "codebeat_standby_listener: missing voice script at " << recognizeScript << "\n";
        ::close(lockFd);
        return 1;
    }

    const auto aliases = wakeAliasesFromEnv();

    while (g_running.load()) {
        writeHeartbeat(heartbeatPath, "listening");
        const auto heard = runAndCapture(recognizeScript);
        if (heard.empty()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(350));
            continue;
        }

        if (!containsWakeAlias(heard, aliases)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            continue;
        }

        const auto commandText = runAndCapture(recognizeScript);
        if (shouldIgnoreCommand(commandText)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            continue;
        }

        enqueueCommand(queueDir, commandText);
        writeHeartbeat(heartbeatPath, "queued_command");
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }

    writeHeartbeat(heartbeatPath, "stopped");
    ::close(lockFd);
    return 0;
}
