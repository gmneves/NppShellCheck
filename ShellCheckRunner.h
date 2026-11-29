#ifndef SHELLCHECK_RUNNER_H
#define SHELLCHECK_RUNNER_H

#include "JsonLite.h"
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#define WM_APP_SHELLCHECK_DONE (WM_APP + 101)

struct ShellCheckResult {
    uint64_t generation = 0;
    bool success = false;
    std::wstring errorMessage;
    std::vector<ShellCheckIssue> issues;
};

class ShellCheckRunner {
public:
    ShellCheckRunner();
    ~ShellCheckRunner();

    std::wstring resolveExecutablePath(const std::wstring& configuredPath,
                                       const std::wstring& pluginDir) const;

    uint64_t runAsync(HWND notifyHwnd,
                      const std::wstring& exePath,
                      const std::string& scriptUtf8,
                      const std::wstring& shellDialect);

    uint64_t currentGeneration() const { return generation_.load(); }
    void invalidatePending() { generation_.fetch_add(1); }

private:
    std::atomic<uint64_t> generation_{0};
};

#endif // SHELLCHECK_RUNNER_H
