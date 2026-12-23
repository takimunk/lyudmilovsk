#!/usr/bin/env python3
"""Fails when a game source file's braces, parentheses or brackets don't balance (docs/testing.md).

A merge that keeps both sides' closing brace (or loses one) costs a Mac compile; this finds it in a second. Every
.cpp/.h under unreal/Lyudmilovsk/Source is tokenized (tools/cpp_lex.py: comments, string and char literals incl. raw
strings and TEXT("..."), and preprocessor lines, continuation-aware, are skipped) and its { } ( ) [ ] are matched.
It reports, per file, where it went wrong: a closer that matches no opener (the depth would go negative), a closer of
the wrong kind, or openers left at the end of the file. As a hint for the usual merge slip (one } too many or too few
inside a long function, which the compiler and this count only notice much later) it also names the first closing
brace, first on its line, whose indentation differs from the line that opened it.

  tools/check_braces.py            report, exit 1 when a file doesn't balance
  tools/check_braces.py FILE...    only these files
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cpp_lex import lex, LexError, source_files  # noqa: E402

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
SRC = os.path.join(ROOT, 'unreal', 'Lyudmilovsk', 'Source')
PAIRS = {')': '(', ']': '[', '}': '{'}


def indent_of(lines, ln):
    s = lines[ln - 1] if 0 < ln <= len(lines) else ''
    return s[:len(s) - len(s.lstrip(' \t'))].replace('    ', '\t')


def check(path):
    """[] when the file balances, else a list of (line, message)."""
    with open(path, encoding='utf-8', errors='replace') as f:
        text = f.read()
    lines = text.split('\n')
    try:
        toks = list(lex(text))
    except LexError as e:
        return [(e.line, 'cannot tokenize: %s' % e)]
    stack = []          # (char, line, first on its line)
    problems = []
    hint = None
    last_line = 0
    first_on_line = False
    for kind, v, ln, col in toks:
        first_on_line = ln != last_line
        last_line = ln
        if kind != 'punct':
            continue
        if v in '([{':
            stack.append((v, ln))
        elif v in ')]}':
            if not stack:
                problems.append((ln, "'%s' closes nothing (the count goes negative here)" % v))
                break
            o, oln = stack.pop()
            if o != PAIRS[v]:
                problems.append((ln, "'%s' closes the '%s' opened on line %d" % (v, o, oln)))
                break
            if v == '}' and first_on_line and hint is None and indent_of(lines, ln) != indent_of(lines, oln):
                hint = (ln, "first '}' not indented like the line that opened it (line %d): look here" % oln)
    if not problems and stack:
        o, oln = stack[-1]
        problems.append((oln, "'%s' never closed (%d opener(s) left at the end of the file)" % (o, len(stack))))
    if problems and hint:
        problems.append(hint)
    return problems


def main(argv):
    files = [os.path.abspath(a) for a in argv] or source_files(SRC)
    bad = 0
    for p in files:
        probs = check(p)
        if probs:
            bad += 1
            rel = os.path.relpath(p, ROOT)
            for ln, msg in probs:
                print('%s:%d: %s' % (rel, ln, msg))
    print('%d files, %d unbalanced' % (len(files), bad))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
