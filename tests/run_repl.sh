#!/bin/sh
# Tests `kryon repl` by piping input into it. Run from the project root.
KRYON=${KRYON:-./build/kryon}
count=0
failed=0

# expect NAME INPUT WANTED_OUTPUT   (INPUT is a printf format)
expect() {
    got=$(printf "$2" | $KRYON repl 2>&1 | tr -d '\r')
    wanted=$(printf "$3")
    count=$((count + 1))
    if [ "$got" != "$wanted" ]; then
        echo "FAIL: $1"
        echo "  wanted: $wanted"
        echo "  got:    $got"
        failed=$((failed + 1))
    fi
}

expect "variables stay" 'let x = 5;\nx * 2;\n' '10'
expect "semicolon is optional" '1 + 2\n3 * 3 // note\n' '3\n9'
expect "multi-line entry" '(1 +\n 2) * 3\n' '9'
expect "parse error continues" 'let = 1\n7\n' "repl:1:5: error: expected variable name after 'let'\n7"
expect "runtime error continues" '1 / 0\n8\n' 'repl:1:3: runtime error: division by zero\n8'
expect "assignment and strings" 'let mut s = "a"\ns = s + "b"\ns\n' 'ab'
expect "quit stops" '1\n:quit\n2\n' '1'
expect "no final newline" '4 + 4' '8'
expect "unclosed input at the end" '(1 + 2' "repl:1:7: error: expected ')' after expression"

echo "$count checks, $failed failed"
[ "$failed" -eq 0 ]
