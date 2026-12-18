CC = gcc
CXX ?= g++
CFLAGS ?= -Wall -g -O2
CFLAGS += \
	-I./src \
	-I./src/ast \
	-I./src/interpreter \
	-I./src/gc \
	-I./src/vm \
	-I./src/hal \
	-I./src/ffi

UNAME_S := $(shell uname -s)
UNAME_M := $(shell uname -m)

ifeq ($(UNAME_S),Linux)
	ifeq ($(UNAME_M),x86_64)
		MARCH = -march=x86-64
	else ifeq ($(UNAME_M),i686)
		MARCH = -march=i686
	else ifeq ($(UNAME_M),i586)
		MARCH = -march=i586
	else ifeq ($(UNAME_M),aarch64)
		MARCH = -march=armv8-a
	else ifeq ($(UNAME_M),armv7l)
		MARCH = -march=armv7-a
	else ifeq ($(UNAME_M),armv8l)
		MARCH = -march=armv8-a
	endif
else ifeq ($(UNAME_S),Darwin)
	ifeq ($(UNAME_M),arm64)
		MARCH = -arch arm64
	else
		MARCH = -arch x86_64
	endif
endif

ifneq ($(MARCH),)
	CFLAGS += $(MARCH)
endif

ifneq ($(filter CYGWIN% MINGW% MSYS%,$(UNAME_S)),)
	EXEEXT = .exe
endif

ifeq ($(UNAME_S),Darwin)
	LIBFFI_PREFIX := $(shell brew --prefix libffi 2>/dev/null)
	READLINE_PREFIX := $(shell brew --prefix readline 2>/dev/null)
	ifneq ($(strip $(LIBFFI_PREFIX)),)
		CFLAGS += -I$(LIBFFI_PREFIX)/include
		LDFLAGS += -L$(LIBFFI_PREFIX)/lib
	endif
	ifneq ($(strip $(READLINE_PREFIX)),)
		CFLAGS += -I$(READLINE_PREFIX)/include
		LDFLAGS += -L$(READLINE_PREFIX)/lib
	endif
	LDFLAGS += -lm -lffi -lreadline -lpthread -lz
else
	LDFLAGS = -lm -ldl -lffi -lreadline -lpthread -lz
endif

BUILD_DIR = build
OBJ_DIR = $(BUILD_DIR)/obj
GEN_DIR = $(BUILD_DIR)/generated
BIN_DIR = $(BUILD_DIR)/bin
COVERAGE_DIR ?= build/coverage
SCANNER_C = $(GEN_DIR)/scanner.c
PARSER_C = $(GEN_DIR)/parser.c
PARSER_H = $(GEN_DIR)/parser.h
TARGET = $(BIN_DIR)/gd$(EXEEXT)
ALIASES = $(BIN_DIR)/gbc$(EXEEXT) $(BIN_DIR)/gld$(EXEEXT)
ifeq ($(UNAME_S),Darwin)
	RT_NATIVE_TARGET = $(BUILD_DIR)/native/rt_native.dylib
	RT_NATIVE_LINK = -dynamiclib
else
	RT_NATIVE_TARGET = $(BUILD_DIR)/native/rt_native.so
	RT_NATIVE_LINK = -shared
endif

SOURCES = \
	src/ast/ast.c \
	src/bytecode/bytecode.c \
	src/compiler/native_codegen.c \
	src/gc/gc.c \
	src/tensor.c \
	src/nn.c \
	src/vm/vm.c \
	src/hal/hal.c \
	src/ffi/ffi_sandbox.c \
	src/main.c \
	src/repl.c \
	src/lexer/token_cache.c \
	src/interpreter/interpreter_env.c \
	src/interpreter/interpreter_import.c \
	src/interpreter/interpreter_ffi.c \
	src/interpreter/interpreter_eval.c \
	src/interpreter/interpreter_net.c \
	src/interpreter/interpreter_gpm.c

OBJECTS = \
	$(patsubst %.c,$(OBJ_DIR)/%.o,$(SOURCES)) \
	$(OBJ_DIR)/scanner.o \
	$(OBJ_DIR)/parser.o

PREFIX ?= /usr/local
DESTDIR ?=
INSTALL_ROOT = $(DESTDIR)$(PREFIX)

CFLAGS += -I$(GEN_DIR)

.PHONY: all all-binaries binaries gd gbc gld gpm rt rt-native gs-desktop test coverage clean install install-rt standard-packages publish-standard-packages debug

all: binaries

all-binaries: binaries gpm

binaries: $(TARGET) $(ALIASES)

# Keep `make gd` compatible with source installers without writing a root binary.
gd: $(TARGET)

gbc: $(BIN_DIR)/gbc$(EXEEXT)

gld: $(BIN_DIR)/gld$(EXEEXT)

rt rt-native: $(RT_NATIVE_TARGET)

gs-desktop: $(TARGET) $(RT_NATIVE_TARGET)
	PATH="$(CURDIR)/$(BIN_DIR):$$PATH" \
	GOSCRIPT_NATIVE_PATH="$(CURDIR)/$(BUILD_DIR)/native" \
		"$(TARGET)" apps/gs-desktop/main.gjs

$(RT_NATIVE_TARGET): src/rt/rt_qt.cpp src/ffi/cgoscript.h
	@pkg-config --exists Qt6Widgets || { echo "Qt6 Widgets development files are required to build Rt" >&2; exit 1; }
	mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -std=c++17 -Wall -Wextra -fPIC $(RT_NATIVE_LINK) -Isrc/ffi \
		$$(pkg-config --cflags Qt6Widgets) $< -o $@ $$(pkg-config --libs Qt6Widgets)

gpm:
	$(MAKE) -C gpm

$(GEN_DIR) $(OBJ_DIR) $(BIN_DIR):
	mkdir -p $@

$(GEN_DIR)/parser.stamp: src/parser/parser.y | $(GEN_DIR)
	bison -d -o $(PARSER_C) $<
	touch $@

$(PARSER_C) $(PARSER_H): src/parser/parser.y | $(GEN_DIR)/parser.stamp
	@test -f $@ || { echo "Missing generated parser file: $@" >&2; exit 1; }

$(SCANNER_C): src/lexer/scanner.l | $(GEN_DIR)
	flex -o $@ $<

$(OBJ_DIR)/%.o: %.c | $(OBJ_DIR)
	mkdir -p $(@D)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(OBJ_DIR)/scanner.o: $(SCANNER_C) $(PARSER_H) | $(OBJ_DIR)
	$(CC) $(CFLAGS) -MMD -MP -c $(SCANNER_C) -o $@

$(OBJ_DIR)/src/lexer/token_cache.o: $(PARSER_H)

$(OBJ_DIR)/parser.o: $(PARSER_C) $(PARSER_H) | $(OBJ_DIR)
	$(CC) $(CFLAGS) -MMD -MP -c $(PARSER_C) -o $@

$(TARGET): $(OBJECTS) | $(BIN_DIR)
	$(CC) $(CFLAGS) $(OBJECTS) -o $@ $(LDFLAGS)

$(BIN_DIR)/gbc$(EXEEXT): $(TARGET) | $(BIN_DIR)
	ln -sf $(notdir $(TARGET)) $@

$(BIN_DIR)/gld$(EXEEXT): $(TARGET) | $(BIN_DIR)
	ln -sf $(notdir $(TARGET)) $@

test: $(TARGET) $(RT_NATIVE_TARGET)
	bash tests/test_repl.sh "$(TARGET)"
	GOSCRIPT_BIN="$(TARGET)" bash tests/test_golem_local_install.sh
	GOSCRIPT_BIN="$(TARGET)" SKIP_BUILD=1 bash tests/run_tests.sh

coverage:
	@command -v gcov >/dev/null 2>&1 || { echo "gcov is required for the coverage report" >&2; exit 1; }
	rm -rf "$(COVERAGE_DIR)"
	$(MAKE) BUILD_DIR="$(COVERAGE_DIR)" \
		CFLAGS="-Wall -Wextra -g -O0 --coverage -I./src -I./src/ast -I./src/interpreter -I./src/gc -I./src/vm -I./src/hal -I./src/ffi -I$(COVERAGE_DIR)/generated" \
		LDFLAGS="$(LDFLAGS) --coverage" \
		"$(COVERAGE_DIR)/bin/gd"
	bash tests/test_repl.sh "$(COVERAGE_DIR)/bin/gd"
	GOSCRIPT_BIN="$(COVERAGE_DIR)/bin/gd" GOSCRIPT_BUILD_DIR="$(COVERAGE_DIR)" GOSCRIPT_NATIVE_TEST_DIR="$(COVERAGE_DIR)/native" bash tests/test_golem_local_install.sh
	GOSCRIPT_BIN="$(COVERAGE_DIR)/bin/gd" GOSCRIPT_BUILD_DIR="$(COVERAGE_DIR)" GOSCRIPT_NATIVE_TEST_DIR="$(COVERAGE_DIR)/native" SKIP_BUILD=1 bash tests/run_tests.sh
	mkdir -p "$(COVERAGE_DIR)/report"
	@set -eu; \
	coverage_obj="$(CURDIR)/$(COVERAGE_DIR)/obj"; \
	coverage_generated="$(CURDIR)/$(COVERAGE_DIR)/generated"; \
	cd "$(COVERAGE_DIR)/report"; \
	: > coverage-summary.txt; \
	find "$$coverage_obj" -name '*.gcda' -print | sort | while IFS= read -r gcda; do \
		object_path=$${gcda#"$$coverage_obj"/}; \
		case "$$object_path" in \
			parser.gcda) source="$$coverage_generated/parser.c" ;; \
			scanner.gcda) source="$$coverage_generated/scanner.c" ;; \
			*) source="$(CURDIR)/$${object_path%.gcda}.c" ;; \
		esac; \
		gcov --branch-probabilities --branch-counts --preserve-paths \
			-o "$$gcda" "$$source" >> coverage-summary.txt; \
	done
	cat "$(COVERAGE_DIR)/report/coverage-summary.txt"

clean:
	rm -rf $(OBJ_DIR) $(GEN_DIR) $(BUILD_DIR)/native $(COVERAGE_DIR)
	rm -f $(TARGET) $(ALIASES)
	rmdir $(BIN_DIR) 2>/dev/null || true
	rm -f ast.o bytecode.o gc.o tensor.o nn.o vm.o hal.o ffi_sandbox.o \
		main.o interpreter_env.o interpreter_import.o interpreter_ffi.o \
		interpreter_eval.o interpreter_net.o interpreter_gpm.o scanner.o parser.o
	$(MAKE) -C gpm clean

install: binaries $(RT_NATIVE_TARGET)
	install -d $(INSTALL_ROOT)/bin $(INSTALL_ROOT)/include/goscript $(INSTALL_ROOT)/lib/goscript $(INSTALL_ROOT)/share/goscript/golem
	install -m 755 $(TARGET) $(INSTALL_ROOT)/bin/gd$(EXEEXT)
	install -m 755 $(BIN_DIR)/gbc$(EXEEXT) $(INSTALL_ROOT)/bin/gbc$(EXEEXT)
	install -m 755 $(BIN_DIR)/gld$(EXEEXT) $(INSTALL_ROOT)/bin/gld$(EXEEXT)
	install -m 644 src/ffi/cgoscript.h $(INSTALL_ROOT)/include/goscript/cgoscript.h
	install -m 755 $(RT_NATIVE_TARGET) $(INSTALL_ROOT)/lib/goscript/$(notdir $(RT_NATIVE_TARGET))
	install -m 755 lib/golem/golem-launcher.sh $(INSTALL_ROOT)/bin/golem
	install -m 644 lib/golem/golem-cli.gjs $(INSTALL_ROOT)/share/goscript/golem/golem-cli.gjs
	install -m 755 install.sh $(INSTALL_ROOT)/share/goscript/install.sh
	install -m 644 LICENSE $(INSTALL_ROOT)/share/goscript/LICENSE
	install -m 644 magic/goscript $(INSTALL_ROOT)/share/goscript/goscript.magic
	@if [ -n "$(DESTDIR)" ] || [ "$(PREFIX)" = "/usr/local" ]; then \
		magic_file="$(DESTDIR)/etc/magic"; \
		install -d "$$(dirname "$$magic_file")"; \
		if ! grep -Fq '# Goscript file(1) signatures' "$$magic_file" 2>/dev/null; then \
			tmp_magic="$$magic_file.goscript.tmp"; \
			{ if [ -f "$$magic_file" ]; then cat "$$magic_file"; fi; cat magic/goscript; } > "$$tmp_magic"; \
			chmod 644 "$$tmp_magic"; mv "$$tmp_magic" "$$magic_file"; \
		fi; \
	fi
	@# Retirer l'ancien sous-dossier installé : il entre en conflit avec lib/lib.
	rm -rf "$(INSTALL_ROOT)/share/goscript/lib"
	@# Copier tout le contenu de lib/ directement dans share/goscript/.
	cp -R lib/. "$(INSTALL_ROOT)/share/goscript/"
	@# Garder aussi la copie historique utilisée par les imports globaux.
	cp -R lib/. "$(INSTALL_ROOT)/lib/goscript/"

install-rt: $(RT_NATIVE_TARGET)
	install -d $(INSTALL_ROOT)/lib/goscript
	install -m 755 $(RT_NATIVE_TARGET) $(INSTALL_ROOT)/lib/goscript/$(notdir $(RT_NATIVE_TARGET))

standard-packages: $(TARGET)
	$(MAKE) -C packages/stdlib build
	cd packages/base && PATH="$(CURDIR)/$(BIN_DIR):$$PATH" ../../golem build

publish-standard-packages: standard-packages
	@set -e; \
	for package in b64 config crypto db error fmt fs gcsv gsql http httplib io json math net nn os random s256 sqlite std strings tar tensor time tui ui urllib xzip; do \
		printf 'Publishing standard package %s\n' "$$package"; \
		(cd "packages/stdlib/$$package" && PATH="$(CURDIR)/$(BIN_DIR):$$PATH" "$(CURDIR)/golem" publish); \
	done
	cd packages/base && PATH="$(CURDIR)/$(BIN_DIR):$$PATH" ../../golem publish

debug:
	@echo "OS: $(UNAME_S)"
	@echo "Arch: $(UNAME_M)"
	@echo "MARCH: $(MARCH)"
	@echo "CFLAGS: $(CFLAGS)"

-include $(OBJECTS:.o=.d)
