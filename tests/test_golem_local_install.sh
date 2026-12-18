#!/bin/sh
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
TMP_DIR=$(mktemp -d "${TMPDIR:-/tmp}/goscript-golem-install.XXXXXX")
trap 'rm -rf -- "$TMP_DIR"' EXIT HUP INT TERM

PROJECT="$TMP_DIR/project with spaces"
SHARE="$TMP_DIR/share with spaces"
BIN="$TMP_DIR/bin with spaces"
COMMAND="goscript-install-test"
PACKAGE="golem-local-install-test"
mkdir -p "$PROJECT/src" "$SHARE" "$BIN"

cat > "$PROJECT/Manifest.toml" <<EOF
[metadata]
name = "$PACKAGE"
version = "1.2.3"
entry = "src/entry.gjs"
command = "$COMMAND"
files = ["__self__.gjs", "src/"]

[dependencies]
EOF
printf 'golem %s\n' "$PACKAGE" > "$PROJECT/__self__.gjs"
printf 'println("local package entry works")\n' > "$PROJECT/src/entry.gjs"

GOSCRIPT_BIN="${GOSCRIPT_BIN:-$ROOT/build/bin/gd}"
export GOSCRIPT_BIN
export PATH="$(dirname "$GOSCRIPT_BIN"):$PATH"
export GOSCRIPT_MODULE_DIR="$SHARE"
export GOSCRIPT_BIN_DIR="$BIN"
export GOSCRIPT_NATIVE_PATH="${GOSCRIPT_NATIVE_TEST_DIR:-$ROOT/build/native}"

"$ROOT/golem" install --local "$PROJECT"
test -x "$BIN/$COMMAND"
test -f "$SHARE/$PACKAGE/Manifest.toml"
test ! -e "$SHARE/curse"
OUTPUT=$("$BIN/$COMMAND")
test "$OUTPUT" = "local package entry works"

"$ROOT/golem" remove --local "$PACKAGE"
test ! -e "$BIN/$COMMAND"
test ! -e "$SHARE/$PACKAGE"

DEPENDENCY_PROJECT="$TMP_DIR/dependency project"
mkdir -p "$DEPENDENCY_PROJECT/modules/already-installed"
cat > "$DEPENDENCY_PROJECT/modules/already-installed/Manifest.toml" <<EOF
[metadata]
name = "already-installed"
version = "0.4.2"
EOF
OUTPUT=$(cd "$DEPENDENCY_PROJECT" && GOSCRIPT_SHARE_DIR="$ROOT/lib" \
    "$ROOT/golem" install already-installed)
case "$OUTPUT" in
    *"Already installed already-installed@0.4.2"*) ;;
    *) printf 'Golem did not reuse the installed package:\n%s\n' "$OUTPUT" >&2; exit 1 ;;
esac

printf 'Golem local install test passed\n'
