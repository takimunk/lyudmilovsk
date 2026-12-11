#!/usr/bin/env python3
"""Fails when the game module's .cpp files would clash in a full unity build (-DisableAdaptiveUnity).

A unity build pastes many .cpp files into one translation unit, so everything a .cpp keeps to itself at namespace
scope (anonymous-namespace functions, constants and types, static free functions, const and constexpr variables,
types defined in the .cpp, DEFINE_LOG_CATEGORY_STATIC) meets the same names of the other files: redefinitions,
ambiguous calls, and with -Wshadow -Werror (clang, the Mac) a local or a parameter that shadows another file's
namespace-scope variable. The editor builds adaptively (changed files on their own), so none of this shows there.

It lists:
  * names defined file-locally at namespace scope in 2+ .cpp files (anonymous namespaces fold into one in a unity
    file, so `namespace { float Smooth(...) }` in A.cpp and B.cpp is one name);
  * namespace-scope variables of one .cpp that a local variable or a parameter in another .cpp shadows (-Wshadow);
  * names that a `using namespace X;` brings in (in a function or at file scope) and that another file keeps to
    itself in the global namespace, or that two file-scope using-directives of different files both bring in: an
    ambiguous unqualified name in a unity file;
  * Unreal's global names (FFrame...) defined file-locally: GENERATED_BODY's code then finds two;
  * as notes (not failures): every `using namespace X;` at file scope, which pulls X's names into every later file
    of the unity blob.
A token-level parser, not a compiler: it skips comments, strings and preprocessor lines, and it can be fooled, but
it errs on the side of reporting. Exits 1 when it finds anything but notes.

  tools/check_unity_names.py            report, exit 1 on any finding
  tools/check_unity_names.py -v         also print every file-local name per file
"""
import collections
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'unreal', 'Lyudmilovsk', 'Source', 'Lyudmilovsk')

KEYWORDS = set('''alignas alignof asm auto bool break case catch char char8_t char16_t char32_t class co_await co_return
co_yield concept const consteval constexpr constinit const_cast continue decltype default delete do double
dynamic_cast else enum explicit export extern false float for friend goto if inline int long mutable namespace new
noexcept nullptr operator private protected public register reinterpret_cast requires return short signed sizeof
static static_assert static_cast struct switch template this thread_local throw true try typedef typeid typename
union unsigned using virtual void volatile wchar_t while override final'''.split())
# words before a name that mean it is not being declared
NOT_DECL_PREV = set('return case goto throw new delete sizeof co_return else do typename operator using'.split())

# Unreal's global names that generated code (GENERATED_BODY, UFUNCTION thunks) refers to unqualified
UNREAL_GLOBALS = set('''FFrame FObjectInitializer FVTableHelper FArchive FReferenceCollector FOutputDevice FProperty FField
FName FString FText FVector FRotator FTransform FColor FLinearColor FQuat FMatrix FGuid FDateTime FTimespan UObject UClass
UStruct UFunction UScriptStruct UEnum FStructuredArchive FArchiveUObject FMath FPlatformMath'''.split())

TOKEN_RE = re.compile(r'[A-Za-z_]\w*|\d[\w.\']*|::|->|&&|\|\||<<=|>>=|[-+*/%&|^!=<>]=|\.\.\.|\S')


def strip(text):
    """Comments, string and char literals and preprocessor lines out; newlines kept for line numbers."""
    out = []
    i, n = 0, len(text)
    line_start = True
    while i < n:
        c = text[i]
        if line_start:
            j = i
            while j < n and text[j] in ' \t':
                j += 1
            if j < n and text[j] == '#':
                # a preprocessor line, with its continuations
                while j < n and text[j] != '\n':
                    if text[j] == '\\' and j + 1 < n and text[j + 1] == '\n':
                        out.append('\n')
                        j += 2
                        continue
                    j += 1
                i = j
                continue
            line_start = False
        if c == '\n':
            out.append(c)
            line_start = True
            i += 1
        elif text.startswith('//', i):
            while i < n and text[i] != '\n':
                i += 1
        elif text.startswith('/*', i):
            j = text.find('*/', i + 2)
            j = n if j < 0 else j + 2
            out.append('\n' * text.count('\n', i, j))
            i = j
        elif c == 'R' and text.startswith('R"', i) and (i == 0 or not (text[i - 1].isalnum() or text[i - 1] == '_')):
            m = re.match(r'R"([^(\s]*)\(', text[i:])
            if m:
                end = text.find(')' + m.group(1) + '"', i)
                end = n if end < 0 else end + len(m.group(1)) + 2
                out.append('""' + '\n' * text.count('\n', i, end))
                i = end
            else:
                out.append(c)
                i += 1
        elif c == '"' or (c == "'" and not (i > 0 and text[i - 1].isalnum())):
            q = c
            j = i + 1
            while j < n and text[j] != q and text[j] != '\n':
                j += 2 if text[j] == '\\' else 1
            out.append(q + q)
            i = j + 1
        else:
            out.append(c)
            i += 1
    return ''.join(out)


def tokenize(text):
    toks = []
    line = 1
    pos = 0
    for m in TOKEN_RE.finditer(text):
        line += text.count('\n', pos, m.start())
        pos = m.start()
        toks.append((m.group(0), line))
    return toks


def is_ident(t):
    return bool(t) and (t[0].isalpha() or t[0] == '_') and t not in KEYWORDS


def top_level(stmt, start=0):
    """Indices of stmt's tokens at paren/bracket/brace depth 0 (angle brackets are not tracked)."""
    depth = 0
    for i in range(start, len(stmt)):
        t = stmt[i][0]
        if t in '([{':
            if depth == 0:
                yield i
            depth += 1
        elif t in ')]}':
            depth -= 1
        elif depth == 0:
            yield i


def param_types(toks):
    """A parameter list's types without names and default arguments, to tell overloads apart."""
    out = []
    depth = 0
    cur = []
    for t, _ in toks + [(',', 0)]:
        if t in '([{<':
            depth += 1
        elif t in ')]}>':
            depth -= 1
        if t == ',' and depth == 0:
            seg = [w for w, _ in cur]
            if '=' in seg:
                seg = seg[:seg.index('=')]
            if len(seg) >= 2 and is_ident(seg[-1]) and seg[-2] != '::':
                seg = seg[:-1]
            out.append(' '.join(seg))
            cur = []
        else:
            cur.append((t, 0))
    return '(' + ', '.join(o for o in out if o and o != 'void') + ')'


def param_names(toks):
    """Parameter names of a parameter list's tokens (without the parentheses)."""
    names = []
    depth = 0
    cur = []
    for t, ln in toks + [(',', 0)]:
        if t in '([{<':
            depth += 1
        elif t in ')]}>':
            depth -= 1
        if t == ',' and depth == 0:
            # the name is the last identifier before a default argument
            seg = cur
            for k, (tt, _) in enumerate(cur):
                if tt == '=':
                    seg = cur[:k]
                    break
            while seg and seg[-1][0] == ']':  # arrays: T Name[N]
                k = len(seg) - 1
                while k >= 0 and seg[k][0] != '[':
                    k -= 1
                seg = seg[:k]
            if len(seg) >= 2 and is_ident(seg[-1][0]) and seg[-2][0] not in ('::',):
                names.append(seg[-1])
            cur = []
        else:
            cur.append((t, ln))
    return names


class FileInfo:
    def __init__(self, rel):
        self.rel = rel
        self.defs = []        # (path, name, kind, line)
        self.vars = []        # (path, name, line): namespace-scope variables (shadowable)
        self.locals = []      # (path, name, line): locals and parameters
        self.usings = []      # (namespace, line): using-directives at namespace scope
        self.local_usings = []  # (namespace, line): using-directives inside functions
        self.members = set()  # (path, name): everything declared at namespace scope, external names too
        self.what = collections.defaultdict(set)  # (path, name) -> {(kind, signature or alias target)}
        self.uses = set()     # identifiers used unqualified
        self.use_lines = collections.defaultdict(list)  # identifier -> the lines it is used unqualified on
        self.using_path = {}  # line of a using-directive -> the named namespace it stands in ('' = global)
        self.using_end = {}   # line of a using-directive in a function -> the last line of its block
        self.class_members = collections.defaultdict(set)  # class name -> member names declared in its body
        self.methods_of = set()  # classes whose member functions this file defines


def parse(rel, text):
    info = FileInfo(rel)
    toks = tokenize(strip(text))
    # scope stack entries: ('ns', name or None) | ('type', name) | ('block', None) | ('extern', None)
    stack = []
    stmt = []
    open_usings = []  # (stack depth, line) of using-directives in blocks not closed yet
    i = 0
    n = len(toks)

    def ns_path():
        return '::'.join(s[1] for s in stack if s[0] == 'ns' and s[1])

    def in_anon():
        return any(s[0] == 'ns' and s[1] is None for s in stack)

    def at_ns_scope():
        return all(s[0] in ('ns', 'extern') for s in stack)

    def func_path():
        return ns_path()

    def add_def(name, kind, line, internal, what=None):
        # what tells two same-named declarations apart: a function's parameter types, an alias's target
        info.members.add((ns_path(), name))
        info.what[(ns_path(), name)].add((kind if kind in ('func', 'alias') else 'other', what))
        if internal:
            info.defs.append((ns_path(), name, kind, line))

    def decl_statement(stmt, ends_with_brace):
        """A namespace-scope statement up to ';' or '{'. Returns the kind for a following '{'."""
        words = [t for t, _ in stmt]
        if not words:
            return 'block'
        anon = in_anon()
        if words[0] == 'namespace':
            return 'ns'
        if words[0] == 'extern' and len(words) >= 2 and words[1] == '""':
            return 'extern'
        if words[0] == 'using':
            if len(words) >= 2 and words[1] == 'namespace':
                info.usings.append(('::'.join(w for w in words[2:] if w != '::'), stmt[0][1]))
                info.using_path[stmt[0][1]] = ns_path()
            elif '=' in words:
                add_def(words[1], 'alias', stmt[1][1], True, ' '.join(words[words.index('=') + 1:]))
            elif ends_with_brace is False and len(stmt) >= 2 and is_ident(words[-1]):
                add_def(words[-1], 'using', stmt[-1][1], True)
            return 'block'
        if words[0] in ('template',):
            # skip the template parameter list
            depth = 0
            k = 1
            while k < len(words):
                if words[k] == '<':
                    depth += 1
                elif words[k] == '>':
                    depth -= 1
                    if depth == 0:
                        k += 1
                        break
                elif words[k] == '>>':
                    depth -= 2
                    if depth <= 0:
                        k += 1
                        break
                k += 1
            stmt = stmt[k:]
            words = words[k:]
            if not words:
                return 'block'
        if words[0] == 'typedef':
            if is_ident(words[-1]):
                add_def(words[-1], 'type', stmt[-1][1], True)
            return 'block'
        if words[0] in ('static_assert', 'friend'):
            return 'block'
        static = 'static' in words[:3]
        inline = 'inline' in words[:3]
        # a type definition or declaration
        tops = list(top_level(stmt))
        has_paren = any(words[k] == '(' for k in tops)
        for k in tops:
            if words[k] in ('class', 'struct', 'union', 'enum'):
                if has_paren and any(words[j] == '(' for j in tops if j < k):
                    break
                j = k + 1
                if j < len(words) and words[j] in ('class', 'struct'):
                    j += 1
                # skip API macros and attributes: the type's name is the last identifier before ':' '{' or the end
                name = None
                qualified = False
                while j < len(words) and words[j] not in (':', '{', ';', '('):
                    if is_ident(words[j]):
                        name = (words[j], stmt[j][1])
                        qualified = j > 0 and words[j - 1] == '::'
                    j += 1
                if qualified and ends_with_brace:
                    # 'struct AOuter::FInner {': a nested class defined out of line, not a file-local type
                    return ('type', name[0])
                if qualified:
                    return 'block'
                if ends_with_brace and name:
                    add_def(name[0], 'enum' if words[k] == 'enum' else 'type', name[1], True)
                    return ('enum' if words[k] == 'enum' and (k + 1 >= len(words) or words[k + 1] not in ('class', 'struct')) else 'type', name[0])
                if ends_with_brace:
                    return ('enum' if words[k] == 'enum' and (k + 1 >= len(words) or words[k + 1] not in ('class', 'struct')) else 'type', None)
                if not ends_with_brace and j + 1 < len(words):
                    break  # 'struct X Var;' style: treat as a declaration below
                return 'block'
        # macros at namespace scope: DEFINE_LOG_CATEGORY_STATIC(Name, ...)
        if words[0] in ('DEFINE_LOG_CATEGORY_STATIC', 'DECLARE_LOG_CATEGORY_CLASS', 'DEFINE_LOG_CATEGORY') and len(words) > 2:
            add_def(words[2], 'log', stmt[2][1], True)
            return 'block'
        if re.fullmatch(r'[A-Z][A-Z0-9_]+', words[0]) and len(words) > 1 and words[1] == '(':
            return 'block'
        # the declarator: the first top-level '(' or '=' or '{' or '['
        eq = next((k for k in tops if words[k] in ('=', '{')), None)
        par = next((k for k in tops if words[k] == '('), None)
        if par is not None and (eq is None or par < eq):
            # a function (or 'T Name(args)' direct-initialised variable)
            k = par - 1
            if k < 0 or not is_ident(words[k]):
                return 'block'
            if k >= 2 and words[k - 1] == '::' and is_ident(words[k - 2]):
                info.methods_of.add(words[k - 2])
            if k >= 1 and words[k - 1] in ('::', '~', 'operator'):
                # a member definition: its parameters are locals for the shadow check
                end = matching(stmt, par)
                if ends_with_brace:
                    for nm in param_names(stmt[par + 1:end]):
                        info.locals.append((func_path(), nm[0], nm[1]))
                return 'block'
            name = words[k]
            end = matching(stmt, par)
            inner = stmt[par + 1:end]
            looks_like_call = inner and all(not is_ident(t) or t in ('true', 'false') for t, _ in inner[:1]) \
                and inner[0][0] not in (')',) and not ends_with_brace and (inner[0][0][0].isdigit() or inner[0][0] in ('""', 'TEXT'))
            # 'const T Name(args)' is a variable; 'const T* Name(T A)' or 'const T Name()' declares a function
            params_like = not inner or any(is_ident(inner[j][0]) and inner[j + 1][0] not in ('(', ')', ',', '::', '.', '->')
                                           and (is_ident(inner[j + 1][0]) or inner[j + 1][0] in ('*', '&', '&&', '<'))
                                           for j in range(len(inner) - 1)) or inner[0][0] in ('const', 'int', 'float',
                                                                                                'double', 'bool', 'char', 'unsigned', 'void')
            const_var = (('const' in words[:k] or 'constexpr' in words[:k]) and not ends_with_brace
                         and 'extern' not in words and not params_like)
            if looks_like_call or const_var or (inner and inner[0][0] == 'TEXT'):
                add_def(name, 'var', stmt[k][1], True)
                info.vars.append((ns_path(), name, stmt[k][1]))
                return 'block'
            if ends_with_brace:
                for nm in param_names(inner):
                    info.locals.append((func_path(), nm[0], nm[1]))
            add_def(name, 'func', stmt[k][1], anon or static or inline or bool(re.search(r'\btemplate\b', ' '.join(w for w, _ in stmt[:1]))),
                    param_types(inner))
            return 'block'
        # a variable: the name before the initialiser (or the last identifier); several declarators split by ','
        decl_ends = []
        angle = 0
        in_init = False
        for k in tops:
            w = words[k]
            if w == '=':
                in_init = True
            elif not in_init and w == '<':
                angle += 1
            elif not in_init and w in ('>', '>>'):
                angle -= len(w)
            elif w == ',' and angle <= 0:
                decl_ends.append(k)
                in_init = False
                angle = 0
        starts = [0] + [k + 1 for k in decl_ends]
        first = True
        for s_i, s in enumerate(starts):
            e = decl_ends[s_i] if s_i < len(decl_ends) else len(words)
            seg = list(range(s, e))
            name = None
            for k in seg:
                if words[k] in ('=', '{', '['):
                    break
                if is_ident(words[k]):
                    name = k
            if name is None:
                continue
            if first and name > s and words[name - 1] == '::':
                return 'block'  # a static member's definition
            first = False
            internal = anon or static or 'const' in words or 'constexpr' in words
            internal = internal and 'extern' not in words
            add_def(words[name], 'var', stmt[name][1], internal or True)
            info.vars.append((ns_path(), words[name], stmt[name][1]))
        return 'block'

    def matching(stmt, k):
        depth = 0
        for j in range(k, len(stmt)):
            if stmt[j][0] in '([{':
                depth += 1
            elif stmt[j][0] in ')]}':
                depth -= 1
                if depth == 0:
                    return j
        return len(stmt)

    def member_name(cls, stmt):
        # UPROPERTY(...) / UFUNCTION(...) and the like before the declaration
        while len(stmt) > 1 and re.fullmatch(r'[A-Z][A-Z0-9_]+', stmt[0][0]) and stmt[1][0] == '(':
            stmt = stmt[matching(stmt, 1) + 1:]
        words = [w for w, _ in stmt]
        tops = list(top_level(stmt))
        cut = next((k for k in tops if words[k] in ('(', '=', '{', '[', ':')), len(words))
        for k in range(cut - 1, -1, -1):
            if is_ident(words[k]):
                info.class_members[cls].add(words[k])
                break

    # block-scope local declarations, collected per statement inside function bodies
    def block_statement(stmt, lambdas_only=False):
        words = [t for t, _ in stmt]
        if len(words) > 2 and words[0] == 'using' and words[1] == 'namespace':
            info.local_usings.append(('::'.join(w for w in words[2:] if w not in ('::', ';')), stmt[0][1]))
            open_usings.append((len(stack), stmt[0][1]))
            info.using_path[stmt[0][1]] = func_path()
        # lambdas' parameter lists: '] (' ... ')'
        for k in range(len(words) - 1):
            if words[k] == ']' and words[k + 1] == '(':
                end = matching(stmt, k + 1)
                for nm in param_names(stmt[k + 2:end]):
                    info.locals.append((func_path(), nm[0], nm[1]))
        if lambdas_only:
            return
        for k in range(1, len(words) - 1):
            w = words[k]
            if not is_ident(w):
                continue
            nxt = words[k + 1]
            if nxt not in ('=', ';', '{', ',', ')', ':', '(', '['):
                continue
            prev = words[k - 1]
            if prev in NOT_DECL_PREV:
                continue
            if is_ident(prev) or prev in ('auto', 'int', 'float', 'double', 'bool', 'char', 'unsigned', 'long', 'short',
                                          'const', 'constexpr', 'signed'):
                pass
            elif prev in ('*', '&', '&&', '>'):
                # a type before it: identifiers, '::', '<...>', 'const', '*', '&' back to a statement boundary
                j = k - 1
                angle = 0
                ok = True
                while j >= 0 and words[j] not in (';', '{', '}', '(', ','):
                    t = words[j]
                    if t == '>':
                        angle += 1
                    elif t == '<':
                        angle -= 1
                    elif t == '>>':
                        angle += 2
                    elif not (is_ident(t) or t in ('::', '*', '&', '&&', 'const', 'auto', 'int', 'float', 'double',
                                                   'bool', 'unsigned', 'char', 'static', 'constexpr')):
                        ok = False
                        break
                    j -= 1
                if not ok or angle != 0 or j == k - 2:
                    continue
                if j >= 0 and words[j] == ',':
                    # 'f(a, B * C)': an argument, not a declaration, unless the ',' is in a for's or a lambda's
                    # parentheses or splits declarators at the top of the statement
                    depth = 0
                    q = j - 1
                    while q >= 0:
                        if words[q] == ')':
                            depth += 1
                        elif words[q] == '(':
                            if depth == 0:
                                break
                            depth -= 1
                        q -= 1
                    if q >= 0 and not (q >= 1 and words[q - 1] in ('for', ']')):
                        continue
            else:
                continue
            if prev == 'const' and k >= 2 and words[k - 2] in (')',):
                continue
            # 'Type Name' only after a boundary-ish start: the token two before must not be an operator of an
            # expression like 'a < b' (handled roughly by requiring the start to look like a type)
            j = k - 1
            ok = True
            while j >= 0 and words[j] not in (';', '{', '}', '(', ','):
                t = words[j]
                if t in ('=', '+', '-', '/', '%', '?', '!', '|', '||', '^', '.', '->', 'return', '==', '!=', '<=', '>=',
                         '+=', '-=', '*=', '/=', '<<', 'case', '.'):
                    ok = False
                    break
                j -= 1
            if ok and j >= 0 and words[j] == '(' and j >= 1 and words[j - 1] not in ('for', 'if', 'while', 'switch'):
                # inside a call's arguments: 'f(a b)' is not C++, but 'f(Type Name)' only appears in declarations
                if not (j >= 1 and words[j - 1] == ']'):
                    ok = False
            if ok:
                info.locals.append((func_path(), w, stmt[k][1]))

    for k, (t, _) in enumerate(toks):
        if is_ident(t) and (k == 0 or toks[k - 1][0] not in ('::', '.', '->')):
            info.uses.add(t)
            info.use_lines[t].append(toks[k][1])
    while i < n:
        t, ln = toks[i]
        if t == '{' and (at_ns_scope() or stack[-1][0] == 'type') and \
                sum(1 if w in '([' else -1 if w in ')]' else 0 for w, _ in stmt) > 0:
            # a lambda's body inside a declaration's parentheses: a block; the declaration goes on after it
            block_statement(stmt + [('{', ln)], lambdas_only=at_ns_scope() or stack[-1][0] == 'type')
            stack.append(('inexpr', stmt))
            stmt = []
            i += 1
            continue
        if t == '{':
            if at_ns_scope():
                kind = decl_statement(stmt, True)
                if kind == 'ns':
                    words = [w for w, _ in stmt]
                    name = '::'.join(w for w in words[1:] if is_ident(w) and w != 'inline') or None
                    stack.append(('ns', name))
                elif kind == 'extern':
                    stack.append(('extern', None))
                elif isinstance(kind, tuple):
                    stack.append(kind)
                else:
                    # a function body or an initialiser
                    stack.append(('block', None))
                stmt = []
            elif stack and stack[-1][0] in ('type',):
                if stack[-1][1]:
                    member_name(stack[-1][1], stmt)
                # a member function body inside a class: its parameters are locals
                words = [w for w, _ in stmt]
                tops = list(top_level(stmt))
                par = next((k for k in tops if words[k] == '('), None)
                if par is not None:
                    end = matching(stmt, par)
                    for nm in param_names(stmt[par + 1:end]):
                        info.locals.append((func_path(), nm[0], nm[1]))
                stack.append(('block', None))
                stmt = []
            elif stack and stack[-1][0] == 'enum':
                stack.append(('block', None))
            else:
                block_statement(stmt + [('{', ln)])
                stmt = []
                stack.append(('block', None))
            i += 1
            continue
        if t == '}':
            while open_usings and open_usings[-1][0] >= len(stack):
                info.using_end[open_usings.pop()[1]] = ln
            if stack:
                top = stack.pop()
                if top[0] == 'inexpr':
                    block_statement(stmt)
                    stmt = top[1] + [('{}', ln)]
                    i += 1
                    continue
                if top[0] == 'enum':
                    # unscoped enumerators leak into the enclosing namespace
                    words = [w for w, _ in stmt]
                    expect = True
                    depth = 0
                    for k, w in enumerate(words):
                        if w in '([':
                            depth += 1
                        elif w in ')]':
                            depth -= 1
                        elif depth == 0 and w == ',':
                            expect = True
                        elif depth == 0 and expect and is_ident(w):
                            if at_ns_scope():
                                add_def(w, 'enumerator', stmt[k][1], True)
                            expect = False
                elif top[0] == 'block' and not at_ns_scope():
                    block_statement(stmt)
            stmt = []
            i += 1
            # 'struct {...} Name;' and the ';' after a class are swallowed by the next statement
            continue
        if t == ';' and stack and stack[-1][0] == 'type' and stack[-1][1]:
            member_name(stack[-1][1], stmt)
        if t == ';':
            if at_ns_scope():
                decl_statement(stmt, False)
            elif stack and stack[-1][0] in ('block', 'inexpr'):
                block_statement(stmt + [(';', ln)])
            stmt = []
            i += 1
            continue
        if at_ns_scope() and not stmt and re.fullmatch(r'[A-Z][A-Z0-9_]+', t) and i + 1 < n and toks[i + 1][0] == '(':
            # a macro invocation at namespace scope, maybe without its ';'
            j = i + 1
            depth = 0
            while j < n:
                if toks[j][0] == '(':
                    depth += 1
                elif toks[j][0] == ')':
                    depth -= 1
                    if depth == 0:
                        break
                j += 1
            seg = toks[i:j + 1]
            if t == 'DEFINE_LOG_CATEGORY_STATIC' and len(seg) > 2:
                add_def(seg[2][0], 'log', seg[2][1], True)
            i = j + 1
            if i < n and toks[i][0] == ';':
                i += 1
            continue
        if stack and stack[-1][0] == 'block' and t == ':' and stmt and stmt[0][0] in ('case', 'default', 'public', 'private', 'protected'):
            stmt = []
            i += 1
            continue
        if stack and stack[-1][0] == 'type' and t == ':' and len(stmt) == 1 and stmt[0][0] in ('public', 'private', 'protected'):
            stmt = []
            i += 1
            continue
        stmt.append((t, ln))
        i += 1
    return info


def main():
    verbose = '-v' in sys.argv
    files = []
    for d, _, fs in os.walk(ROOT):
        for f in fs:
            if f.endswith('.cpp'):
                files.append(os.path.join(d, f))
    files.sort()
    headers = []
    for d, _, fs in os.walk(ROOT):
        for f in fs:
            if f.endswith('.h'):
                headers.append(os.path.join(d, f))
    members = collections.defaultdict(set)  # namespace path -> names
    what = collections.defaultdict(set)     # (namespace path, name) -> {(kind, signature or target)}
    ns_vars = collections.defaultdict(set)  # namespace path -> its variables (headers and .cpp files)
    for f in sorted(headers):
        hi = parse(os.path.relpath(f, ROOT), open(f, encoding='utf-8', errors='ignore').read())
        for path, name, line in hi.vars:
            ns_vars[path].add(name)
        for path, name in hi.members:
            members[path].add(name)
        for k, v in hi.what.items():
            what[k] |= v
    infos = []
    for f in files:
        rel = os.path.relpath(f, ROOT)
        infos.append(parse(rel, open(f, encoding='utf-8', errors='ignore').read()))

    # names defined file-locally in 2+ files
    by_name = collections.defaultdict(lambda: collections.defaultdict(list))
    for fi in infos:
        for path, name, kind, line in fi.defs:
            by_name[(path, name)][fi.rel].append((kind, line))
        if verbose:
            print('%s: %s' % (fi.rel, ', '.join(sorted(set(n for _, n, _, _ in fi.defs)))))
    dups = {k: v for k, v in by_name.items()
            if len(v) > 1 and sum(1 for ls in v.values() if any(kind != 'using' for kind, _ in ls)) >= 1
            and not all(all(kind == 'using' for kind, _ in ls) for ls in v.values())}
    # several using-declarations and one definition: still a clash (the definition against the using-declarations)
    for (path, name), where in sorted(dups.items(), key=lambda kv: (kv[0][1], kv[0][0])):
        q = (path + '::' if path else '') + name
        print('duplicate %s: %s' % (q, ', '.join('%s:%d (%s)' % (f, ls[0][1], ls[0][0]) for f, ls in sorted(where.items()))))

    # -Wshadow: a namespace-scope variable of one file, a local or a parameter of the same name in another
    var_files = collections.defaultdict(list)
    for fi in infos:
        for path, name, line in fi.vars:
            var_files[name].append((fi.rel, path, line))
    shadows = collections.defaultdict(set)
    for fi in infos:
        for path, name, line in fi.locals:
            for vf, vpath, vline in var_files.get(name, ()):
                if vf == fi.rel:
                    continue
                # visible when the variable's namespace encloses the local's
                if vpath == '' or path == vpath or path.startswith(vpath + '::'):
                    shadows[(name, '%s:%d' % (vf, vline))].add('%s:%d' % (fi.rel, line))
    # -Wshadow through a file-scope using-directive: X's variables are then seen from every later file, and a local
    # or a parameter of that name in another file shadows them
    for fi in infos:
        for path, name, line in fi.vars:
            ns_vars[path].add(name)
    def in_force(upath, path):
        """Does a namespace-scope using-directive standing in namespace upath reach code in namespace path?"""
        return upath == '' or path == upath or path.startswith(upath + '::')

    for fi in infos:
        for ns, uline in fi.usings:
            upath = fi.using_path.get(uline, '')
            names = set()
            for path in ns_vars:
                if path == ns or path.endswith('::' + ns):
                    names |= ns_vars[path]
            for other in infos:
                if other is fi:
                    continue
                for path, name, line in other.locals:
                    if name in names and in_force(upath, path):
                        shadows[(name, 'namespace %s, through using namespace at %s:%d' % (ns, fi.rel, uline))].add(
                            '%s:%d' % (other.rel, line))
    for (name, var), locs in sorted(shadows.items()):
        locs = sorted(locs)
        print('shadow %s (%s) by %s%s' % (name, var, ', '.join(locs[:6]), ' and %d more' % (len(locs) - 6) if len(locs) > 6 else ''))

    for fi in infos:
        for path, name in fi.members:
            members[path].add(name)
        for k, v in fi.what.items():
            what[k] |= v

    def ns_of(ns):
        return [path for path in members if path == ns or path.endswith('::' + ns)]

    def clash(a, b):
        """Do two sets of declarations of one name make an unqualified use ambiguous? Functions of other parameter
        types overload; aliases of one type are one type."""
        for ka, wa in a:
            for kb, wb in b:
                if ka == kb == 'func' and wa != wb:
                    continue
                if ka == kb == 'alias' and wa == wb:
                    continue
                return True
        return False

    def what_in(ns, name):
        out = set()
        for path in ns_of(ns):
            out |= what.get((path, name), set())
        return out

    file_what = collections.defaultdict(set)  # (file, name) -> what, for the global namespace's file-local names
    for fi in infos:
        for (path, name), v in fi.what.items():
            if path == '':
                file_what[(fi.rel, name)] |= v

    # names a using-directive brings in that another file keeps to itself in the global namespace: ambiguous
    # unqualified uses in a unity file
    global_locals = collections.defaultdict(list)
    for fi in infos:
        for path, name, kind, line in fi.defs:
            if path == '' and kind != 'using':
                global_locals[name].append('%s:%d' % (fi.rel, line))
    def uses_in(fi, name, line):
        """Is name used unqualified where the using-directive at line is in force?"""
        end = fi.using_end.get(line, 10 ** 9)
        return any(line < l <= end for l in fi.use_lines.get(name, ()))

    ambiguous = []
    for fi in infos:
        for ns, line, file_scope in [(u, l, True) for u, l in fi.usings] + [(u, l, False) for u, l in fi.local_usings]:
            names = set()
            for path, ms in members.items():
                if path == ns or path.endswith('::' + ns):
                    names |= ms
            for name in sorted(names):
                if not file_scope and not uses_in(fi, name, line):
                    continue
                others = [w for w in global_locals.get(name, ()) if not w.startswith(fi.rel + ':')
                          and clash(what_in(ns, name), file_what[(w.rsplit(':', 1)[0], name)])]
                if others:
                    ambiguous.append('ambiguous %s: using namespace %s at %s:%d, and file-local in %s'
                                     % (name, ns, fi.rel, line, ', '.join(others)))
    # two file-scope using-directives in different files: what both namespaces have is ambiguous in the later file
    def names_of(ns):
        out = set()
        for path, ms in members.items():
            if path == ns or path.endswith('::' + ns):
                out |= ms
        return out
    # (a file-scope directive stays on for every later file; a directive in a function only for that function)
    file_usings = [(fi, ns, line) for fi in infos for ns, line in fi.usings]
    all_usings = file_usings + [(fi, ns, line) for fi in infos for ns, line in fi.local_usings]
    seen_pairs = set()
    for fa, nsa, la in file_usings:
        for fb, nsb, lb in all_usings:
            if fa is fb or nsa == nsb or nsa.endswith('::' + nsb) or nsb.endswith('::' + nsa):
                continue
            key = tuple(sorted([(fa.rel, la), (fb.rel, lb)]))
            if key in seen_pairs:
                continue
            seen_pairs.add(key)
            pa, pb = fa.using_path.get(la, ''), fb.using_path.get(lb, '')
            b_file_scope = (nsb, lb) in fb.usings
            if not (in_force(pa, pb) or (b_file_scope and in_force(pb, pa))):
                continue
            both = names_of(nsa) & names_of(nsb)
            for name in sorted(both):
                used = uses_in(fa, name, la) or uses_in(fb, name, lb)
                if used and clash(what_in(nsa, name), what_in(nsb, name)):
                    ambiguous.append('ambiguous %s: using namespace %s at %s:%d and using namespace %s at %s:%d'
                                     % (name, nsa, fa.rel, la, nsb, fb.rel, lb))
    for a in ambiguous:
        print(a)

    # file-local names in the global namespace that hide Unreal's own global types (FFrame in GENERATED_BODY)
    hiding = []
    for fi in infos:
        for path, name, kind, line in fi.defs:
            if path == '' and name in UNREAL_GLOBALS:
                hiding.append('unreal name %s defined file-locally at %s:%d' % (name, fi.rel, line))
    for h in hiding:
        print(h)

    # using namespace at file scope
    usings = [(fi.rel, ns, line) for fi in infos for ns, line in fi.usings]
    for rel, ns, line in usings:
        print('note: using namespace %s at file scope: %s:%d' % (ns, rel, line))

    print('%d files, %d duplicated names, %d shadowed variables, %d ambiguous via using-directives, '
          '%d file-scope using-directives' % (len(infos), len(dups), len(shadows), len(ambiguous), len(usings)))
    return 1 if (dups or shadows or ambiguous or hiding) else 0


if __name__ == '__main__':
    sys.exit(main())
