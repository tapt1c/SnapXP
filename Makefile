CXX = i686-w64-mingw32-g++
WINDRES = i686-w64-mingw32-windres
BUILD_DIR ?= build
CPPFLAGS += -DUNICODE -D_UNICODE -DWINVER=0x0501 -D_WIN32_WINNT=0x0501 -DNOMINMAX -isystem third_party/win32xx
CXXFLAGS += -std=c++11 -O2 -Wall -Wextra -Wpedantic
LDFLAGS += -municode -mwindows -static -Wl,--major-os-version,5,--minor-os-version,1,--major-subsystem-version,5,--minor-subsystem-version,1
LDLIBS += -lgdiplus -lcomdlg32 -lcomctl32 -luxtheme -lmsimg32 -lole32 -ladvapi32 -lshell32 -lgdi32 -luser32

.PHONY: all
all: $(BUILD_DIR)/SnapXP.exe

$(BUILD_DIR):
	mkdir -p "$@"

$(BUILD_DIR)/snapxp.res: src/snapxp.rc src/snapxp.manifest src/resource.h src/snapxp.ico third_party/win32xx/LICENSE.txt | $(BUILD_DIR)
	$(WINDRES) -i $< -O coff -o $@

$(BUILD_DIR)/SnapXP.exe: src/main.cpp src/capture.cpp src/capture.h src/options.cpp src/options.h src/office_style.h src/language.cpp src/language.h src/shell_theme.cpp src/shell_theme.h src/resource.h $(wildcard third_party/win32xx/*.h) $(BUILD_DIR)/snapxp.res
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) src/main.cpp src/capture.cpp src/options.cpp src/language.cpp src/shell_theme.cpp $(BUILD_DIR)/snapxp.res $(LDLIBS) -o $@
