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

#include <gtest/gtest.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <filesystem>
#include <fstream>
#include <string>

namespace {

std::filesystem::path probePath() {
    wchar_t self[MAX_PATH];
    const DWORD length = GetModuleFileNameW(nullptr, self, MAX_PATH);
    EXPECT_GT(length, 0u);
    return std::filesystem::path(self).parent_path() / "crash_probe.exe";
}

} // namespace

TEST(CrashDump, unhandled_access_violation_writes_a_minidump) {
    const auto probe = probePath();
    ASSERT_TRUE(std::filesystem::exists(probe)) << probe.string();

    const auto dir = std::filesystem::temp_directory_path() / "kotor-crash-probe";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);

    STARTUPINFOW startup {};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process {};
    std::wstring command = L"\"" + probe.wstring() + L"\"";
    const BOOL started = CreateProcessW(
        nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, dir.c_str(), &startup, &process);
    ASSERT_TRUE(started) << GetLastError();

    const DWORD wait = WaitForSingleObject(process.hProcess, 20000);
    if (wait != WAIT_OBJECT_0) {
        TerminateProcess(process.hProcess, 1);
        WaitForSingleObject(process.hProcess, 5000);
    }
    DWORD exitCode = 0;
    GetExitCodeProcess(process.hProcess, &exitCode);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);

    const auto crashes = dir / "crashes";
    std::filesystem::path dump;
    std::filesystem::path summary;
    if (std::filesystem::exists(crashes)) {
        for (const auto &entry : std::filesystem::directory_iterator(crashes)) {
            if (entry.path().extension() == ".dmp") {
                dump = entry.path();
            } else if (entry.path().extension() == ".txt") {
                summary = entry.path();
            }
        }
    }
    EXPECT_NE(exitCode, 0u);
    ASSERT_FALSE(dump.empty()) << "no minidump under " << crashes.string();
    ASSERT_FALSE(summary.empty());
    EXPECT_GT(std::filesystem::file_size(dump), 0u);
    EXPECT_GT(std::filesystem::file_size(summary), 0u);
    std::ifstream text(summary);
    std::string body((std::istreambuf_iterator<char>(text)), std::istreambuf_iterator<char>());
    EXPECT_NE(body.find("rip="), std::string::npos) << body;

    std::error_code ignored;
    std::filesystem::remove_all(dir, ignored);
}
#endif
