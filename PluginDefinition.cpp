#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include "PluginDefinition.h"
#include "ShellCheckPanel.h"
#include "ShellCheckRunner.h"
#include "menuCmdID.h"
#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <algorithm>
#include <cstdio>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

FuncItem funcItem[nbFunc];
NppData nppData;

namespace {

constexpr UINT_PTR IDT_LIVE_DEBOUNCE = 1;
constexpr UINT LIVE_DEBOUNCE_MS = 500;
constexpr UINT DWELL_TIME_MS = 350;

constexpr int STYLE_ANN_ERROR = 240;
constexpr int STYLE_ANN_WARNING = 241;
constexpr int STYLE_ANN_INFO = 242;

HINSTANCE g_hModule = nullptr;
bool g_liveMode = true;
bool g_inlineMode = true;
bool g_isReady = false;
TCHAR g_iniFilePath[MAX_PATH] = {0};
std::wstring g_configuredExePath;
std::wstring g_dialect = L"auto";

int g_indicError = 8;
int g_indicWarning = 9;
int g_indicInfo = 10;

ShortcutKey* g_shortcuts[nbFunc] = {nullptr};
ShellCheckPanel g_panel;
ShellCheckRunner g_runner;
std::vector<ShellCheckIssue> g_currentIssues;

ShortcutKey* makeShortcut(bool ctrl, bool alt, bool shift, UCHAR key) {
    auto* sk = new ShortcutKey();
    sk->_isCtrl = ctrl;
    sk->_isAlt = alt;
    sk->_isShift = shift;
    sk->_key = key;
    return sk;
}

HWND getCurrentScintilla() {
    int which = -1;
    ::SendMessage(nppData._nppHandle, NPPM_GETCURRENTSCINTILLA, 0, reinterpret_cast<LPARAM>(&which));
    return (which == 0) ? nppData._scintillaMainHandle : nppData._scintillaSecondHandle;
}

std::wstring getPluginDirectory() {
    wchar_t root[MAX_PATH] = {0};
    ::SendMessage(nppData._nppHandle, NPPM_GETPLUGINHOMEPATH, MAX_PATH, reinterpret_cast<LPARAM>(root));
    if (root[0] != L'\0') {
        std::wstring dir(root);
        if (dir.back() != L'\\' && dir.back() != L'/') dir.push_back(L'\\');
        dir += L"NppShellCheck";
        return dir;
    }

    if (g_hModule) {
        wchar_t modPath[MAX_PATH] = {0};
        if (::GetModuleFileNameW(g_hModule, modPath, MAX_PATH) > 0) {
            ::PathRemoveFileSpecW(modPath);
            return std::wstring(modPath);
        }
    }
    return std::wstring();
}

void initConfigPath() {
    TCHAR appDataPath[MAX_PATH] = {0};
    if (SUCCEEDED(::SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, appDataPath))) {
        std::wstring dir = std::wstring(appDataPath) + L"\\NppShellCheck";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);

        wcscpy_s(g_iniFilePath, dir.c_str());
        wcscat_s(g_iniFilePath, L"\\NppShellCheck.ini");

        std::ifstream iniCheck(g_iniFilePath);
        if (!iniCheck.good()) {
            iniCheck.close();
            std::ofstream createIni(g_iniFilePath);
            if (createIni) {
                createIni << "[Settings]\nLiveMode=1\nInlineAnnotations=1\nDialect=auto\nShellCheckPath=\n";
                createIni.close();
            }
        }
    }
}

void saveConfig() {
    if (g_iniFilePath[0] == L'\0') return;
    ::WritePrivateProfileStringW(L"Settings", L"LiveMode", g_liveMode ? L"1" : L"0", g_iniFilePath);
    ::WritePrivateProfileStringW(L"Settings", L"InlineAnnotations", g_inlineMode ? L"1" : L"0", g_iniFilePath);
    ::WritePrivateProfileStringW(L"Settings", L"Dialect", g_dialect.c_str(), g_iniFilePath);
    ::WritePrivateProfileStringW(L"Settings", L"ShellCheckPath", g_configuredExePath.c_str(), g_iniFilePath);
}

void loadConfig() {
    if (g_iniFilePath[0] == L'\0') return;
    wchar_t buf[MAX_PATH] = {0};

    ::GetPrivateProfileStringW(L"Settings", L"LiveMode", L"1", buf, 8, g_iniFilePath);
    g_liveMode = (wcscmp(buf, L"1") == 0);

    ::GetPrivateProfileStringW(L"Settings", L"InlineAnnotations", L"1", buf, 8, g_iniFilePath);
    g_inlineMode = (wcscmp(buf, L"1") == 0);

    ::GetPrivateProfileStringW(L"Settings", L"Dialect", L"auto", buf, 32, g_iniFilePath);
    g_dialect = (buf[0] != L'\0') ? std::wstring(buf) : L"auto";

    ::GetPrivateProfileStringW(L"Settings", L"ShellCheckPath", L"", buf, MAX_PATH, g_iniFilePath);
    g_configuredExePath = buf;
}

std::wstring toLowerW(std::wstring s) {
    std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return towlower(c); });
    return s;
}

bool isCurrentBufferShellScript() {
    int langType = L_TEXT;
    ::SendMessage(nppData._nppHandle, NPPM_GETCURRENTLANGTYPE, 0, reinterpret_cast<LPARAM>(&langType));
    if (langType == L_BASH) {
        return true;
    }

    wchar_t fullPath[MAX_PATH] = {0};
    ::SendMessage(nppData._nppHandle, NPPM_GETFULLCURRENTPATH, MAX_PATH, reinterpret_cast<LPARAM>(fullPath));
    const wchar_t* ext = ::PathFindExtensionW(fullPath);
    if (ext && *ext) {
        std::wstring extLow = toLowerW(ext);
        if (extLow == L".sh" || extLow == L".bash" || extLow == L".zsh" ||
            extLow == L".ksh" || extLow == L".dash" || extLow == L".ash") {
            return true;
        }
    }

    HWND curScintilla = getCurrentScintilla();
    if (curScintilla) {
        int lineLen = static_cast<int>(::SendMessage(curScintilla, SCI_LINELENGTH, 0, 0));
        if (lineLen > 2 && lineLen < 512) {
            std::string firstLine(lineLen + 1, '\0');
            ::SendMessage(curScintilla, SCI_GETLINE, 0, reinterpret_cast<LPARAM>(firstLine.data()));
            if (firstLine.rfind("#!", 0) == 0 && firstLine.find("sh") != std::string::npos) {
                return true;
            }
        }
    }

    return false;
}

void configureDwellTime() {
    if (nppData._scintillaMainHandle) {
        ::SendMessage(nppData._scintillaMainHandle, SCI_SETMOUSEDWELLTIME, DWELL_TIME_MS, 0);
    }
    if (nppData._scintillaSecondHandle) {
        ::SendMessage(nppData._scintillaSecondHandle, SCI_SETMOUSEDWELLTIME, DWELL_TIME_MS, 0);
    }
}

void setupIndicatorsForScintilla(HWND sci) {
    if (!sci) return;
    struct IndicStyle { int id; COLORREF color; };
    IndicStyle styles[] = {
        {g_indicError, RGB(220, 45, 45)},
        {g_indicWarning, RGB(215, 145, 0)},
        {g_indicInfo, RGB(45, 130, 220)}
    };
    for (const auto& s : styles) {
        ::SendMessage(sci, SCI_INDICSETSTYLE, s.id, INDIC_SQUIGGLE);
        ::SendMessage(sci, SCI_INDICSETFORE, s.id, s.color);
        ::SendMessage(sci, SCI_INDICSETUNDER, s.id, TRUE);
    }

    BOOL isDark = static_cast<BOOL>(::SendMessage(nppData._nppHandle, NPPM_ISDARKMODEENABLED, 0, 0));
    ::SendMessage(sci, SCI_STYLESETFORE, STYLE_ANN_ERROR, isDark ? RGB(248, 113, 113) : RGB(185, 28, 28));
    ::SendMessage(sci, SCI_STYLESETBACK, STYLE_ANN_ERROR, isDark ? RGB(58, 26, 26) : RGB(254, 242, 242));

    ::SendMessage(sci, SCI_STYLESETFORE, STYLE_ANN_WARNING, isDark ? RGB(251, 191, 36) : RGB(180, 83, 9));
    ::SendMessage(sci, SCI_STYLESETBACK, STYLE_ANN_WARNING, isDark ? RGB(55, 42, 20) : RGB(255, 251, 235));

    ::SendMessage(sci, SCI_STYLESETFORE, STYLE_ANN_INFO, isDark ? RGB(96, 165, 250) : RGB(29, 78, 216));
    ::SendMessage(sci, SCI_STYLESETBACK, STYLE_ANN_INFO, isDark ? RGB(24, 40, 62) : RGB(239, 246, 255));
}

void clearEditorFeedback(HWND sci) {
    if (!sci) return;
    int docLen = static_cast<int>(::SendMessage(sci, SCI_GETLENGTH, 0, 0));
    if (docLen > 0) {
        int ids[] = {g_indicError, g_indicWarning, g_indicInfo};
        for (int id : ids) {
            ::SendMessage(sci, SCI_SETINDICATORCURRENT, id, 0);
            ::SendMessage(sci, SCI_INDICATORCLEARRANGE, 0, docLen);
        }
    }
    ::SendMessage(sci, SCI_ANNOTATIONCLEARALL, 0, 0);
    ::SendMessage(sci, SCI_CALLTIPCANCEL, 0, 0);
}

void computeIssueSpan(HWND sci, const ShellCheckIssue& it, int lineCount, int docLen, int& outStart, int& outEnd) {
    int startLine = (it.line > 0) ? (it.line - 1) : 0;
    int endLine = (it.endLine > 0) ? (it.endLine - 1) : startLine;
    if (startLine >= lineCount) {
        outStart = outEnd = 0;
        return;
    }
    if (endLine >= lineCount) endLine = lineCount - 1;

    int lineStartPos = static_cast<int>(::SendMessage(sci, SCI_POSITIONFROMLINE, startLine, 0));
    int lineEndPos = static_cast<int>(::SendMessage(sci, SCI_GETLINEENDPOSITION, startLine, 0));
    outStart = lineStartPos + ((it.column > 1) ? (it.column - 1) : 0);
    if (outStart > lineEndPos) outStart = lineEndPos;

    int endLineStartPos = static_cast<int>(::SendMessage(sci, SCI_POSITIONFROMLINE, endLine, 0));
    int endLineEndPos = static_cast<int>(::SendMessage(sci, SCI_GETLINEENDPOSITION, endLine, 0));
    outEnd = endLineStartPos + ((it.endColumn > 1) ? (it.endColumn - 1) : 0);
    if (outEnd > endLineEndPos) outEnd = endLineEndPos;

    if (outEnd <= outStart) {
        outEnd = (outStart < lineEndPos) ? (outStart + 1) : outStart;
    }
    if (outEnd > docLen) outEnd = docLen;
}

int severityRank(const std::string& level) {
    if (level == "error") return 3;
    if (level == "warning") return 2;
    return 1;
}

void applyEditorFeedback(const std::vector<ShellCheckIssue>& issues) {
    g_currentIssues = issues;

    HWND sci = getCurrentScintilla();
    if (!sci) return;

    setupIndicatorsForScintilla(sci);
    clearEditorFeedback(sci);

    int lineCount = static_cast<int>(::SendMessage(sci, SCI_GETLINECOUNT, 0, 0));
    int docLen = static_cast<int>(::SendMessage(sci, SCI_GETLENGTH, 0, 0));

    struct LineAnn {
        int maxSeverity = 0;
        std::string text;
    };
    std::map<int, LineAnn> lineAnnotations;

    for (const auto& it : issues) {
        int startPos = 0, endPos = 0;
        computeIssueSpan(sci, it, lineCount, docLen, startPos, endPos);
        if (endPos > startPos) {
            int indic = g_indicInfo;
            if (it.level == "error") indic = g_indicError;
            else if (it.level == "warning") indic = g_indicWarning;

            ::SendMessage(sci, SCI_SETINDICATORCURRENT, indic, 0);
            ::SendMessage(sci, SCI_INDICATORFILLRANGE, startPos, endPos - startPos);
        }

        if (g_inlineMode) {
            int lineIdx = (it.line > 0) ? (it.line - 1) : 0;
            if (lineIdx < lineCount) {
                LineAnn& ann = lineAnnotations[lineIdx];
                int rank = severityRank(it.level);
                if (rank > ann.maxSeverity) ann.maxSeverity = rank;

                if (!ann.text.empty()) ann.text += "\n";
                char prefix[64];
                std::snprintf(prefix, sizeof(prefix), "[SC%d] ", it.code);
                ann.text += prefix + it.message;
            }
        }
    }

    if (g_inlineMode && !lineAnnotations.empty()) {
        ::SendMessage(sci, SCI_ANNOTATIONSETVISIBLE, ANNOTATION_INDENTED, 0);
        for (const auto& kv : lineAnnotations) {
            int style = STYLE_ANN_INFO;
            if (kv.second.maxSeverity >= 3) style = STYLE_ANN_ERROR;
            else if (kv.second.maxSeverity == 2) style = STYLE_ANN_WARNING;

            ::SendMessage(sci, SCI_ANNOTATIONSETTEXT, kv.first, reinterpret_cast<LPARAM>(kv.second.text.c_str()));
            ::SendMessage(sci, SCI_ANNOTATIONSETSTYLE, kv.first, style);
        }
    } else {
        ::SendMessage(sci, SCI_ANNOTATIONSETVISIBLE, ANNOTATION_HIDDEN, 0);
    }
}

void showHoverCallTip(HWND sci, int pos) {
    if (!sci || pos < 0 || g_currentIssues.empty()) return;

    int lineCount = static_cast<int>(::SendMessage(sci, SCI_GETLINECOUNT, 0, 0));
    int docLen = static_cast<int>(::SendMessage(sci, SCI_GETLENGTH, 0, 0));
    int hoverLine = static_cast<int>(::SendMessage(sci, SCI_LINEFROMPOSITION, pos, 0));

    std::string tip;
    for (const auto& it : g_currentIssues) {
        int startPos = 0, endPos = 0;
        computeIssueSpan(sci, it, lineCount, docLen, startPos, endPos);
        bool inSpan = (pos >= startPos && pos <= endPos);
        bool onLineFallback = (it.line - 1 == hoverLine && startPos == endPos);
        if (inSpan || onLineFallback) {
            if (!tip.empty()) tip += "\n";
            char header[64];
            std::snprintf(header, sizeof(header), "[SC%d] (%s) ", it.code, it.level.c_str());
            tip += header + it.message;
        }
    }

    if (!tip.empty()) {
        ::SendMessage(sci, SCI_CALLTIPSHOW, pos, reinterpret_cast<LPARAM>(tip.c_str()));
    }
}

std::string normalizeLineEndingsToLf(const std::string& input) {
    std::string out;
    out.reserve(input.size());
    for (size_t i = 0; i < input.size(); ++i) {
        if (input[i] == '\r') {
            out.push_back('\n');
            if (i + 1 < input.size() && input[i + 1] == '\n') {
                ++i;
            }
        } else {
            out.push_back(input[i]);
        }
    }
    return out;
}

std::string getCurrentBufferUtf8() {
    HWND sci = getCurrentScintilla();
    if (!sci) return std::string();

    int docLen = static_cast<int>(::SendMessage(sci, SCI_GETLENGTH, 0, 0));
    if (docLen <= 0) return std::string();

    std::string raw(docLen + 1, '\0');
    ::SendMessage(sci, SCI_GETTEXT, docLen + 1, reinterpret_cast<LPARAM>(raw.data()));
    raw.resize(docLen);

    UINT codePage = static_cast<UINT>(::SendMessage(sci, SCI_GETCODEPAGE, 0, 0));
    if (codePage == CP_UTF8) {
        return normalizeLineEndingsToLf(raw);
    }

    int wideLen = ::MultiByteToWideChar(CP_ACP, 0, raw.data(), static_cast<int>(raw.size()), nullptr, 0);
    if (wideLen <= 0) return normalizeLineEndingsToLf(raw);
    std::wstring wide(wideLen, L'\0');
    ::MultiByteToWideChar(CP_ACP, 0, raw.data(), static_cast<int>(raw.size()), &wide[0], wideLen);

    int utf8Len = ::WideCharToMultiByte(CP_UTF8, 0, wide.data(), wideLen, nullptr, 0, nullptr, nullptr);
    if (utf8Len <= 0) return normalizeLineEndingsToLf(raw);
    std::string utf8(utf8Len, '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, wide.data(), wideLen, &utf8[0], utf8Len, nullptr, nullptr);
    return normalizeLineEndingsToLf(utf8);
}

void triggerShellCheck(bool showPanelIfHidden) {
    if (!g_panel.hwnd()) return;

    if (showPanelIfHidden && !g_panel.isVisible()) {
        g_panel.show(true);
    }

    std::wstring exePath = g_runner.resolveExecutablePath(g_configuredExePath, getPluginDirectory());
    if (exePath.empty()) {
        g_runner.invalidatePending();
        g_panel.clearIssues(L"shellcheck.exe não encontrado (coloque na pasta do plugin, no PATH ou configure no menu).");
        return;
    }

    std::string scriptUtf8 = getCurrentBufferUtf8();
    if (scriptUtf8.empty()) {
        g_runner.invalidatePending();
        g_panel.clearIssues(L"Documento vazio.");
        return;
    }

    g_panel.setStatus(L"Analisando...");
    g_runner.runAsync(g_panel.hwnd(), exePath, scriptUtf8, g_dialect);
}

VOID CALLBACK liveDebounceTimerProc(HWND hwnd, UINT /*msg*/, UINT_PTR idEvent, DWORD /*time*/) {
    ::KillTimer(hwnd, idEvent);
    if (g_liveMode && isCurrentBufferShellScript()) {
        triggerShellCheck(false);
    }
}

void jumpToIssue(int line, int column) {
    HWND sci = getCurrentScintilla();
    if (!sci) return;

    int targetLine = (line > 0) ? (line - 1) : 0;
    int lineStart = static_cast<int>(::SendMessage(sci, SCI_POSITIONFROMLINE, targetLine, 0));
    int lineEnd = static_cast<int>(::SendMessage(sci, SCI_GETLINEENDPOSITION, targetLine, 0));
    int targetPos = lineStart + ((column > 1) ? (column - 1) : 0);
    if (targetPos > lineEnd) targetPos = lineEnd;

    ::SendMessage(sci, SCI_ENSUREVISIBLE, targetLine, 0);
    ::SendMessage(sci, SCI_GOTOPOS, targetPos, 0);
    ::SetFocus(sci);
}

void syncDarkMode() {
    if (!g_panel.hwnd()) return;
    BOOL isDark = static_cast<BOOL>(::SendMessage(nppData._nppHandle, NPPM_ISDARKMODEENABLED, 0, 0));
    if (isDark) {
        g_panel.applyDarkMode(true, RGB(32, 32, 32), RGB(224, 224, 224), RGB(25, 25, 25));
    } else {
        g_panel.applyDarkMode(false, 0, 0, 0);
    }
}

} // namespace

void pluginInit(HANDLE hModule) {
    g_hModule = static_cast<HINSTANCE>(hModule);
    initConfigPath();
    loadConfig();

    g_shortcuts[FUNC_RUN_SHELLCHECK] = makeShortcut(true, true, false, 'S'); // Ctrl + Alt + S
    g_shortcuts[FUNC_TOGGLE_PANEL] = makeShortcut(true, true, true, 'S');    // Ctrl + Alt + Shift + S

    setCommand(FUNC_RUN_SHELLCHECK,
               const_cast<TCHAR*>(TEXT("Executar ShellCheck agora")),
               runShellCheckOnDemand,
               g_shortcuts[FUNC_RUN_SHELLCHECK],
               false);
    setCommand(FUNC_TOGGLE_PANEL,
               const_cast<TCHAR*>(TEXT("Mostrar / Ocultar Painel")),
               togglePanel,
               g_shortcuts[FUNC_TOGGLE_PANEL],
               false);
    setCommand(FUNC_TOGGLE_LIVE,
               const_cast<TCHAR*>(TEXT("Modo Live (automático ao editar)")),
               toggleLiveMode,
               nullptr,
               false);
    setCommand(FUNC_TOGGLE_INLINE,
               const_cast<TCHAR*>(TEXT("Mostrar avisos inline no editor")),
               toggleInlineAnnotations,
               nullptr,
               false);
    setCommand(FUNC_SELECT_EXE,
               const_cast<TCHAR*>(TEXT("Configurar shellcheck.exe...")),
               selectShellCheckExe,
               nullptr,
               false);
}

void pluginCleanUp() {
}

void commandMenuInit() {
}

void commandMenuCleanUp() {
    for (size_t i = 0; i < nbFunc; ++i) {
        if (g_shortcuts[i]) {
            delete g_shortcuts[i];
            g_shortcuts[i] = nullptr;
        }
    }
}

bool setCommand(size_t index, TCHAR *cmdName, PFUNCPLUGINCMD pFunc, ShortcutKey *sk, bool checkOnInit) {
    if (index >= nbFunc || !pFunc)
        return false;

    wcscpy_s(funcItem[index]._itemName, cmdName);
    funcItem[index]._pFunc = pFunc;
    funcItem[index]._init2Check = checkOnInit;
    funcItem[index]._pShKey = sk;

    return true;
}

void runShellCheckOnDemand() {
    triggerShellCheck(true);
}

void togglePanel() {
    if (!g_panel.hwnd()) return;
    bool nextVisible = !g_panel.isVisible();
    g_panel.show(nextVisible);
    if (nextVisible && isCurrentBufferShellScript()) {
        triggerShellCheck(false);
    }
}

void toggleLiveMode() {
    g_liveMode = !g_liveMode;
    ::SendMessage(nppData._nppHandle, NPPM_SETMENUITEMCHECK, funcItem[FUNC_TOGGLE_LIVE]._cmdID, g_liveMode);
    g_panel.setLiveChecked(g_liveMode);
    saveConfig();

    if (g_liveMode && isCurrentBufferShellScript()) {
        triggerShellCheck(false);
    }
}

void toggleInlineAnnotations() {
    g_inlineMode = !g_inlineMode;
    ::SendMessage(nppData._nppHandle, NPPM_SETMENUITEMCHECK, funcItem[FUNC_TOGGLE_INLINE]._cmdID, g_inlineMode);
    g_panel.setInlineChecked(g_inlineMode);
    saveConfig();
    applyEditorFeedback(g_currentIssues);
}

void selectShellCheckExe() {
    wchar_t fileBuf[MAX_PATH] = {0};
    if (!g_configuredExePath.empty()) {
        wcscpy_s(fileBuf, g_configuredExePath.c_str());
    }

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = nppData._nppHandle;
    ofn.lpstrFilter = L"shellcheck.exe\0shellcheck.exe\0Executáveis (*.exe)\0*.exe\0Todos os arquivos (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = L"Selecionar shellcheck.exe";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;

    if (::GetOpenFileNameW(&ofn)) {
        g_configuredExePath = fileBuf;
        saveConfig();
        if (isCurrentBufferShellScript()) {
            triggerShellCheck(false);
        }
    }
}

extern "C" __declspec(dllexport) void beNotified(SCNotification *notifyCode) {
    if (!notifyCode) return;

    switch (notifyCode->nmhdr.code) {
        case NPPN_READY: {
            g_isReady = true;
            configureDwellTime();

            int baseIndic = 8;
            if (::SendMessage(nppData._nppHandle, NPPM_ALLOCATEINDICATOR, 3, reinterpret_cast<LPARAM>(&baseIndic))) {
                g_indicError = baseIndic;
                g_indicWarning = baseIndic + 1;
                g_indicInfo = baseIndic + 2;
            }

            PanelCallbacks cb{};
            cb.onRunRequested = []() { triggerShellCheck(false); };
            cb.onLiveToggled = [](bool checked) {
                g_liveMode = checked;
                ::SendMessage(nppData._nppHandle, NPPM_SETMENUITEMCHECK, funcItem[FUNC_TOGGLE_LIVE]._cmdID, g_liveMode);
                saveConfig();
                if (g_liveMode && isCurrentBufferShellScript()) {
                    triggerShellCheck(false);
                }
            };
            cb.onInlineToggled = [](bool checked) {
                g_inlineMode = checked;
                ::SendMessage(nppData._nppHandle, NPPM_SETMENUITEMCHECK, funcItem[FUNC_TOGGLE_INLINE]._cmdID, g_inlineMode);
                saveConfig();
                applyEditorFeedback(g_currentIssues);
            };
            cb.onDialectChanged = [](const std::wstring& dialect) {
                g_dialect = dialect;
                saveConfig();
                triggerShellCheck(false);
            };
            cb.onIssueActivated = [](int line, int column) {
                jumpToIssue(line, column);
            };
            cb.onIssuesUpdated = [](const std::vector<ShellCheckIssue>& issues) {
                applyEditorFeedback(issues);
            };
            cb.isCurrentGeneration = [](uint64_t gen) {
                return gen == g_runner.currentGeneration();
            };

            g_panel.create(g_hModule, nppData._nppHandle, funcItem[FUNC_TOGGLE_PANEL]._cmdID, cb);
            g_panel.setLiveChecked(g_liveMode);
            g_panel.setInlineChecked(g_inlineMode);
            g_panel.setDialect(g_dialect);
            syncDarkMode();

            ::SendMessage(nppData._nppHandle, NPPM_SETMENUITEMCHECK, funcItem[FUNC_TOGGLE_LIVE]._cmdID, g_liveMode);
            ::SendMessage(nppData._nppHandle, NPPM_SETMENUITEMCHECK, funcItem[FUNC_TOGGLE_INLINE]._cmdID, g_inlineMode);

            if (g_liveMode && isCurrentBufferShellScript()) {
                triggerShellCheck(true);
            }
            break;
        }
        case NPPN_BUFFERACTIVATED: {
            if (!g_isReady) break;
            configureDwellTime();
            if (g_panel.hwnd()) {
                ::KillTimer(g_panel.hwnd(), IDT_LIVE_DEBOUNCE);
            }
            if (g_liveMode && isCurrentBufferShellScript()) {
                triggerShellCheck(false);
            } else {
                g_runner.invalidatePending();
                g_currentIssues.clear();
                clearEditorFeedback(getCurrentScintilla());
                if (g_panel.isVisible()) {
                    g_panel.clearIssues(L"Aba atual não é um script Shell (clique em Executar para analisar manualmente).");
                }
            }
            break;
        }
        case NPPN_FILESAVED: {
            if (!g_isReady) break;
            if (g_liveMode && isCurrentBufferShellScript()) {
                triggerShellCheck(false);
            }
            break;
        }
        case SCN_MODIFIED: {
            if (!g_isReady || !g_liveMode || !g_panel.hwnd()) break;
            if ((notifyCode->modificationType & (SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT)) != 0) {
                if (isCurrentBufferShellScript()) {
                    ::SetTimer(g_panel.hwnd(), IDT_LIVE_DEBOUNCE, LIVE_DEBOUNCE_MS, liveDebounceTimerProc);
                }
            }
            break;
        }
        case SCN_DWELLSTART: {
            if (!g_isReady) break;
            showHoverCallTip(getCurrentScintilla(), static_cast<int>(notifyCode->position));
            break;
        }
        case SCN_DWELLEND: {
            HWND sci = getCurrentScintilla();
            if (sci) {
                ::SendMessage(sci, SCI_CALLTIPCANCEL, 0, 0);
            }
            break;
        }
        case NPPN_SHUTDOWN: {
            if (g_panel.hwnd()) {
                ::KillTimer(g_panel.hwnd(), IDT_LIVE_DEBOUNCE);
            }
            g_runner.invalidatePending();
            commandMenuCleanUp();
            break;
        }
        default:
            break;
    }
}
