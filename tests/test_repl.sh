#!/usr/bin/env bash
set -euo pipefail

gd="${1:-./build/bin/gd}"
output=$("$gd" 2>&1 <<'EOF'

if true { // A closing brace in a comment must not end the block.
    println("REPL_MULTILINE_OK {")
}
println(
    "REPL_PARENS_OK"
)
println(\
"REPL_BACKSLASH_OK")
lt repl_value = 40
println(repl_value + 2)
fn repl_read_value() { ret repl_value }
println(repl_read_value())
.reset
println(repl_value)
.exit
EOF
)

if grep -Fq 'Error at line' <<<"$output"; then
    printf '%s\n' "$output"
    echo "REPL rejected a blank line or a complete multiline block" >&2
    exit 1
fi

if ! grep -Fq 'REPL_MULTILINE_OK {' <<<"$output"; then
    printf '%s\n' "$output"
    echo "REPL multiline input did not execute" >&2
    exit 1
fi
for marker in REPL_PARENS_OK REPL_BACKSLASH_OK; do
    if ! grep -Fq "$marker" <<<"$output"; then
        printf '%s\n' "$output"
        echo "REPL continuation failed for $marker" >&2
        exit 1
    fi
done

for expected in '42' '40' 'Undefined: repl_value'; do
    if ! grep -Fxq "$expected" <<<"$output"; then
        printf '%s\n' "$output"
        echo "REPL persistence or reset check failed: $expected" >&2
        exit 1
    fi
done

echo "REPL multiline and persistence checks passed"
