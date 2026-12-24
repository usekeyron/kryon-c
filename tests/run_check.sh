#!/bin/sh
# Tests `kryon check`: exit codes and messages. Run from the project root.
KRYON=${KRYON:-./build/kryon}
dir=$(mktemp -d) || exit 1
trap 'rm -rf "$dir"' EXIT
printf 'let x = 1;\nx + 2;\n' > "$dir/good.kry"
printf 'let = 1;\n' > "$dir/bad.kry"
printf '1 / 0;\n' > "$dir/runtime.kry"
count=0
failed=0

# expect NAME EXIT_CODE TEXT_IN_OUTPUT args...
expect() {
    name=$1 code=$2 text=$3
    shift 3
    out=$($KRYON check "$@" 2>&1)
    got=$?
    count=$((count + 1))
    case $out in
        *"$text"*) found=yes ;;
        *) found=no ;;
    esac
    if [ "$got" -ne "$code" ] || [ "$found" = no ]; then
        echo "FAIL: $name (exit $got): $out"
        failed=$((failed + 1))
    fi
}

expect "valid file" 0 "good.kry: OK" "$dir/good.kry"
expect "syntax error" 1 "bad.kry:1:5: error:" "$dir/bad.kry"
expect "code is not run" 0 "runtime.kry: OK" "$dir/runtime.kry"
expect "checks later files" 1 "good.kry: OK" "$dir/bad.kry" "$dir/good.kry"
expect "missing file" 1 "cannot read" "$dir/none.kry"
expect "no files" 2 "needs at least one file"

echo "$count checks, $failed failed"
[ "$failed" -eq 0 ]
