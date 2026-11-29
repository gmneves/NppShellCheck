#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include "ShellCheckPanel.h"
#include "Docking.h"
#include "Notepad_plus_msgs.h"
#include "ShellCheckRunner.h"
#include "resource.h"
#include <commctrl.h>
#include <shellapi.h>
#include <cstdio>
#include <cstring>

static std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return std::wstring();
    int len = ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (len <= 0) return std::wstring();
    std::wstring out(len, L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &out[0], len);
    return out;
}

static std::wstring formatLevelLabel(const std::string& level) {
    if (level == "error") return L"Erro";
    if (level == "warning") return L"Aviso";
    if (level == "info") return L"Info";
    if (level == "style") return L"Estilo";
    return utf8ToWide(level);
}

ShellCheckPanel::ShellCheckPanel() = default;

ShellCheckPanel::~ShellCheckPanel() {
    if (bgBrush_) {
        ::DeleteObject(bgBrush_);
        bgBrush_ = nullptr;
    }
}

void ShellCheckPanel::create(HINSTANCE hInst, HWND nppHandle, int dlgMenuCmdId, const PanelCallbacks& callbacks) {
    hInst_ = hInst;
    nppHandle_ = nppHandle;
    dlgId_ = dlgMenuCmdId;
    callbacks_ = callbacks;

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES;
    ::InitCommonControlsEx(&icc);

    hwnd_ = ::CreateDialogParamW(
        hInst_,
        MAKEINTRESOURCEW(IDD_SHELLCHECK_PANEL),
        nppHandle_,
        ShellCheckPanel::dlgProc,
        reinterpret_cast<LPARAM>(this)
    );

    if (!hwnd_) return;

    if (!isRegistered_) {
        tTbData data{};
        data.hClient = hwnd_;
        data.pszName = TEXT("NppShellCheck");
        data.dlgID = dlgId_;
        data.uMask = DWS_DF_CONT_BOTTOM;
        data.hIconTab = nullptr;
        data.pszAddInfo = nullptr;
        data.iPrevCont = -1;
        data.pszModuleName = TEXT("NppShellCheck.dll");

        ::SendMessage(nppHandle_, NPPM_DMMREGASDCKDLG, 0, reinterpret_cast<LPARAM>(&data));
        isRegistered_ = true;
    }
}

void ShellCheckPanel::show(bool visible) {
    if (!hwnd_) return;
    isVisible_ = visible;
    ::SendMessage(nppHandle_, visible ? NPPM_DMMSHOW : NPPM_DMMHIDE, 0, reinterpret_cast<LPARAM>(hwnd_));
}

bool ShellCheckPanel::isVisible() const {
    return hwnd_ && ::IsWindowVisible(hwnd_);
}

void ShellCheckPanel::setLiveChecked(bool checked) {
    if (!hwnd_) return;
    ::CheckDlgButton(hwnd_, IDC_CHK_LIVE, checked ? BST_CHECKED : BST_UNCHECKED);
}

void ShellCheckPanel::setDialect(const std::wstring& dialect) {
    if (!hwnd_) return;
    HWND cmb = ::GetDlgItem(hwnd_, IDC_CMB_SHELL);
    int idx = static_cast<int>(::SendMessageW(cmb, CB_FINDSTRINGEXACT, static_cast<WPARAM>(-1), reinterpret_cast<LPARAM>(dialect.c_str())));
    ::SendMessageW(cmb, CB_SETCURSEL, (idx != CB_ERR) ? idx : 0, 0);
}

std::wstring ShellCheckPanel::selectedDialect() const {
    if (!hwnd_) return L"auto";
    HWND cmb = ::GetDlgItem(hwnd_, IDC_CMB_SHELL);
    int idx = static_cast<int>(::SendMessageW(cmb, CB_GETCURSEL, 0, 0));
    if (idx == CB_ERR) return L"auto";
    wchar_t buf[32] = {0};
    ::SendMessageW(cmb, CB_GETLBTEXT, idx, reinterpret_cast<LPARAM>(buf));
    return std::wstring(buf);
}

void ShellCheckPanel::setStatus(const std::wstring& statusText) {
    if (!hwnd_) return;
    ::SetDlgItemTextW(hwnd_, IDC_LBL_STATUS, statusText.c_str());
}

void ShellCheckPanel::clearIssues(const std::wstring& statusText) {
    issues_.clear();
    if (listHwnd_) {
        ListView_DeleteAllItems(listHwnd_);
    }
    setStatus(statusText);
    if (callbacks_.onIssuesUpdated) {
        callbacks_.onIssuesUpdated(issues_);
    }
}

void ShellCheckPanel::setIssues(const std::vector<ShellCheckIssue>& issues) {
    issues_ = issues;
    if (!listHwnd_) return;

    ::SendMessageW(listHwnd_, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(listHwnd_);

    int errors = 0, warnings = 0, others = 0;
    for (size_t i = 0; i < issues_.size(); ++i) {
        const auto& it = issues_[i];
        if (it.level == "error") ++errors;
        else if (it.level == "warning") ++warnings;
        else ++others;

        std::wstring levelW = formatLevelLabel(it.level);
        wchar_t lineBuf[16], colBuf[16], codeBuf[24];
        std::swprintf(lineBuf, 16, L"%d", it.line);
        std::swprintf(colBuf, 16, L"%d", it.column);
        std::swprintf(codeBuf, 24, L"SC%d", it.code);
        std::wstring msgW = utf8ToWide(it.message);

        LVITEMW lvi{};
        lvi.mask = LVIF_TEXT;
        lvi.iItem = static_cast<int>(i);
        lvi.iSubItem = 0;
        lvi.pszText = const_cast<wchar_t*>(levelW.c_str());
        int row = ListView_InsertItem(listHwnd_, &lvi);
        if (row >= 0) {
            ListView_SetItemText(listHwnd_, row, 1, lineBuf);
            ListView_SetItemText(listHwnd_, row, 2, colBuf);
            ListView_SetItemText(listHwnd_, row, 3, codeBuf);
            ListView_SetItemText(listHwnd_, row, 4, const_cast<wchar_t*>(msgW.c_str()));
        }
    }

    ::SendMessageW(listHwnd_, WM_SETREDRAW, TRUE, 0);
    ::InvalidateRect(listHwnd_, nullptr, TRUE);

    if (issues_.empty()) {
        setStatus(L"Nenhum problema encontrado.");
    } else {
        wchar_t summary[128];
        std::swprintf(summary, 128, L"%d erro(s), %d aviso(s), %d info/estilo", errors, warnings, others);
        setStatus(summary);
    }

    if (callbacks_.onIssuesUpdated) {
        callbacks_.onIssuesUpdated(issues_);
    }
}

void ShellCheckPanel::applyDarkMode(bool isDark, COLORREF bgColor, COLORREF textColor, COLORREF ctrlBgColor) {
    isDark_ = isDark;
    bgColor_ = isDark ? bgColor : ::GetSysColor(COLOR_BTNFACE);
    textColor_ = isDark ? textColor : ::GetSysColor(COLOR_WINDOWTEXT);

    if (bgBrush_) {
        ::DeleteObject(bgBrush_);
    }
    bgBrush_ = ::CreateSolidBrush(bgColor_);

    if (listHwnd_) {
        COLORREF listBg = isDark ? ctrlBgColor : ::GetSysColor(COLOR_WINDOW);
        COLORREF listTxt = isDark ? textColor : ::GetSysColor(COLOR_WINDOWTEXT);
        ListView_SetBkColor(listHwnd_, listBg);
        ListView_SetTextBkColor(listHwnd_, listBg);
        ListView_SetTextColor(listHwnd_, listTxt);
        ::InvalidateRect(listHwnd_, nullptr, TRUE);
    }

    if (hwnd_) {
        ::InvalidateRect(hwnd_, nullptr, TRUE);
    }
}

INT_PTR CALLBACK ShellCheckPanel::dlgProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    ShellCheckPanel* self = nullptr;
    if (msg == WM_INITDIALOG) {
        self = reinterpret_cast<ShellCheckPanel*>(lParam);
        self->hwnd_ = hwnd;
        ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->initControls();
        return TRUE;
    }
    self = reinterpret_cast<ShellCheckPanel*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self) {
        return self->handleMessage(msg, wParam, lParam);
    }
    return FALSE;
}

void ShellCheckPanel::initControls() {
    listHwnd_ = ::GetDlgItem(hwnd_, IDC_LIST_ISSUES);

    HWND cmb = ::GetDlgItem(hwnd_, IDC_CMB_SHELL);
    const wchar_t* dialects[] = {L"auto", L"bash", L"sh", L"dash", L"ksh"};
    for (const wchar_t* d : dialects) {
        ::SendMessageW(cmb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(d));
    }
    ::SendMessageW(cmb, CB_SETCURSEL, 0, 0);

    if (listHwnd_) {
        ListView_SetExtendedListViewStyle(
            listHwnd_,
            LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER
        );

        struct ColDef { const wchar_t* title; int width; };
        ColDef cols[] = {
            {L"Nível", 70},
            {L"Linha", 55},
            {L"Col", 50},
            {L"Código", 75},
            {L"Mensagem", 650}
        };

        for (int i = 0; i < 5; ++i) {
            LVCOLUMNW lvc{};
            lvc.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
            lvc.pszText = const_cast<wchar_t*>(cols[i].title);
            lvc.cx = cols[i].width;
            lvc.iSubItem = i;
            ListView_InsertColumn(listHwnd_, i, &lvc);
        }
    }

    RECT rc{};
    ::GetClientRect(hwnd_, &rc);
    layoutControls(rc.right - rc.left, rc.bottom - rc.top);
}

void ShellCheckPanel::layoutControls(int width, int height) {
    if (!hwnd_ || width <= 0 || height <= 0) return;

    const int margin = 6;
    const int topBarH = 26;
    int x = margin;

    ::MoveWindow(::GetDlgItem(hwnd_, IDC_BTN_RUN), x, margin, 84, topBarH, TRUE);
    x += 84 + 8;

    ::MoveWindow(::GetDlgItem(hwnd_, IDC_CHK_LIVE), x, margin + 2, 58, 22, TRUE);
    x += 58 + 6;

    ::MoveWindow(::GetDlgItem(hwnd_, IDC_CMB_SHELL), x, margin + 1, 74, 140, TRUE);
    x += 74 + 10;

    int statusW = (width - x - margin > 80) ? (width - x - margin) : 80;
    ::MoveWindow(::GetDlgItem(hwnd_, IDC_LBL_STATUS), x, margin + 5, statusW, 20, TRUE);

    int listTop = margin + topBarH + margin;
    int listH = (height - listTop - margin > 40) ? (height - listTop - margin) : 40;
    if (listHwnd_) {
        ::MoveWindow(listHwnd_, margin, listTop, width - 2 * margin, listH, TRUE);
        int msgColW = width - 2 * margin - (70 + 55 + 50 + 75 + 24);
        if (msgColW > 180) {
            ListView_SetColumnWidth(listHwnd_, 4, msgColW);
        }
    }
}

void ShellCheckPanel::activateSelectedIssue() {
    if (!listHwnd_) return;
    int sel = ListView_GetNextItem(listHwnd_, -1, LVNI_SELECTED);
    if (sel < 0 || static_cast<size_t>(sel) >= issues_.size()) return;
    if (callbacks_.onIssueActivated) {
        callbacks_.onIssueActivated(issues_[sel].line, issues_[sel].column);
    }
}

void ShellCheckPanel::copySelectedMessage() {
    if (!listHwnd_) return;
    int sel = ListView_GetNextItem(listHwnd_, -1, LVNI_SELECTED);
    if (sel < 0 || static_cast<size_t>(sel) >= issues_.size()) return;

    const auto& it = issues_[sel];
    wchar_t prefix[64];
    std::swprintf(prefix, 64, L"[SC%d] Linha %d, Col %d: ", it.code, it.line, it.column);
    std::wstring text = std::wstring(prefix) + utf8ToWide(it.message);

    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL hMem = ::GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!hMem) return;
    void* dst = ::GlobalLock(hMem);
    if (!dst) {
        ::GlobalFree(hMem);
        return;
    }
    std::memcpy(dst, text.c_str(), bytes);
    ::GlobalUnlock(hMem);

    if (::OpenClipboard(hwnd_)) {
        ::EmptyClipboard();
        if (!::SetClipboardData(CF_UNICODETEXT, hMem)) {
            ::GlobalFree(hMem);
        }
        ::CloseClipboard();
    } else {
        ::GlobalFree(hMem);
    }
}

void ShellCheckPanel::openSelectedWiki() {
    if (!listHwnd_) return;
    int sel = ListView_GetNextItem(listHwnd_, -1, LVNI_SELECTED);
    if (sel < 0 || static_cast<size_t>(sel) >= issues_.size()) return;

    wchar_t url[128];
    std::swprintf(url, 128, L"https://www.shellcheck.net/wiki/SC%d", issues_[sel].code);
    ::ShellExecuteW(hwnd_, L"open", url, nullptr, nullptr, SW_SHOWNORMAL);
}

void ShellCheckPanel::showContextMenu(POINT screenPt) {
    if (!listHwnd_) return;
    int sel = ListView_GetNextItem(listHwnd_, -1, LVNI_SELECTED);
    if (sel < 0 || static_cast<size_t>(sel) >= issues_.size()) return;

    HMENU menu = ::CreatePopupMenu();
    if (!menu) return;

    ::AppendMenuW(menu, MF_STRING, IDM_CTX_GOTO, L"Ir para linha");
    ::AppendMenuW(menu, MF_STRING, IDM_CTX_COPY, L"Copiar mensagem");
    wchar_t wikiLabel[64];
    std::swprintf(wikiLabel, 64, L"Abrir Wiki (SC%d)", issues_[sel].code);
    ::AppendMenuW(menu, MF_STRING, IDM_CTX_WIKI, wikiLabel);

    int cmd = ::TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, screenPt.x, screenPt.y, 0, hwnd_, nullptr);
    ::DestroyMenu(menu);

    if (cmd == IDM_CTX_GOTO) activateSelectedIssue();
    else if (cmd == IDM_CTX_COPY) copySelectedMessage();
    else if (cmd == IDM_CTX_WIKI) openSelectedWiki();
}

INT_PTR ShellCheckPanel::handleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_SIZE: {
            layoutControls(LOWORD(lParam), HIWORD(lParam));
            return TRUE;
        }
        case WM_CTLCOLORDLG:
        case WM_CTLCOLORSTATIC: {
            if (isDark_ && bgBrush_) {
                HDC hdc = reinterpret_cast<HDC>(wParam);
                ::SetTextColor(hdc, textColor_);
                ::SetBkColor(hdc, bgColor_);
                return reinterpret_cast<INT_PTR>(bgBrush_);
            }
            break;
        }
        case WM_COMMAND: {
            int id = LOWORD(wParam);
            int code = HIWORD(wParam);
            if (id == IDC_BTN_RUN && code == BN_CLICKED) {
                if (callbacks_.onRunRequested) callbacks_.onRunRequested();
                return TRUE;
            }
            if (id == IDC_CHK_LIVE && code == BN_CLICKED) {
                bool checked = (::IsDlgButtonChecked(hwnd_, IDC_CHK_LIVE) == BST_CHECKED);
                if (callbacks_.onLiveToggled) callbacks_.onLiveToggled(checked);
                return TRUE;
            }
            if (id == IDC_CMB_SHELL && code == CBN_SELCHANGE) {
                if (callbacks_.onDialectChanged) callbacks_.onDialectChanged(selectedDialect());
                return TRUE;
            }
            break;
        }
        case WM_NOTIFY: {
            auto* nmh = reinterpret_cast<NMHDR*>(lParam);
            if (nmh && nmh->idFrom == IDC_LIST_ISSUES) {
                if (nmh->code == NM_DBLCLK) {
                    activateSelectedIssue();
                    return TRUE;
                }
                if (nmh->code == NM_RCLICK) {
                    POINT pt{};
                    ::GetCursorPos(&pt);
                    showContextMenu(pt);
                    return TRUE;
                }
                if (nmh->code == LVN_KEYDOWN) {
                    auto* kd = reinterpret_cast<NMLVKEYDOWN*>(lParam);
                    if (kd->wVKey == VK_RETURN) {
                        activateSelectedIssue();
                        return TRUE;
                    }
                }
            }
            break;
        }
        case WM_APP_SHELLCHECK_DONE: {
            auto* result = reinterpret_cast<ShellCheckResult*>(lParam);
            if (result) {
                bool isCurrent = !callbacks_.isCurrentGeneration || callbacks_.isCurrentGeneration(result->generation);
                if (isCurrent) {
                    if (result->success) {
                        setIssues(result->issues);
                    } else {
                        clearIssues(result->errorMessage);
                    }
                }
                delete result;
            }
            return TRUE;
        }
        default:
            break;
    }
    return FALSE;
}
