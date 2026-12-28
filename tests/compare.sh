#!/bin/sh
# Runs the same .kry programs with the Python prototype and the C version and
# shows where they differ. Compares standard output and success or failure;
# error messages are not compared.
#
# PY is the command that runs one program with the Python version. The file
# name is added at the end:
#   PY="python3 /path/to/your_interpreter.py" sh tests/compare.sh
#   PY="..." sh tests/compare.sh my_examples/*.kry
KRYON=${KRYON:-./build/kryon}
if [ -z "$PY" ]; then
    echo "set PY to the command that runs the Python version, for example:"
    echo '  PY="python3 /path/to/interpreter.py" sh tests/compare.sh'
    exit 2
fi
[ "$#" -gt 0 ] || set -- tests/kry/*.kry
dir=$(mktemp -d) || exit 1
trap 'rm -rf "$dir"' EXIT
count=0
differ=0

for f in "$@"; do
    [ -e "$f" ] || { echo "no such file: $f"; exit 2; }
    $PY "$f" > "$dir/py" 2> "$dir/py.err"
    if [ $? -eq 0 ]; then py=ok; else py=failed; fi
    $KRYON run "$f" > "$dir/c" 2> "$dir/c.err"
    if [ $? -eq 0 ]; then c=ok; else c=failed; fi
    count=$((count + 1))

    if [ "$py" != "$c" ] || ! diff --strip-trailing-cr "$dir/py" "$dir/c" > "$dir/diff"; then
        differ=$((differ + 1))
        echo "DIFF: $f (python: $py, c: $c)"
        diff --strip-trailing-cr "$dir/py" "$dir/c"
        [ "$py" = failed ] && sed 's/^/  python error: /' "$dir/py.err" | tail -3
        [ "$c" = failed ] && sed 's/^/  c error: /' "$dir/c.err" | tail -3
    fi
done

echo "$count programs, $differ differ"
[ "$differ" -eq 0 ]
