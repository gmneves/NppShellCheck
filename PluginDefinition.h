#ifndef PLUGINDEFINITION_H
#define PLUGINDEFINITION_H

#include "PluginInterface.h"

//
// Nome do plugin
//
const TCHAR NPP_PLUGIN_NAME[] = TEXT("NppShellCheck");

//
// Identificadores de comandos
//
enum {
    FUNC_RUN_SHELLCHECK = 0,
    FUNC_TOGGLE_PANEL,
    FUNC_TOGGLE_LIVE,
    FUNC_TOGGLE_INLINE,
    FUNC_SELECT_EXE,
    nbFunc
};

//
// Ciclo de vida do plugin
//
void pluginInit(HANDLE hModule);
void pluginCleanUp();
void commandMenuInit();
void commandMenuCleanUp();
bool setCommand(size_t index, TCHAR *cmdName, PFUNCPLUGINCMD pFunc, ShortcutKey *sk = NULL, bool checkOnInit = false);

//
// Funções associadas aos comandos do menu
//
void runShellCheckOnDemand();
void togglePanel();
void toggleLiveMode();
void toggleInlineAnnotations();
void selectShellCheckExe();

#endif // PLUGINDEFINITION_H
