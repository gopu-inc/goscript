#!/usr/bin/env bash
# tests/run_tests.sh — Lanceur de la suite de tests Goscript
#
# Exécution : bash tests/run_tests.sh
# Depuis la racine du projet après `make`.

set -euo pipefail

# Couleurs ANSI
GRN="\033[0;32m"
RED="\033[0;31m"
YLW="\033[0;33m"
BLU="\033[0;34m"
RST="\033[0m"

GD="${GOSCRIPT_BIN:-./build/bin/gd}"
TESTS_DIR="./tests"
PASS=0
FAIL=0
SKIP=0

echo ""
echo -e "${BLU}╔══════════════════════════════════════════╗${RST}"
echo -e "${BLU}║   Suite de tests Goscript               ║${RST}"
echo -e "${BLU}╚══════════════════════════════════════════╝${RST}"
echo ""

run_test() {
    local name="$1"
    local file="$2"
    local timeout="${3:-10}"

    if [ ! -f "$file" ]; then
        echo -e "  ${YLW}SKIP${RST}  $name (fichier introuvable : $file)"
        ((SKIP++)) || true
        return
    fi

    echo -e "${BLU}▶ $name${RST}"

    local output
    local exit_code=0
    output=$(timeout "$timeout" "$GD" "$file" 2>&1) || exit_code=$?

    if [ $exit_code -eq 124 ]; then
        echo -e "  ${YLW}TIMEOUT${RST}  (>${timeout}s)"
        ((FAIL++)) || true
        return
    fi

    # Compter les FAIL dans la sortie
    local fails
    fails=$(echo "$output" | grep -c "FAIL" || true)
    local warns
    warns=$(echo "$output" | grep -c "WARN" || true)

    echo "$output" | while IFS= read -r line; do
        if echo "$line" | grep -q "FAIL"; then
            echo -e "    ${RED}$line${RST}"
        elif echo "$line" | grep -q "WARN"; then
            echo -e "    ${YLW}$line${RST}"
        elif echo "$line" | grep -q "OK"; then
            echo -e "    ${GRN}$line${RST}"
        else
            echo "    $line"
        fi
    done

    if [ "$fails" -eq 0 ]; then
        echo -e "  ${GRN}✓ RÉUSSI${RST}  ($warns avertissements)"
        ((PASS++)) || true
    else
        echo -e "  ${RED}✗ ÉCHOUÉ${RST}  ($fails erreur(s))"
        ((FAIL++)) || true
    fi
    echo ""
}

# ──────────────────────────────────────────────
# Compilation préalable
# ──────────────────────────────────────────────
echo -e "${BLU}► Compilation...${RST}"
if [ "${SKIP_BUILD:-0}" != "1" ]; then
    if make -s; then
        echo -e "  ${GRN}✓ Compilation OK${RST}"
    else
        echo -e "  ${RED}✗ Compilation ÉCHOUÉE${RST}"
        exit 1
    fi
fi

if [ ! -x "$GD" ]; then
    echo -e "${RED}[ERREUR]${RST} Binaire '$GD' introuvable. Lancez 'make' d'abord."
    exit 1
fi
echo ""

# Construire une petite extension native afin de tester le chargement via import.
NATIVE_TEST_DIR="${GOSCRIPT_NATIVE_TEST_DIR:-./build/native}"
NATIVE_TEST_SUFFIX=".so"
NATIVE_LINK_FLAGS=(-shared)
if [ "$(uname -s)" = "Darwin" ]; then
    NATIVE_TEST_SUFFIX=".dylib"
    NATIVE_LINK_FLAGS=(-dynamiclib)
fi
mkdir -p "$NATIVE_TEST_DIR"
"${CC:-cc}" -fPIC "${NATIVE_LINK_FLAGS[@]}" -Wall -Wextra -Isrc/ffi \
    tests/native_plugin.c -o "$NATIVE_TEST_DIR/native_test$NATIVE_TEST_SUFFIX"

# ──────────────────────────────────────────────
# Lancement des tests
# ──────────────────────────────────────────────
run_test "Librairie standard"        "$TESTS_DIR/test_std.gjs"    15
run_test "Système d'imports"         "$TESTS_DIR/test_import.gjs" 15
run_test "FFI (fonctions C natives)" "$TESTS_DIR/test_ffi.gjs"    15
GOSCRIPT_NATIVE_PATH="$PWD/$NATIVE_TEST_DIR" \
    run_test "Import d'un module C partagé" "$TESTS_DIR/test_native_plugin.gjs" 15
if command -v pkg-config >/dev/null 2>&1 && pkg-config --exists Qt6Widgets; then
    make -s BUILD_DIR="${GOSCRIPT_BUILD_DIR:-build}" rt-native
    QT_QPA_PLATFORM=offscreen GOSCRIPT_NATIVE_PATH="$PWD/$NATIVE_TEST_DIR" \
        run_test "Rt Qt6 et GCSS" "$TESTS_DIR/test_rt.gjs" 20
    GS_DESKTOP_TEST=1 QT_QPA_PLATFORM=offscreen \
        GOSCRIPT_NATIVE_PATH="$PWD/$NATIVE_TEST_DIR" \
        run_test "GS Desktop" "apps/gs-desktop/main.gjs" 20
    GS_DESKTOP_TEST=1 QT_QPA_PLATFORM=offscreen GOSCRIPT_NATIVE_PATH= \
        run_test "GS Desktop (recherche native par défaut)" "apps/gs-desktop/main.gjs" 20
else
    echo -e "  ${YLW}SKIP${RST} Rt Qt6 et GCSS (Qt6 Widgets indisponible)"
    ((SKIP++)) || true
fi
run_test "TCP Socket"                "$TESTS_DIR/test_socket.gjs" 20
run_test "SQLite"                    "$TESTS_DIR/test_db.gjs"     15
run_test "WebSocket"                 "$TESTS_DIR/test_websocket.gjs" 10
run_test "Terminal UI"               "$TESTS_DIR/test_tui.gjs"     15
run_test "Arithmétique"              "$TESTS_DIR/test_arith.gjs"   120
run_test "Classe modsafe et async/await" "$TESTS_DIR/test_modsafe.gjs" 15

# ──────────────────────────────────────────────
# Résumé
# ──────────────────────────────────────────────
echo -e "${BLU}╔══════════════════════════════════════════╗${RST}"
echo -e "${BLU}║   Résumé                                 ║${RST}"
echo -e "${BLU}╚══════════════════════════════════════════╝${RST}"
echo -e "  ${GRN}Réussis  : $PASS${RST}"
echo -e "  ${RED}Échoués  : $FAIL${RST}"
echo -e "  ${YLW}Ignorés  : $SKIP${RST}"
echo ""

if [ "$FAIL" -eq 0 ]; then
    echo -e "${GRN}✓ Tous les tests ont réussi !${RST}"
    exit 0
else
    echo -e "${RED}✗ $FAIL test(s) en échec.${RST}"
    exit 1
fi
