# Nexus PS4 Manager — сборка PKG через OpenOrbis Toolchain (переменная OO_PS4_TOOLCHAIN).
TITLE       := Nexus PS4 Manager
VERSION     := 01.00
TITLE_ID    := NXPS00001
CONTENT_ID  := IV0000-NXPS00001_00-NEXUSPS4MANAGER0

LIBS        := -lc -lkernel -lc++ -lSceUserService -lSceVideoOut -lSceAudioOut -lScePad -lSceSysmodule -lSceFreeType -lSceNet -lSceSsl -lSceHttp -lSceBgft -lSceAppInstUtil -lSDL2

TOOLCHAIN   := $(OO_PS4_TOOLCHAIN)
INTDIR      := build
ASSETS      := $(wildcard assets/fonts/*) assets/demo-catalog.json
MODULES     := sce_module/libc.prx sce_module/libSceFios2.prx
CPPFILES    := $(wildcard src/*.cpp)
COREFILES   := $(wildcard core/*.cpp)
UIFILES     := $(wildcard ui/*.cpp) $(wildcard platform/*.cpp)
OBJS        := $(patsubst src/%.cpp,$(INTDIR)/%.o,$(CPPFILES)) $(patsubst core/%.cpp,$(INTDIR)/core_%.o,$(COREFILES)) \
              $(patsubst ui/%.cpp,$(INTDIR)/ui_%.o,$(filter ui/%,$(UIFILES))) $(patsubst platform/%.cpp,$(INTDIR)/plat_%.o,$(filter platform/%,$(UIFILES)))

CFLAGS      := --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables -c -O2 -Wall -D__PS4__ -isysroot $(TOOLCHAIN) -isystem $(TOOLCHAIN)/include
CXXFLAGS    := $(CFLAGS) -std=gnu++17 -isystem $(TOOLCHAIN)/include/c++/v1
LDFLAGS     := -m elf_x86_64 -pie --script $(TOOLCHAIN)/link.x --eh-frame-hdr -L$(TOOLCHAIN)/lib $(LIBS) $(TOOLCHAIN)/lib/crt1.o
BIN         := $(TOOLCHAIN)/bin/linux

_unused     := $(shell mkdir -p $(INTDIR))

all: $(CONTENT_ID).pkg

$(CONTENT_ID).pkg: pkg.gp4
	$(BIN)/PkgTool.Core pkg_build $< .

pkg.gp4: eboot.bin sce_sys/about/right.sprx sce_sys/param.sfo sce_sys/icon0.png $(MODULES) $(ASSETS)
	$(BIN)/create-gp4 -out $@ --content-id=$(CONTENT_ID) --files "$^"

# Служебные модули берутся из установленного тулчейна.
sce_sys/about/right.sprx:
	cp "$$(find $(TOOLCHAIN) -name right.sprx | head -n1)" $@

sce_module/%.prx:
	cp "$$(find $(TOOLCHAIN) -name $(notdir $@) | head -n1)" $@

sce_sys/param.sfo: Makefile
	$(BIN)/PkgTool.Core sfo_new $@
	$(BIN)/PkgTool.Core sfo_setentry $@ APP_TYPE --type Integer --maxsize 4 --value 1
	$(BIN)/PkgTool.Core sfo_setentry $@ APP_VER --type Utf8 --maxsize 8 --value '$(VERSION)'
	$(BIN)/PkgTool.Core sfo_setentry $@ ATTRIBUTE --type Integer --maxsize 4 --value 0
	$(BIN)/PkgTool.Core sfo_setentry $@ CATEGORY --type Utf8 --maxsize 4 --value 'gd'
	$(BIN)/PkgTool.Core sfo_setentry $@ CONTENT_ID --type Utf8 --maxsize 48 --value '$(CONTENT_ID)'
	$(BIN)/PkgTool.Core sfo_setentry $@ DOWNLOAD_DATA_SIZE --type Integer --maxsize 4 --value 0
	$(BIN)/PkgTool.Core sfo_setentry $@ SYSTEM_VER --type Integer --maxsize 4 --value 0
	$(BIN)/PkgTool.Core sfo_setentry $@ TITLE --type Utf8 --maxsize 128 --value '$(TITLE)'
	$(BIN)/PkgTool.Core sfo_setentry $@ TITLE_ID --type Utf8 --maxsize 12 --value '$(TITLE_ID)'
	$(BIN)/PkgTool.Core sfo_setentry $@ VERSION --type Utf8 --maxsize 8 --value '$(VERSION)'

eboot.bin: $(OBJS)
	ld.lld $(OBJS) -o $(INTDIR)/nexus.elf $(LDFLAGS)
	$(BIN)/create-fself -in=$(INTDIR)/nexus.elf -out=$(INTDIR)/nexus.oelf --eboot "eboot.bin" --paid 0x3800000000000011

HEADERS     := $(wildcard core/*.h) $(wildcard ui/*.h) $(wildcard platform/*.h)

$(INTDIR)/%.o: src/%.cpp $(HEADERS)
	clang++ $(CXXFLAGS) -o $@ $<

$(INTDIR)/core_%.o: core/%.cpp $(HEADERS)
	clang++ $(CXXFLAGS) -o $@ $<

$(INTDIR)/ui_%.o: ui/%.cpp $(HEADERS)
	clang++ $(CXXFLAGS) -Ithird_party -o $@ $<

$(INTDIR)/plat_%.o: platform/%.cpp $(HEADERS)
	clang++ $(CXXFLAGS) -o $@ $<

# Тесты ядра на хост-машине (Linux), без тулчейна PS4.
test:
	mkdir -p build-tests
	g++ -std=gnu++17 -Wall -Wextra -O1 -g -fsanitize=address,undefined -pthread $(COREFILES) tests/core_tests.cpp -o build-tests/core_tests
	g++ -std=gnu++17 -Wall -Wextra -O1 -g -fsanitize=address,undefined -pthread $(COREFILES) tests/io_tests.cpp -o build-tests/io_tests
	./build-tests/core_tests
	./build-tests/io_tests

# Отладочная сборка интерфейса для Linux (нужны libsdl2-dev и libfreetype-dev).
desktop:
	mkdir -p build-tests
	g++ -std=gnu++17 -Wall -Wextra -O1 -g -fsanitize=address,undefined -pthread -Ithird_party $$(sdl2-config --cflags) $$(pkg-config --cflags freetype2) \
	    $(COREFILES) $(wildcard ui/*.cpp) desktop/main.cpp $$(sdl2-config --libs) $$(pkg-config --libs freetype2) -o build-tests/nexus-desktop

.PHONY: all test desktop
