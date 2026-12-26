#!/bin/sh
# Tests `kryon new` in a temporary folder. Run from the project root.
KRYON=${KRYON:-./build/kryon}
case $KRYON in /*) ;; *) KRYON="$PWD/$KRYON" ;; esac
dir=$(mktemp -d) || exit 1
trap 'cd /; rm -rf "$dir"' EXIT
cd "$dir" || exit 1
count=0
failed=0

# expect NAME EXIT_CODE TEXT_IN_OUTPUT args...
expect() {
    name=$1 code=$2 text=$3
    shift 3
    out=$($KRYON "$@" 2>&1)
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

expect "creates a project" 0 "Created 'demo'" new demo
expect "project runs" 0 "Hello from Kryon!" run demo/main.kry
for f in README.md .gitignore; do
    count=$((count + 1))
    [ -f "demo/$f" ] || { echo "FAIL: missing $f"; failed=$((failed + 1)); }
done
echo "mine" > demo/main.kry
expect "existing folder" 1 "already exists" new demo
count=$((count + 1))
[ "$(cat demo/main.kry)" = mine ] || { echo "FAIL: overwrote a file"; failed=$((failed + 1)); }
expect "parent folder" 2 "invalid name" new ..
expect "path with slash" 2 "invalid name" new a/b
expect "empty name" 2 "invalid name" new ""
expect "leading dash" 2 "invalid name" new -x
expect "no name" 2 "needs a project name" new

echo "$count checks, $failed failed"
[ "$failed" -eq 0 ]
