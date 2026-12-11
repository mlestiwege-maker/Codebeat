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

// Background wake-word listener.
//
// Runs runtime/voice_server.py --plain as a persistent child: the mic
// stream stays open, speech is segmented by VAD in the child, and each
// completed utterance arrives here as one line of text. This daemon then
// applies the wake-word gate and enqueues commands for the GUI to pick up
// (data/processed/standby_queue/). The GUI's built-in listener does the
// same job directly while unlocked; this daemon covers the locked /
// GUI-closed case. (The old implementation invoked voice_recognize.sh
// repeatedly — each call re-probed every audio source, re-recorded a
// fixed window, and reloaded Whisper, spending most of its time deaf,
// and it merged the child's stderr into the transcript pipe.)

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

// Remove everything up to and including the first wake alias, plus any
// leading punctuation/space. Returns the remainder (may be empty when the
// user said only the wake word).
std::string stripWakePrefix(const std::string& transcript, const std::vector<std::string>& aliases) {
    const auto tLower = lower(transcript);
    std::size_t bestPos = std::string::npos;
    std::size_t bestLen = 0;
    for (const auto& alias : aliases) {
        if (alias.empty()) {
            continue;
        }
        const auto pos = tLower.find(alias);
        if (pos != std::string::npos && (bestPos == std::string::npos || pos < bestPos)) {
            bestPos = pos;
            bestLen = alias.size();
        }
    }
    if (bestPos == std::string::npos) {
        return trim(transcript);
    }
    auto rest = trim(transcript.substr(bestPos + bestLen));
    while (!rest.empty() && (rest.front() == ',' || rest.front() == ':' || rest.front() == ';' ||
                             rest.front() == '-' || std::isspace(static_cast<unsigned char>(rest.front())))) {
        rest.erase(rest.begin());
    }
    return trim(rest);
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

std::string resolvePythonBin(const std::filesystem::path& rootDir) {
    const char* envBin = std::getenv("CODEBEAT_PYTHON_BIN");
    if (envBin != nullptr && std::string(envBin).size() > 0) {
        return envBin;
    }
    const auto local = rootDir / ".venv" / "bin" / "python";
    if (::access(local.c_str(), X_OK) == 0) {
        return local.string();
    }
    const auto parent = rootDir.parent_path() / ".venv" / "bin" / "python";
    if (::access(parent.c_str(), X_OK) == 0) {
        return parent.string();
    }
    return "python3";
}

// Fork/exec the streaming recognizer in --plain mode. The child's stdout
// becomes the transcript pipe; its stderr stays attached to ours (log
// file) instead of polluting transcripts. Returns the read fd (or -1) and
// sets childPid.
int startVoiceServer(const std::filesystem::path& rootDir, pid_t& childPid) {
    const auto serverScript = rootDir / "runtime" / "voice_server.py";
    if (!std::filesystem::exists(serverScript)) {
        std::cerr << "codebeat_standby_listener: missing voice server at " << serverScript << "\n";
        return -1;
    }
    const auto pythonBin = resolvePythonBin(rootDir);

    int pipefd[2];
    if (pipe(pipefd) != 0) {
        return -1;
    }
    pid_t pid = fork();
    if (pid == 0) {
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        close(pipefd[1]);
        const auto scriptStr = serverScript.string();
        char* const argv[] = {const_cast<char*>(pythonBin.c_str()),
                              const_cast<char*>(scriptStr.c_str()),
                              const_cast<char*>("--plain"), nullptr};
        execv(pythonBin.c_str(), argv);
        execvp("python3", argv + 1);  // fallback if the venv path is stale
        _exit(127);
    }
    close(pipefd[1]);
    childPid = pid;
    return pipefd[0];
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
    const auto queueDir = rootDir / "data" / "processed" / "standby_queue";
    const auto heartbeatPath = rootDir / "data" / "processed" / "standby_listener.heartbeat";

    std::error_code ec;
    std::filesystem::create_directories((rootDir / "data" / "processed"), ec);
    writeHeartbeat(heartbeatPath, "starting");

    const auto aliases = wakeAliasesFromEnv();
    int wakeWindowSecs = 8;
    if (const char* raw = std::getenv("CODEBEAT_WAKE_WINDOW_SECONDS")) {
        const int parsed = std::atoi(raw);
        if (parsed > 0) {
            wakeWindowSecs = parsed;
        }
    }

    std::chrono::steady_clock::time_point armedUntil{};
    bool armed = false;

    while (g_running.load()) {
        pid_t childPid = -1;
        const int fd = startVoiceServer(rootDir, childPid);
        if (fd < 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1500));
            continue;
        }
        std::cerr << "codebeat_standby_listener: voice server started pid=" << childPid << "\n";
        writeHeartbeat(heartbeatPath, "listening");

        std::string buffer;
        std::array<char, 4096> buf{};
        bool eof = false;
        while (g_running.load() && !eof) {
            const ssize_t n = read(fd, buf.data(), buf.size());
            if (n <= 0) {
                eof = true;
                break;
            }
            buffer.append(buf.data(), static_cast<std::size_t>(n));
            while (true) {
                const auto nl = buffer.find('\n');
                if (nl == std::string::npos) {
                    break;
                }
                const std::string line = trim(buffer.substr(0, nl));
                buffer.erase(0, nl + 1);
                if (line.empty()) {
                    continue;
                }
                const auto now = std::chrono::steady_clock::now();
                if (containsWakeAlias(line, aliases)) {
                    const auto stripped = stripWakePrefix(line, aliases);
                    if (shouldIgnoreCommand(stripped)) {
                        armed = true;
                        armedUntil = now + std::chrono::seconds(wakeWindowSecs);
                        writeHeartbeat(heartbeatPath, "wake_heard");
                        std::cerr << "codebeat_standby_listener: wake word heard, "
                                     "next utterance is the command\n";
                    } else {
                        enqueueCommand(queueDir, stripped);
                        armed = false;
                        writeHeartbeat(heartbeatPath, "queued_command");
                        std::cerr << "codebeat_standby_listener: queued: " << stripped << "\n";
                    }
                } else if (armed && now <= armedUntil) {
                    enqueueCommand(queueDir, line);
                    armed = false;
                    writeHeartbeat(heartbeatPath, "queued_command");
                    std::cerr << "codebeat_standby_listener: queued (armed): " << line << "\n";
                }
                // Otherwise: ambient speech with no wake word — ignore.
            }
        }

        close(fd);
        if (childPid > 0) {
            ::kill(childPid, SIGTERM);
            int status = 0;
            waitpid(childPid, &status, 0);
        }
        if (g_running.load()) {
            std::cerr << "codebeat_standby_listener: voice server ended, restarting\n";
            std::this_thread::sleep_for(std::chrono::milliseconds(1000));
        }
    }

    writeHeartbeat(heartbeatPath, "stopped");
    ::close(lockFd);
    return 0;
}
