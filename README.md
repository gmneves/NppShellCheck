# NppShellCheck

[![Build and Release](https://github.com/gmneves/NppShellCheck/actions/workflows/build.yml/badge.svg)](https://github.com/gmneves/NppShellCheck/actions/workflows/build.yml)
[![GitHub Release](https://img.shields.io/github/v/release/gmneves/NppShellCheck?color=blue)](https://github.com/gmneves/NppShellCheck/releases/latest)
[![License: GPL v2](https://img.shields.io/badge/License-GPLv2-green.svg)](https://www.gnu.org/licenses/old-licenses/gpl-2.0.html)
[![Notepad++](https://img.shields.io/badge/Notepad%2B%2B-Plugin-success)](https://notepad-plus-plus.org/)

Plugin nativo para **Notepad++** que integra o **[ShellCheck](https://github.com/koalaman/shellcheck)** diretamente no editor, com painel dockável (abaixo ou ao lado), modo **Live** com *debounce* e execução **On-Demand**.

---

## 🚀 Funcionalidades

- **Painel Dockável Nativo**: Abre inicialmente **abaixo** do editor (podendo ser arrastado para a direita, esquerda, topo ou flutuante) com lista de diagnósticos (*Nível*, *Linha*, *Coluna*, *Código `SCxxxx`* e *Mensagem*).
- **Modo Live (Tempo Real)**: Auto-detecta abas Shell (`L_BASH`, extensões `.sh`, `.bash`, `.zsh`, `.ksh`, `.dash`, `.ash` ou shebang `#!/...sh`) e executa o ShellCheck automaticamente em *background* (~500ms após parar de digitar) sem travar o editor.
- **Modo On-Demand**: Execute manualmente em qualquer aba via atalho (`Ctrl + Alt + S`) ou pelo botão **Executar** no painel.
- **Sublinhados (*Squiggles*) no Código**: Destaca os trechos com problema diretamente no editor por severidade (`error` em vermelho, `warning` em amarelo/laranja, `info`/`style` em azul).
- **Navegação Rápida e Wiki**:
  - **Duplo clique** (ou `Enter`) em um diagnóstico move o cursor diretamente para a linha e coluna exatas.
  - **Botão direito** no diagnóstico permite copiar a mensagem ou abrir a documentação oficial (`shellcheck.net/wiki/SCxxxx`).
- **Seletor de Dialeto**: `auto`, `bash`, `sh`, `dash`, `ksh`.

---

## ⌨️ Atalhos de Teclado

| Comando | Atalho Padrão |
| :--- | :--- |
| **Executar ShellCheck agora** | `Ctrl + Alt + S` |
| **Mostrar / Ocultar Painel** | `Ctrl + Alt + Shift + S` |

*(Todos os atalhos podem ser customizados em **Configurações > Mapeador de atalhos... > Comandos de plug-in**.)*

---

## 📥 Instalação

1. Baixe os arquivos na página de [**Releases**](https://github.com/gmneves/NppShellCheck/releases/latest):
   - `NppShellCheck-x64.dll` (ou `NppShellCheck-x86.dll` para Notepad++ 32-bit)
   - `shellcheck.exe`
2. Crie a pasta `NppShellCheck` dentro de `plugins\` do seu Notepad++.
3. Renomeie a DLL para `NppShellCheck.dll` e coloque ambos os arquivos na pasta:
   ```text
   Notepad++\plugins\NppShellCheck\NppShellCheck.dll
   Notepad++\plugins\NppShellCheck\shellcheck.exe
   ```
   *(O plugin procura o `shellcheck.exe` primeiro no caminho configurado em `%APPDATA%\NppShellCheck\NppShellCheck.ini`, depois na própria pasta do plugin e por último no `PATH` do sistema.)*
4. Reinicie o Notepad++.

---

## 🛠️ Compilação

### Linux (MinGW-w64)
```bash
# 64-bit (x64)
make CXX=x86_64-w64-mingw32-g++ WINDRES=x86_64-w64-mingw32-windres

# 32-bit (x86)
make clean
make CXX=i686-w64-mingw32-g++ WINDRES=i686-w64-mingw32-windres
```

### Windows (MSYS2 / MinGW-w64)
```bash
make
```

---

## 📄 Licença

Este projeto é software livre, distribuído sob os termos da licença **GNU General Public License v2** (ou posterior).
