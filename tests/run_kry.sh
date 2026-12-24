#!/bin/sh
# Runs every tests/kry/*.kry program and compares its output with the .out
# file next to it. KRYON can name another implementation, so the same files
# can check that two versions of the interpreter agree, for example:
#   KRYON="./build/kryon" sh tests/run_kry.sh
KRYON=${KRYON:-./build/kryon}
count=0
failed=0
for f in tests/kry/*.kry; do
    if [ ! -e "$f" ]; then
        echo "no .kry files found in tests/kry (run this from the project root)"
        exit 1
    fi
    expected="${f%.kry}.out"
    # Windows writes CRLF line endings, so carriage returns are ignored.
    actual=$($KRYON run "$f" 2>&1 | tr -d '\r')
    wanted=$(tr -d '\r' < "$expected")
    count=$((count + 1))
    if [ "$actual" != "$wanted" ]; then
        echo "FAIL: $f"
        echo "--- expected (<) vs actual (>)"
        printf '%s\n' "$actual" | diff --strip-trailing-cr "$expected" -
        failed=$((failed + 1))
    fi
done
echo "$count programs, $failed failed"
[ "$failed" -eq 0 ]
