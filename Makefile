PLUGIN_NAME = NppShellCheck
SRC = PluginDefinition.cpp NppPluginDemo.cpp ShellCheckPanel.cpp ShellCheckRunner.cpp JsonLite.cpp
RC = NppPluginDemo.rc
RES = $(RC:.rc=.o)
OUT = $(PLUGIN_NAME).dll

CXX ?= g++
WINDRES ?= windres
RM ?= rm -f
CXXFLAGS = -Wall -O2 -shared -std=c++17 -DUNICODE -D_UNICODE -municode -I.
LDFLAGS = -static -static-libgcc -static-libstdc++ -Wl,--add-stdcall-alias -lshlwapi -lcomctl32 -lcomdlg32 -lshell32 -lgdi32

all: $(OUT)

$(RES): $(RC) resource.h
	$(WINDRES) $< -o $@

$(OUT): $(SRC) $(RES)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

clean:
	$(RM) *.dll *.def *.o
