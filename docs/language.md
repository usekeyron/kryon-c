# Kryon language notes

The rules the C interpreter follows today (pre-alpha). This is the start of
the language specification planned for Q4 2027.

## Statements

```
let x = 5;          // immutable variable
let mut y = x * 2;  // mutable variable
y = y + 1;          // assignment, only for `mut` variables
y;                  // an expression statement prints its value: 11
```

- Every statement in a `.kry` file ends with `;`. In the REPL the last `;`
  can be left out.
- A new `let` with the same name hides the older variable.
- Assignment may change the type of the value.
- Comments start with `//` and run to the end of the line.

## if / else

```
if x < 5 {
    "small";
} else if x < 10 {
    "medium";
} else {
    "large";
}
```

- The condition must be a `bool`. No parentheses are needed around it.
- Braces are required. No `;` follows the closing breace.
- Each block has its own scope: a `let` inside it ends at `}`.
- In the REPL, write `} else {` on one line.

## Types

| Type | Examples | Notes |
|------|----------|-------|
| int | `0`, `42` | 64-bit signed |
| float | `3.5`, `0.1` | digits are needed on both sides of the dot |
| string | `"hi\n"` | escapes: `\n` `\t` `\"` `\\` |
| bool | result of `1 < 2` | there are no `true` / `false` keywords |

## Operators

From the loosest to the tightest. Operators on one row group to the left.

| Operators | Work on |
|-----------|---------|
| `\|\|` | bools, skips the right side when the left is true |
| `&&` | bools, skips the right side when the left is false |
| `==` `!=` | two numbers, two bools, or two strings |
| `<` `<=` `>` `>=` | numbers |
| `+` `-` | numbers; `+` also joins two strings |
| `*` `/` `%` | numbers; `%` needs two ints |
| `-x` `!x` | a number; a bool |

- An int mixed with a float becomes a float.
- Int division rounds toward zero: `-7 / 2` is `-3`, and `-7 % 3` is `-1`.
- `"a" + 1` is an error. Nothing is converted to a string automatically.

## Errors

The program stops at the first error and reports line and column. Errors
include: division by zero (ints and floats), integer overflow, an undefined
variable, a type mismatch, and assignment to an immutable variable.

## Not implemented yet

`fn`, `struct`, `while`, `for`, and `return` are reserved
keywords, but the parser does not accept these constructs yet.
