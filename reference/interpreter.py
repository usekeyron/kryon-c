#!/usr/bin/env python3
"""A small Kryon interpreter in Python that follows the C version.

It is NOT the original v0.0.1 prototype. It is a second implementation of the
same rules, useful for cross-checking the C code.

Usage: python3 interpreter.py file.kry
"""
import math
import re
import sys

INT_MIN, INT_MAX = -(2**63), 2**63 - 1
MAX_DEPTH = 256
UNARY_BP = 7
KEYWORDS = {"fn", "let", "mut", "struct", "if", "else", "while", "for", "return"}
BINDING = {"||": 1, "&&": 2, "==": 3, "!=": 3, "<": 4, "<=": 4, ">": 4,
           ">=": 4, "+": 5, "-": 5, "*": 6, "/": 6, "%": 6}
TOKEN = re.compile(r"""
    (?P<skip>[ \t\r\n]+|//[^\n]*)
  | (?P<float>[0-9]+\.[0-9]+)
  | (?P<int>[0-9]+)
  | (?P<name>[A-Za-z_][A-Za-z_0-9]*)
  | (?P<string>"(?:\\.|[^"\\])*")
  | (?P<badstring>"(?s:.*))
  | (?P<op>->|==|!=|<=|>=|&&|\|\||[-+*/%=<>!(){}\[\],.:;])
  | (?P<bad>.)
""", re.VERBOSE | re.DOTALL)


class KryonError(Exception):
    def __init__(self, message, pos):
        super().__init__(message)
        self.line, self.col = pos


def lex(source):
    tokens, line, col = [], 1, 1
    for match in TOKEN.finditer(source):
        kind, text = match.lastgroup, match.group()
        if kind == "name" and text in KEYWORDS:
            kind = text
        elif kind == "op":
            kind = text
        elif kind in ("bad", "badstring"):
            kind = "error"
        if kind != "skip":
            tokens.append((kind, text, (line, col)))
        newlines = text.count("\n")
        line += newlines
        col = len(text) - text.rfind("\n") if newlines else col + len(text)
    tokens.append(("eof", "", (line, col)))
    return tokens


class Parser:
    def __init__(self, source):
        self.tokens, self.i, self.depth = lex(source), 0, 0

    @property
    def cur(self):
        return self.tokens[self.i]

    def advance(self):
        token = self.cur
        self.i = min(self.i + 1, len(self.tokens) - 1)
        return token

    def expect(self, kind, message):
        if self.cur[0] != kind:
            raise KryonError(message, self.cur[2])
        return self.advance()

    def program(self):
        statements = []
        while self.cur[0] != "eof":
            statements.append(self.statement())
        return statements

    def statement(self):
        start = self.cur[2]
        if self.cur[0] == "let":
            self.advance()
            mutable = self.cur[0] == "mut"
            if mutable:
                self.advance()
            name = self.expect("name", "expected variable name after 'let'")[1]
            self.expect("=", "expected '=' after variable name")
            value = self.expr()
            self.expect(";", "expected ';' after let statement")
            return ("let", start, name, mutable, value)

        left = self.expr()
        if self.cur[0] == "=":
            if left[0] != "name":
                raise KryonError("invalid assignment target", start)
            self.advance()
            value = self.expr()
            self.expect(";", "expected ';' after assignment")
            return ("assign", start, left[2], value)
        self.expect(";", "expected ';' after expression")
        return ("expr", start, left)

    def expr(self, min_bp=0):
        if self.depth >= MAX_DEPTH:
            raise KryonError("expression is nested too deeply", self.cur[2])
        self.depth += 1
        left = self.prefix()
        while True:
            op, _, pos = self.cur
            bp = BINDING.get(op, 0)
            if bp == 0 or bp < min_bp:
                break
            self.advance()
            left = ("binary", pos, op, left, self.expr(bp + 1))
        self.depth -= 1
        return left

    def prefix(self):
        kind, text, pos = self.cur
        if kind in ("int", "float", "name"):
            self.advance()
            return (kind, pos, text)
        if kind == "string":
            if any(e not in 'nt"\\' for e in re.findall(r"\\(.)", text, re.S)):
                raise KryonError("unknown escape in string", pos)
            self.advance()
            body = re.sub(r"\\(.)",
                          lambda m: {"n": "\n", "t": "\t"}.get(m[1], m[1]),
                          text[1:-1])
            return ("string", pos, body)
        if kind == "(":
            self.advance()
            inner = self.expr()
            self.expect(")", "expected ')' after expression")
            return inner
        if kind in ("-", "!"):
            self.advance()
            return ("unary", pos, kind, self.expr(UNARY_BP))
        if kind == "error":
            raise KryonError("unexpected character or unterminated string", pos)
        raise KryonError("expected expression", pos)


def type_name(value):
    return {bool: "bool", int: "int", float: "float", str: "string"}[type(value)]


def is_number(value):
    return type(value) in (int, float)


def check_int(value, pos):
    if not INT_MIN <= value <= INT_MAX:
        raise KryonError("integer overflow", pos)
    return value


def arithmetic(op, a, b, pos):
    if not (is_number(a) and is_number(b)):
        raise KryonError(f"operator '{op}' needs numbers, got "
                         f"{type_name(a)} and {type_name(b)}", pos)
    integers = type(a) is int and type(b) is int
    if op == "%" and not integers:
        raise KryonError("operator '%' needs integers", pos)
    if op in "/%" and b == 0:
        what = "modulo" if op == "%" else "division"
        raise KryonError(f"{what} by zero", pos)
    if not integers:
        a, b = float(a), float(b)
    if op == "+":
        result = a + b
    elif op == "-":
        result = a - b
    elif op == "*":
        result = a * b
    elif not integers:
        result = a / b
    else:
        quotient = abs(a) // abs(b)  # round toward zero, like C
        if (a < 0) != (b < 0):
            quotient = -quotient
        if op == "/":
            result = quotient
        else:
            return a - b * quotient
    return check_int(result, pos) if integers else result


def evaluate(node, env):
    kind, pos = node[0], node[1]
    if kind == "int":
        if len(node[2]) >= 32 or int(node[2]) > INT_MAX:
            raise KryonError("integer literal is too large", pos)
        return int(node[2])
    if kind == "float":
        if len(node[2]) >= 64 or math.isinf(float(node[2])):
            raise KryonError("float literal is too large", pos)
        return float(node[2])
    if kind == "string":
        return node[2]
    if kind == "name":
        if node[2] not in env:
            raise KryonError(f"undefined variable '{node[2]}'", pos)
        return env[node[2]][0]
    if kind == "unary":
        op, value = node[2], evaluate(node[3], env)
        if op == "!":
            if type(value) is not bool:
                raise KryonError("operator '!' needs a bool, got "
                                 + type_name(value), pos)
            return not value
        if not is_number(value):
            raise KryonError("operator '-' needs a number, got "
                             + type_name(value), pos)
        return check_int(-value, pos) if type(value) is int else -value

    op, left, right = node[2], node[3], node[4]
    a = evaluate(left, env)
    if op in ("&&", "||"):
        def need_bool(value, where):
            if type(value) is not bool:
                raise KryonError(f"operator '{op}' needs bools, got "
                                 + type_name(value), where)
            return value
        need_bool(a, left[1])
        if a == (op == "||"):  # short-circuit
            return a
        return need_bool(evaluate(right, env), right[1])

    b = evaluate(right, env)
    if op == "+" and type(a) is str and type(b) is str:
        return a + b
    if op in ("+", "-", "*", "/", "%"):
        return arithmetic(op, a, b, pos)
    numbers = is_number(a) and is_number(b)
    if op in ("==", "!="):
        if not numbers and (type(a) is not type(b)):
            raise KryonError(f"cannot compare {type_name(a)} with "
                             f"{type_name(b)}", pos)
    elif not numbers:
        raise KryonError(f"operator '{op}' needs numbers, got "
                         f"{type_name(a)} and {type_name(b)}", pos)
    if numbers and float in (type(a), type(b)):
        a, b = float(a), float(b)
    return {"==": a == b, "!=": a != b, "<": a < b, "<=": a <= b,
            ">": a > b, ">=": a >= b}[op]


def format_value(value):
    if type(value) is bool:
        return "true" if value else "false"
    if type(value) is float:
        text = "%.15g" % value
        return text if any(c in text for c in ".eni") else text + ".0"
    return str(value)


def run(statements):
    env = {}  # name -> (value, mutable)
    for statement in statements:
        kind, pos = statement[0], statement[1]
        value = evaluate(statement[-1], env)
        if kind == "let":
            env[statement[2]] = (value, statement[3])
        elif kind == "assign":
            name = statement[2]
            if name not in env:
                raise KryonError(f"undefined variable '{name}'", pos)
            if not env[name][1]:
                raise KryonError(
                    f"cannot assign to immutable variable '{name}'", pos)
            env[name] = (value, True)
        else:
            # latin-1 keeps the file's bytes unchanged, like the C version
            sys.stdout.buffer.write(
                (format_value(value) + "\n").encode("latin-1"))


def main(args):
    if args[:1] == ["run"]:
        args = args[1:]
    if len(args) != 1:
        print("usage: interpreter.py [run] file.kry", file=sys.stderr)
        return 2
    try:
        with open(args[0], "rb") as handle:
            source = handle.read().decode("latin-1")
    except OSError:
        print(f"kryon: cannot read '{args[0]}'", file=sys.stderr)
        return 1
    label = "error"
    try:
        statements = Parser(source).program()
        label = "runtime error"
        run(statements)
    except KryonError as error:
        sys.stdout.flush()
        print(f"{args[0]}:{error.line}:{error.col}: {label}: {error}",
              file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
