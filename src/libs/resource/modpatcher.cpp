/*
 * Copyright (c) 2026 The reone project contributors
 * Copyright (c) 2026 dr-blitz
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "reone/resource/modpatcher.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#endif

#include "reone/resource/modsettings.h"
#include "reone/system/fileutil.h"

namespace reone {

namespace resource {

namespace {

namespace fs = std::filesystem;

constexpr std::size_t kMaxCapturedOutputBytes = 16u * 1024u * 1024u;

bool isWindowsReservedDeviceName(std::string_view name) {
    const std::size_t dot = name.find('.');
    const std::string stem = lowerAscii(std::string(dot == std::string_view::npos ? name : name.substr(0, dot)));
    if (stem == "con" || stem == "prn" || stem == "aux" || stem == "nul") {
        return true;
    }
    if (stem.size() == 4 &&
        (stem.compare(0, 3, "com") == 0 || stem.compare(0, 3, "lpt") == 0) &&
        stem[3] >= '1' && stem[3] <= '9') {
        return true;
    }
    return false;
}

bool isNonSymlinkDirectory(const fs::path &path) {
    std::error_code ec;
    const fs::file_status st = fs::symlink_status(path, ec);
    return !ec && !fs::is_symlink(st) && fs::is_directory(st);
}

std::optional<fs::path> findChildIgnoreCase(const fs::path &dir,
                                          std::string_view lowerTarget,
                                          bool wantDir) {
    if (!isNonSymlinkDirectory(dir)) {
        return std::nullopt;
    }
    std::error_code ec;
    fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec);
    if (ec) {
        return std::nullopt;
    }

    std::vector<fs::path> folded;
    const fs::directory_iterator end;
    while (!ec && it != end) {
        const fs::directory_entry &entry = *it;
        std::error_code stEc;
        const fs::file_status st = entry.symlink_status(stEc);
        if (!stEc && !fs::is_symlink(st)) {
            const bool matchesType = wantDir ? fs::is_directory(st) : fs::is_regular_file(st);
            if (matchesType) {
                const std::string filename = entry.path().filename().u8string();
                if (filename == lowerTarget) {
                    return entry.path();
                }
                if (lowerAscii(filename) == lowerTarget) {
                    folded.push_back(entry.path());
                }
            }
        }
        it.increment(ec);
    }
    if (folded.empty()) {
        return std::nullopt;
    }
    std::sort(folded.begin(), folded.end());
    return folded.front();
}

bool isSafeRelativeSubpath(const fs::path &rel) {
    if (rel.empty() || rel.is_absolute() || rel.has_root_name() || rel.has_root_directory()) {
        return false;
    }
    for (const fs::path &part : rel) {
        if (!isSafePathComponent(part.u8string())) {
            return false;
        }
    }
    return true;
}

bool hashFileFnv1a(const fs::path &filePath, uint64_t &outHash, std::string &outError) {
    std::ifstream in(filePath, std::ios::binary);
    if (!in) {
        outError = "Failed to open file for hashing: " + filePath.u8string();
        return false;
    }

    constexpr uint64_t kFnvOffsetBasis = 14695981039346656037ULL;
    constexpr uint64_t kFnvPrime = 1099511628211ULL;
    uint64_t hash = kFnvOffsetBasis;
    uint64_t totalBytes = 0;

    std::array<char, 65536> buffer {};
    while (in) {
        in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        const std::streamsize count = in.gcount();
        if (count <= 0) {
            break;
        }
        for (std::streamsize i = 0; i < count; ++i) {
            hash ^= static_cast<uint8_t>(buffer[static_cast<std::size_t>(i)]);
            hash *= kFnvPrime;
        }
        totalBytes += static_cast<uint64_t>(count);
    }
    if (in.bad()) {
        outError = "I/O error while hashing file: " + filePath.u8string();
        return false;
    }

    for (unsigned i = 0; i < 8; ++i) {
        hash ^= (totalBytes >> (i * 8u)) & 0xffULL;
        hash *= kFnvPrime;
    }
    outHash = hash;
    return true;
}

bool copyRegularFile(const fs::path &src, const fs::path &dst, std::string &outError) {
    std::error_code ec;
    const fs::path parent = dst.parent_path();
    if (!parent.empty()) {
        fs::create_directories(parent, ec);
        if (ec) {
            outError = "Failed to create directory '" + parent.u8string() + "': " + ec.message();
            return false;
        }
    }
    fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
    if (ec) {
        outError = "Failed to copy '" + src.u8string() + "' to '" + dst.u8string() + "': " + ec.message();
        return false;
    }
    return true;
}

void makeWritableRecursive(const fs::path &root) {
    std::error_code ec;
    const fs::file_status rootSt = fs::symlink_status(root, ec);
    if (ec || rootSt.type() == fs::file_type::not_found || fs::is_symlink(rootSt)) {
        return;
    }
    fs::permissions(root,
                    fs::perms::owner_write | fs::perms::group_write,
                    fs::perm_options::add | fs::perm_options::nofollow,
                    ec);
    if (!fs::is_directory(rootSt)) {
        return;
    }
    std::error_code itEc;
    fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, itEc);
    const fs::recursive_directory_iterator end;
    while (!itEc && it != end) {
        std::error_code stEc;
        const fs::file_status st = it->symlink_status(stEc);
        if (!stEc && !fs::is_symlink(st)) {
            std::error_code permEc;
            fs::permissions(it->path(),
                            fs::perms::owner_write | fs::perms::group_write,
                            fs::perm_options::add | fs::perm_options::nofollow,
                            permEc);
        }
        it.increment(itEc);
    }
}

void removeAllWritable(const fs::path &root) {
    if (root.empty()) {
        return;
    }
    makeWritableRecursive(root);
    std::error_code ec;
    fs::remove_all(root, ec);
}

class StagingDirGuard {
public:
    explicit StagingDirGuard(fs::path path) :
        _path(std::move(path)) {
    }

    ~StagingDirGuard() {
        removeAllWritable(_path);
    }

    StagingDirGuard(const StagingDirGuard &) = delete;
    StagingDirGuard &operator=(const StagingDirGuard &) = delete;

private:
    fs::path _path;
};

fs::path createUniqueStagingDir(std::string &outError) {
    static std::atomic<uint64_t> counter {0};
    std::error_code ec;
    const fs::path tempRoot = fs::temp_directory_path(ec);
    if (ec || tempRoot.empty()) {
        outError = "Failed to locate temporary directory: " + (ec ? ec.message() : "empty path");
        return {};
    }

    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    for (int attempt = 0; attempt < 32; ++attempt) {
        ec.clear();
        const uint64_t seq = ++counter;
        const fs::path candidate = tempRoot /
            ("kotor-modern-patcher-" + std::to_string(stamp) + "-" + std::to_string(seq));
        if (fs::create_directories(candidate, ec) && !ec) {
            return candidate;
        }
    }
    outError = "Failed to create unique staging directory under " + tempRoot.u8string() +
               (ec ? ": " + ec.message() : "");
    return {};
}

void appendOutputCapped(std::string &dst, const char *data, std::size_t size) {
    if (size == 0 || dst.size() >= kMaxCapturedOutputBytes) {
        return;
    }
    const std::size_t remaining = kMaxCapturedOutputBytes - dst.size();
    dst.append(data, std::min(size, remaining));
}

#ifdef _WIN32

class HandleGuard {
public:
    explicit HandleGuard(HANDLE handle = nullptr) :
        _handle(handle) {
    }

    ~HandleGuard() {
        reset();
    }

    HandleGuard(const HandleGuard &) = delete;
    HandleGuard &operator=(const HandleGuard &) = delete;

    HANDLE get() const { return _handle; }

    bool valid() const {
        return _handle != nullptr && _handle != INVALID_HANDLE_VALUE;
    }

    HANDLE release() {
        HANDLE h = _handle;
        _handle = nullptr;
        return h;
    }

    void reset(HANDLE next = nullptr) {
        if (valid()) {
            CloseHandle(_handle);
        }
        _handle = next;
    }

private:
    HANDLE _handle {nullptr};
};

std::wstring multiByteToWide(std::string_view text, UINT codePage, DWORD flags) {
    if (text.empty()) {
        return {};
    }
    const int needed = MultiByteToWideChar(
        codePage, flags, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring wide(static_cast<std::size_t>(needed), L'\0');
    if (MultiByteToWideChar(
            codePage, flags, text.data(), static_cast<int>(text.size()), wide.data(), needed) <= 0) {
        return {};
    }
    return wide;
}

std::wstring utf8ToWideWithFallback(std::string_view text) {
    if (text.empty()) {
        return {};
    }
    std::wstring wide = multiByteToWide(text, CP_UTF8, MB_ERR_INVALID_CHARS);
    if (!wide.empty()) {
        return wide;
    }
    return multiByteToWide(text, CP_ACP, 0);
}

void appendQuotedWin32Arg(std::wstring_view arg, std::wstring &out) {
    if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring_view::npos) {
        out.append(arg);
        return;
    }
    out.push_back(L'"');
    for (std::size_t i = 0; i < arg.size(); ++i) {
        std::size_t backslashes = 0;
        while (i < arg.size() && arg[i] == L'\\') {
            ++backslashes;
            ++i;
        }
        if (i == arg.size()) {
            out.append(backslashes * 2, L'\\');
            break;
        }
        if (arg[i] == L'"') {
            out.append(backslashes * 2 + 1, L'\\');
            out.push_back(L'"');
        } else {
            out.append(backslashes, L'\\');
            out.push_back(arg[i]);
        }
    }
    out.push_back(L'"');
}

std::wstring buildWin32CommandLine(const fs::path &exe, const std::vector<std::string> &args) {
    std::wstring cmdLine;
    appendQuotedWin32Arg(exe.wstring(), cmdLine);
    for (const std::string &arg : args) {
        cmdLine.push_back(L' ');
        appendQuotedWin32Arg(utf8ToWideWithFallback(arg), cmdLine);
    }
    return cmdLine;
}

std::string formatWin32Error(DWORD code) {
    LPSTR msgBuf = nullptr;
    const DWORD len = FormatMessageA(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr,
        code,
        MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        reinterpret_cast<LPSTR>(&msgBuf),
        0,
        nullptr);
    std::string msg = len > 0 && msgBuf ? std::string(msgBuf, len) : ("Win32 error " + std::to_string(code));
    if (msgBuf) {
        LocalFree(msgBuf);
    }
    while (!msg.empty() && (msg.back() == '\r' || msg.back() == '\n' || msg.back() == ' ')) {
        msg.pop_back();
    }
    return msg;
}

void drainPipeAvailable(HANDLE readPipe, std::string &output, bool &pipeBroken) {
    std::array<char, 4096> buf {};
    while (!pipeBroken) {
        DWORD available = 0;
        if (!PeekNamedPipe(readPipe, nullptr, 0, nullptr, &available, nullptr)) {
            if (GetLastError() == ERROR_BROKEN_PIPE) {
                pipeBroken = true;
            }
            break;
        }
        if (available == 0) {
            break;
        }
        const DWORD toRead = std::min<DWORD>(available, static_cast<DWORD>(buf.size()));
        DWORD bytesRead = 0;
        if (!ReadFile(readPipe, buf.data(), toRead, &bytesRead, nullptr) || bytesRead == 0) {
            if (GetLastError() == ERROR_BROKEN_PIPE) {
                pipeBroken = true;
            }
            break;
        }
        appendOutputCapped(output, buf.data(), bytesRead);
    }
}

#endif // _WIN32

} // namespace

bool isValidModFolderName(std::string_view name) {
    if (!isSafePathComponent(name)) {
        return false;
    }
    if (name.back() == ' ' || name.back() == '.') {
        return false;
    }
    return !isWindowsReservedDeviceName(name);
}

std::optional<fs::path> detectTslPatchData(const fs::path &sourceDir) {
    if (!isNonSymlinkDirectory(sourceDir)) {
        return std::nullopt;
    }

    fs::path normalized = sourceDir.lexically_normal();
    if (normalized.filename().empty() && normalized.has_parent_path() &&
        normalized.parent_path() != normalized) {
        normalized = normalized.parent_path();
    }

    const std::string selfName = lowerAscii(normalized.filename().u8string());
    const std::string parentName = normalized.has_parent_path()
        ? lowerAscii(normalized.parent_path().filename().u8string())
        : std::string {};

    if ((selfName == "tslpatchdata" || parentName == "tslpatchdata") &&
        findChildIgnoreCase(normalized, "changes.ini", false).has_value()) {
        return normalized;
    }

    const auto sub = findChildIgnoreCase(normalized, "tslpatchdata", true);
    if (sub && findChildIgnoreCase(*sub, "changes.ini", false).has_value()) {
        return sub;
    }
    return std::nullopt;
}

std::vector<std::string> buildHoloPatcherArgs(const fs::path &stagingGameDir,
                                              const fs::path &tslPatchDataDir) {
    return {
        "--game-dir",
        stagingGameDir.u8string(),
        "--tslpatchdata",
        tslPatchDataDir.u8string(),
        "--install"
    };
}

bool stageBaselineForPatcher(const fs::path &gameDir,
                             const fs::path &stagingGameDir,
                             std::unordered_map<std::string, uint64_t> &outBaselineHashes,
                             std::string &outError) {
    outBaselineHashes.clear();
    outError.clear();

    if (!isNonSymlinkDirectory(gameDir)) {
        outError = "Game directory does not exist: " + gameDir.u8string();
        return false;
    }

    const auto chitinSrc = findChildIgnoreCase(gameDir, "chitin.key", false);
    if (!chitinSrc) {
        outError = "Required chitin.key not found in game directory: " + gameDir.u8string();
        return false;
    }

    const bool hasStreamWaves = findChildIgnoreCase(gameDir, "streamwaves", true).has_value();
    const bool hasStreamVoice = findChildIgnoreCase(gameDir, "streamvoice", true).has_value();

    std::error_code ec;
    fs::create_directories(stagingGameDir, ec);
    if (ec) {
        outError = "Failed to create staging directory '" + stagingGameDir.u8string() + "': " + ec.message();
        return false;
    }
    fs::create_directories(stagingGameDir / "override", ec);
    if (ec) {
        outError = "Failed to create staging override directory: " + ec.message();
        return false;
    }
    fs::create_directories(stagingGameDir / "modules", ec);
    if (ec) {
        outError = "Failed to create staging modules directory: " + ec.message();
        return false;
    }

    if (hasStreamVoice && !hasStreamWaves) {
        fs::create_directories(stagingGameDir / "streamvoice", ec);
    } else if (hasStreamWaves && !hasStreamVoice) {
        fs::create_directories(stagingGameDir / "streamwaves", ec);
    }
    if (ec) {
        outError = "Failed to create staging voice marker directory: " + ec.message();
        return false;
    }

    const std::array<std::string_view, 3> seedNames {"chitin.key", "dialog.tlk", "patch.erf"};
    for (const std::string_view seedName : seedNames) {
        const auto src = findChildIgnoreCase(gameDir, seedName, false);
        if (!src) {
            continue;
        }
        const fs::path dst = stagingGameDir / seedName;
        if (!copyRegularFile(*src, dst, outError)) {
            outBaselineHashes.clear();
            return false;
        }
        std::error_code permEc;
        fs::permissions(dst, fs::perms::owner_write, fs::perm_options::add, permEc);
        uint64_t hash = 0;
        if (!hashFileFnv1a(dst, hash, outError)) {
            outBaselineHashes.clear();
            return false;
        }
        outBaselineHashes.emplace(std::string(seedName), hash);
    }

    return true;
}

std::size_t collectPatchedOverlay(const fs::path &stagingGameDir,
                                  const std::unordered_map<std::string, uint64_t> &baselineHashes,
                                  const fs::path &targetModDir,
                                  std::string &outError,
                                  bool *outRequiresTierALayering) {
    outError.clear();
    if (outRequiresTierALayering) {
        *outRequiresTierALayering = false;
    }

    if (!isNonSymlinkDirectory(stagingGameDir)) {
        outError = "Staging directory does not exist: " + stagingGameDir.u8string();
        return 0;
    }

    std::error_code ec;
    fs::create_directories(targetModDir, ec);
    if (ec) {
        outError = "Failed to create target mod directory '" + targetModDir.u8string() + "': " + ec.message();
        return 0;
    }

    std::size_t written = 0;

    if (const auto overrideDir = findChildIgnoreCase(stagingGameDir, "override", true)) {
        fs::recursive_directory_iterator it(*overrideDir, fs::directory_options::skip_permission_denied, ec);
        const fs::recursive_directory_iterator end;
        while (!ec && it != end) {
            const fs::directory_entry &entry = *it;
            std::error_code stEc;
            const fs::file_status st = entry.symlink_status(stEc);
            if (!stEc && !fs::is_symlink(st) && fs::is_regular_file(st)) {
                const fs::path rel = entry.path().lexically_relative(*overrideDir);
                if (!isSafeRelativeSubpath(rel)) {
                    outError = "Unsafe relative path in staging override: " + rel.u8string();
                    return 0;
                }
                if (!copyRegularFile(entry.path(), targetModDir / rel, outError)) {
                    return 0;
                }
                ++written;
            }
            it.increment(ec);
        }
        if (ec) {
            outError = "Failed to enumerate staging override directory: " + ec.message();
            return 0;
        }
    }

    if (const auto dialogTlk = findChildIgnoreCase(stagingGameDir, "dialog.tlk", false)) {
        uint64_t currentHash = 0;
        if (!hashFileFnv1a(*dialogTlk, currentHash, outError)) {
            return 0;
        }
        const auto baseIt = baselineHashes.find("dialog.tlk");
        if (baseIt == baselineHashes.end() || baseIt->second != currentHash) {
            if (!copyRegularFile(*dialogTlk, targetModDir / "dialog.tlk", outError)) {
                return 0;
            }
            if (outRequiresTierALayering) {
                *outRequiresTierALayering = true;
            }
            ++written;
        }
    }

    if (const auto modulesDir = findChildIgnoreCase(stagingGameDir, "modules", true)) {
        fs::recursive_directory_iterator it(*modulesDir, fs::directory_options::skip_permission_denied, ec);
        const fs::recursive_directory_iterator end;
        while (!ec && it != end) {
            const fs::directory_entry &entry = *it;
            std::error_code stEc;
            const fs::file_status st = entry.symlink_status(stEc);
            if (!stEc && !fs::is_symlink(st) && fs::is_regular_file(st)) {
                const fs::path rel = entry.path().lexically_relative(*modulesDir);
                if (!isSafeRelativeSubpath(rel)) {
                    outError = "Unsafe relative path in staging modules: " + rel.u8string();
                    return 0;
                }
                uint64_t currentHash = 0;
                if (!hashFileFnv1a(entry.path(), currentHash, outError)) {
                    return 0;
                }
                const std::string key = "modules/" + lowerAscii(rel.generic_u8string());
                const auto baseIt = baselineHashes.find(key);
                if (baseIt == baselineHashes.end() || baseIt->second != currentHash) {
                    if (!copyRegularFile(entry.path(), targetModDir / "modules" / rel, outError)) {
                        return 0;
                    }
                    if (outRequiresTierALayering) {
                        *outRequiresTierALayering = true;
                    }
                    ++written;
                }
            }
            it.increment(ec);
        }
        if (ec) {
            outError = "Failed to enumerate staging modules directory: " + ec.message();
            return 0;
        }
    }

    return written;
}

PatchProcessResult runPatcherProcess(const fs::path &exe,
                                     const std::vector<std::string> &args,
                                     int timeoutMs) {
    PatchProcessResult result;

    std::error_code ec;
    if (exe.empty() || !fs::is_regular_file(exe, ec)) {
        result.error = "Patcher executable does not exist: " + exe.u8string();
        return result;
    }

    const auto timeoutDuration = std::chrono::milliseconds(std::max(0, timeoutMs));

#ifdef _WIN32
    SECURITY_ATTRIBUTES sa {};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    sa.lpSecurityDescriptor = nullptr;

    HANDLE rawReadPipe = nullptr;
    HANDLE rawWritePipe = nullptr;
    if (!CreatePipe(&rawReadPipe, &rawWritePipe, &sa, 0)) {
        result.error = "CreatePipe failed: " + formatWin32Error(GetLastError());
        return result;
    }
    HandleGuard readPipe(rawReadPipe);
    HandleGuard writePipe(rawWritePipe);

    if (!SetHandleInformation(readPipe.get(), HANDLE_FLAG_INHERIT, 0)) {
        result.error = "SetHandleInformation failed: " + formatWin32Error(GetLastError());
        return result;
    }

    HandleGuard nulIn(CreateFileW(
        L"NUL",
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        &sa,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr));

    STARTUPINFOW si {};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdInput = nulIn.valid() ? nulIn.get() : INVALID_HANDLE_VALUE;
    si.hStdOutput = writePipe.get();
    si.hStdError = writePipe.get();

    std::wstring cmdLine = buildWin32CommandLine(exe, args);
    PROCESS_INFORMATION pi {};
    const BOOL created = CreateProcessW(
        exe.c_str(),
        cmdLine.data(),
        nullptr,
        nullptr,
        TRUE,
        CREATE_NO_WINDOW,
        nullptr,
        nullptr,
        &si,
        &pi);

    writePipe.reset();
    nulIn.reset();

    if (!created) {
        result.error = "CreateProcessW failed: " + formatWin32Error(GetLastError());
        return result;
    }

    HandleGuard procHandle(pi.hProcess);
    HandleGuard threadHandle(pi.hThread);
    threadHandle.reset();

    result.launched = true;
    const auto deadline = std::chrono::steady_clock::now() + timeoutDuration;
    bool pipeBroken = false;

    for (;;) {
        drainPipeAvailable(readPipe.get(), result.output, pipeBroken);

        const DWORD waitNow = WaitForSingleObject(procHandle.get(), 0);
        if (waitNow == WAIT_OBJECT_0) {
            break;
        }

        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) {
            result.timedOut = true;
            TerminateProcess(procHandle.get(), 1);
            WaitForSingleObject(procHandle.get(), 2000);
            result.error = "Patcher process timed out after " + std::to_string(timeoutDuration.count()) + " ms";
            break;
        }

        const auto remainingMs = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count();
        const DWORD sliceMs = static_cast<DWORD>(std::min<long long>(15, std::max<long long>(1, remainingMs)));
        if (WaitForSingleObject(procHandle.get(), sliceMs) == WAIT_OBJECT_0) {
            break;
        }
    }

    drainPipeAvailable(readPipe.get(), result.output, pipeBroken);

    if (!result.timedOut) {
        DWORD exitCode = 0;
        if (GetExitCodeProcess(procHandle.get(), &exitCode)) {
            result.exitCode = static_cast<int>(exitCode);
        } else {
            result.error = "GetExitCodeProcess failed: " + formatWin32Error(GetLastError());
        }
    }
#else
    int pipeFds[2] {-1, -1};
    if (pipe(pipeFds) != 0) {
        result.error = std::string("pipe failed: ") + std::strerror(errno);
        return result;
    }
    fcntl(pipeFds[0], F_SETFD, FD_CLOEXEC);
    fcntl(pipeFds[1], F_SETFD, FD_CLOEXEC);

    const std::string exeStr = exe.string();
    std::vector<std::string> argCopies = args;
    std::vector<char *> argv;
    argv.reserve(argCopies.size() + 2);
    argv.push_back(const_cast<char *>(exeStr.c_str()));
    for (std::string &arg : argCopies) {
        argv.push_back(const_cast<char *>(arg.c_str()));
    }
    argv.push_back(nullptr);

    const pid_t pid = fork();
    if (pid < 0) {
        const int err = errno;
        close(pipeFds[0]);
        close(pipeFds[1]);
        result.error = std::string("fork failed: ") + std::strerror(err);
        return result;
    }

    if (pid == 0) {
        const int devNull = open("/dev/null", O_RDONLY);
        if (devNull < 0) {
            _exit(127);
        }
        if (devNull != STDIN_FILENO) {
            dup2(devNull, STDIN_FILENO);
        }
        dup2(pipeFds[1], STDOUT_FILENO);
        dup2(pipeFds[1], STDERR_FILENO);
        if (devNull > STDERR_FILENO) {
            close(devNull);
        }
        if (pipeFds[0] > STDERR_FILENO) {
            close(pipeFds[0]);
        }
        if (pipeFds[1] > STDERR_FILENO) {
            close(pipeFds[1]);
        }
        execv(exeStr.c_str(), argv.data());
        _exit(127);
    }

    close(pipeFds[1]);
    result.launched = true;

    const auto deadline = std::chrono::steady_clock::now() + timeoutDuration;
    bool eof = false;
    std::array<char, 4096> buf {};

    while (!eof) {
        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) {
            result.timedOut = true;
            kill(pid, SIGKILL);
            result.error = "Patcher process timed out after " + std::to_string(timeoutDuration.count()) + " ms";
            break;
        }
        const int waitMs = static_cast<int>(std::min<long long>(
            15,
            std::max<long long>(1, std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count())));
        struct pollfd pfd {};
        pfd.fd = pipeFds[0];
        pfd.events = POLLIN;
        const int ready = poll(&pfd, 1, waitMs);
        if (ready > 0) {
            const ssize_t n = read(pipeFds[0], buf.data(), buf.size());
            if (n > 0) {
                appendOutputCapped(result.output, buf.data(), static_cast<std::size_t>(n));
            } else if (n == 0) {
                eof = true;
            } else if (errno != EINTR) {
                eof = true;
            }
        } else if (ready < 0 && errno != EINTR) {
            break;
        }
    }

    close(pipeFds[0]);

    int status = 0;
    bool reaped = false;
    if (result.timedOut) {
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
        }
        reaped = true;
    } else {
        for (;;) {
            const pid_t w = waitpid(pid, &status, WNOHANG);
            if (w == pid) {
                reaped = true;
                break;
            }
            if (w < 0) {
                if (errno == EINTR) {
                    continue;
                }
                result.error = std::string("waitpid failed: ") + std::strerror(errno);
                break;
            }
            if (std::chrono::steady_clock::now() >= deadline) {
                result.timedOut = true;
                kill(pid, SIGKILL);
                result.error = "Patcher process timed out after " + std::to_string(timeoutDuration.count()) + " ms";
                while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
                }
                reaped = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    if (reaped && !result.timedOut) {
        if (WIFEXITED(status)) {
            result.exitCode = WEXITSTATUS(status);
        } else if (WIFSIGNALED(status)) {
            result.exitCode = 128 + WTERMSIG(status);
        }
    }
#endif

    return result;
}

ModPatchResult runModPatcher(const ModPatchRequest &request) {
    ModPatchResult result;

    if (!isValidModFolderName(request.targetModName)) {
        result.error = "Invalid target mod folder name: '" + request.targetModName + "'";
        return result;
    }

    std::error_code ec;
    if (request.patcherExe.empty() || !fs::is_regular_file(request.patcherExe, ec)) {
        result.error = "Patcher executable not found: " + request.patcherExe.u8string();
        return result;
    }

    const auto tslPatchData = detectTslPatchData(request.modSourceDir);
    if (!tslPatchData) {
        result.error = "No TSLPatchData (changes.ini) found in: " + request.modSourceDir.u8string();
        return result;
    }

    if (!isNonSymlinkDirectory(request.gameDir) ||
        !findChildIgnoreCase(request.gameDir, "chitin.key", false).has_value()) {
        result.error = "Invalid game directory (missing chitin.key): " + request.gameDir.u8string();
        return result;
    }

    if (request.modsRoot.empty()) {
        result.error = "Mods root directory is empty";
        return result;
    }

    const fs::path targetModDir = request.modsRoot / fs::u8path(request.targetModName);
    result.outputModDir = targetModDir;

    ec.clear();
    const fs::file_status existingStatus = fs::symlink_status(targetModDir, ec);
    if (ec && ec != std::errc::no_such_file_or_directory) {
        result.error = "Failed to inspect target mod directory '" + targetModDir.u8string() + "': " + ec.message();
        return result;
    }
    if (existingStatus.type() != fs::file_type::not_found) {
        result.error = "Target mod directory already exists: " + targetModDir.u8string();
        return result;
    }

    std::string stageError;
    const fs::path stagingDir = createUniqueStagingDir(stageError);
    if (stagingDir.empty()) {
        result.error = stageError;
        return result;
    }
    StagingDirGuard stagingGuard(stagingDir);

    std::unordered_map<std::string, uint64_t> baselineHashes;
    if (!stageBaselineForPatcher(request.gameDir, stagingDir, baselineHashes, stageError)) {
        result.error = stageError;
        return result;
    }

    const std::vector<std::string> args = buildHoloPatcherArgs(stagingDir, *tslPatchData);
    const PatchProcessResult proc = runPatcherProcess(request.patcherExe, args, request.timeoutMs);
    result.exitCode = proc.exitCode;
    result.outputLog = proc.output;
    if (!proc.launched || proc.timedOut || proc.exitCode != 0) {
        result.error = proc.error.empty()
            ? ("Patcher exited with code " + std::to_string(proc.exitCode))
            : proc.error;
        return result;
    }

    std::string collectError;
    bool requiresTierALayering = false;
    const std::size_t extracted = collectPatchedOverlay(
        stagingDir, baselineHashes, targetModDir, collectError, &requiresTierALayering);
    if (!collectError.empty() || extracted == 0) {
        removeAllWritable(targetModDir);
        result.error = !collectError.empty()
            ? collectError
            : "Patcher completed without producing any mod files";
        return result;
    }

    result.ok = true;
    result.extractedFiles = extracted;
    result.extractedRequiresTierALayering = requiresTierALayering;
    return result;
}

} // namespace resource

} // namespace reone
