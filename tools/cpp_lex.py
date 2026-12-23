#!/usr/bin/env python3
"""A small C++ tokenizer for the engine-free source checks (tools/check_braces.py, tools/check_member_shadow.py).

lex(text) yields (kind, value, line, col) with kind one of 'id', 'num', 'punct', 'str', 'chr'. Comments (// and /* */)
are dropped, string and char literals (any prefix: L u U u8, raw strings R"d(...)d") come out as one token each, and
preprocessor lines (a # first on a line, continued by a trailing backslash) are dropped whole. Numbers keep C++14 digit
separators (1'000) so a ' inside a number is not taken for a char literal. Not a compiler: good enough to count brackets
and to find declarations.
"""
import re

_PUNCT3 = ('<<=', '>>=', '...', '->*', '<=>')
_PUNCT2 = ('::', '->', '++', '--', '<<', '>>', '<=', '>=', '==', '!=', '&&', '||', '+=', '-=', '*=', '/=', '%=',
           '&=', '|=', '^=', '.*', '##')
_ID = re.compile(r'[A-Za-z_\$][A-Za-z0-9_\$]*')
_NUM = re.compile(r"\.?[0-9](?:[eEpP][+-]|'[0-9A-Za-z_]|[0-9A-Za-z_.])*")
_STR_PREFIX = re.compile(r'(?:u8|u|U|L)?R?"')
_CHR_PREFIX = re.compile(r"(?:u8|u|U|L)?'")


class LexError(Exception):
    def __init__(self, msg, line):
        Exception.__init__(self, msg)
        self.line = line


def lex(text):
    i, n, line, bol = 0, len(text), 1, 0
    at_line_start = True   # only whitespace so far on this line (a # here starts a preprocessor line)
    while i < n:
        c = text[i]
        if c == '\n':
            line += 1
            i += 1
            bol = i
            at_line_start = True
            continue
        if c in ' \t\r\f\v':
            i += 1
            continue
        if c == '\\' and i + 1 < n and text[i + 1] == '\n':   # a line splice outside a directive
            i += 2
            line += 1
            bol = i
            continue
        if c == '/' and i + 1 < n and text[i + 1] == '/':
            while i < n and text[i] != '\n':
                if text[i] == '\\' and i + 1 < n and text[i + 1] == '\n':
                    line += 1
                    i += 1
                i += 1
            continue
        if c == '/' and i + 1 < n and text[i + 1] == '*':
            j = text.find('*/', i + 2)
            if j < 0:
                raise LexError('unterminated /* comment', line)
            line += text.count('\n', i, j)
            i = j + 2
            continue
        if c == '#' and at_line_start:
            # the directive to its end, continuation-aware; a /* */ inside it may span lines
            while i < n and text[i] != '\n':
                if text[i] == '\\' and i + 1 < n and text[i + 1] == '\n':
                    line += 1
                    i += 2
                    continue
                if text[i] == '/' and i + 1 < n and text[i + 1] == '*':
                    j = text.find('*/', i + 2)
                    if j < 0:
                        raise LexError('unterminated /* comment', line)
                    line += text.count('\n', i, j)
                    i = j + 2
                    continue
                if text[i] == '/' and i + 1 < n and text[i + 1] == '/':
                    while i < n and text[i] != '\n':
                        i += 1
                    break
                if text[i] in '"\'':   # #include "x.h", #error 'text': skip the quoted part
                    q = text[i]
                    i += 1
                    while i < n and text[i] != q and text[i] != '\n':
                        i += 2 if text[i] == '\\' else 1
                    i += 1
                    continue
                i += 1
            continue
        at_line_start = False
        col = i - bol
        m = _STR_PREFIX.match(text, i) if c in 'uULR"' else None
        if m:
            start_line = line
            if 'R' in m.group(0):
                j = m.end()
                k = text.find('(', j)
                if k < 0 or k - j > 16:
                    raise LexError('bad raw string', line)
                close = ')' + text[j:k] + '"'
                e = text.find(close, k + 1)
                if e < 0:
                    raise LexError('unterminated raw string', line)
                line += text.count('\n', i, e)
                i = e + len(close)
            else:
                j = m.end()
                while j < n and text[j] != '"':
                    if text[j] == '\\':
                        if j + 1 < n and text[j + 1] == '\n':
                            line += 1
                        j += 2
                        continue
                    if text[j] == '\n':
                        raise LexError('newline in string literal', line)
                    j += 1
                i = j + 1
            yield ('str', '""', start_line, col)
            continue
        m = _CHR_PREFIX.match(text, i) if c in "uUL'" else None
        if m:
            j = m.end()
            while j < n and text[j] != "'":
                if text[j] == '\\':
                    j += 2
                    continue
                if text[j] == '\n':
                    raise LexError('newline in char literal', line)
                j += 1
            i = j + 1
            yield ('chr', "''", line, col)
            continue
        if c.isdigit() or (c == '.' and i + 1 < n and text[i + 1].isdigit()):
            m = _NUM.match(text, i)
            yield ('num', m.group(0), line, col)
            i = m.end()
            continue
        m = _ID.match(text, i)
        if m:
            yield ('id', m.group(0), line, col)
            i = m.end()
            continue
        for p in _PUNCT3:
            if text.startswith(p, i):
                yield ('punct', p, line, col)
                i += 3
                break
        else:
            for p in _PUNCT2:
                if text.startswith(p, i):
                    yield ('punct', p, line, col)
                    i += 2
                    break
            else:
                yield ('punct', c, line, col)
                i += 1


def source_files(root):
    import os
    out = []
    for d, _, fs in os.walk(root):
        for f in fs:
            if f.endswith(('.cpp', '.h', '.hpp', '.inl')):
                out.append(os.path.join(d, f))
    return sorted(out)
