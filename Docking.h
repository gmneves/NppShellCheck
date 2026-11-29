// This file is part of Notepad++ project
// Copyright (C)2022 Don HO <don.h@free.fr>

#ifndef DOCKING_H
#define DOCKING_H

#include <windows.h>

// Styles for Docking Dialog
#define DWS_ICONTAB   0x00000001
#define DWS_ICONBAR   0x00000002
#define DWS_ADDINFO   0x00000004
#define DWS_PARAMSALL (DWS_ICONTAB | DWS_ICONBAR | DWS_ADDINFO)

#define DWS_DF_CONT_LEFT   (CONT_LEFT   << 28)
#define DWS_DF_CONT_RIGHT  (CONT_RIGHT  << 28)
#define DWS_DF_CONT_TOP    (CONT_TOP    << 28)
#define DWS_DF_CONT_BOTTOM (CONT_BOTTOM << 28)
#define DWS_DF_FLOATING    0x80000000

#define CONT_LEFT   0
#define CONT_RIGHT  1
#define CONT_TOP    2
#define CONT_BOTTOM 3

typedef struct {
    HWND         hClient;
    const TCHAR *pszName;
    int          dlgID;
    UINT         uMask;
    HICON        hIconTab;
    const TCHAR *pszAddInfo;
    RECT         rcFloat;
    int          iPrevCont;
    const TCHAR *pszModuleName;
} tTbData;

#endif // DOCKING_H
