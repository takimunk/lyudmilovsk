#!/usr/bin/env python3
"""Fails when a member function's parameter or local variable is named like a field of its own class (docs/testing.md).

The Mac builds the game with clang's -Wshadow as an error, and the most common way new code breaks it is a local or a
parameter named like a member: `void ASeedHandful::LieScattered(const FVector& Where, float Radius)` while the class
has `static constexpr float Radius`. The cloud compiles only the plain-C++ models, so this reads the Unreal code.

What it matches is what clang's -Wshadow says (checked with clang 18, the same rules as the Mac's Apple clang):
  * in a non-static member function (defined in the class or as `Class::Func(...)` anywhere): a parameter, a local, a
    range-for variable, a structured binding, an if/switch/for init variable named like a field (any access) or a
    static data member of the class, or of a class it is nested in;
  * in a static member function only static data members count (fields are not visible there);
  * constructors' parameters are NOT reported (that's -Wshadow-field-in-constructor, not in -Wshadow; `X(X)` in an init
    list is a known Unreal pattern); a constructor body's locals are;
  * a lambda's parameters and locals count only when it captures `this` explicitly ([this], [=, this], [&, this]);
    clang ignores those of a lambda that doesn't;
  * fields of BASE classes are NOT reported: clang -Wshadow doesn't warn for them (`int Tags` in an AActor method is
    fine). `--with-bases` also lists those (repo bases plus a small curated list of engine base members) as notes,
    for whoever wants to be stricter than the compiler.
Local classes inside functions are skipped. A token-level reader (tools/cpp_lex.py), not a compiler: KNOWN below lists
accepted exceptions with a reason.

  tools/check_member_shadow.py               report, exit 1 on a finding
  tools/check_member_shadow.py --with-bases  also print inherited-member notes (never fail)
  tools/check_member_shadow.py -v            also print how many classes and functions were read
"""
import collections
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cpp_lex import lex, LexError, source_files  # noqa: E402

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
SRC = os.path.join(ROOT, 'unreal', 'Lyudmilovsk', 'Source')

# (relative path, function, name): accepted, with the reason. Empty: the tree is clean.
KNOWN = {}

# Public/protected members of engine bases that a local could meet (only used by --with-bases: clang doesn't warn for
# inherited fields). Kept short and certain (UE 5.x headers).
ENGINE_BASES = {
    'UObjectBase': [], 'UObjectBaseUtility': [], 'UObject': [],
    'AActor': ['Tags', 'RootComponent', 'Layers', 'Children', 'Owner', 'Instigator', 'PrimaryActorTick',
               'bHidden', 'bCanBeDamaged', 'InitialLifeSpan', 'CustomTimeDilation', 'NetUpdateFrequency',
               'InputComponent', 'OnDestroyed', 'OnActorBeginOverlap', 'OnActorEndOverlap', 'OnActorHit',
               'OnTakeAnyDamage', 'OnEndPlay', 'SpriteScale', 'bReplicates', 'AutoReceiveInput', 'InputPriority'],
    'APawn': ['Controller', 'AutoPossessPlayer', 'AutoPossessAI', 'AIControllerClass', 'BaseEyeHeight',
              'bUseControllerRotationPitch', 'bUseControllerRotationYaw', 'bUseControllerRotationRoll'],
    'ACharacter': ['CharacterMovement', 'Mesh', 'CapsuleComponent', 'JumpMaxCount', 'JumpMaxHoldTime',
                   'JumpCurrentCount', 'bPressedJump', 'BaseTranslationOffset', 'BaseRotationOffset',
                   'LandedDelegate', 'MovementModeChangedDelegate', 'OnCharacterMovementUpdated',
                   'CrouchedEyeHeight', 'bIsCrouched'],
    'AController': ['PlayerState', 'ControlRotation', 'Pawn', 'Character', 'TransformComponent'],
    'APlayerController': ['Player', 'PlayerCameraManager', 'PlayerInput', 'MyHUD', 'bShowMouseCursor',
                          'bEnableClickEvents', 'bEnableMouseOverEvents', 'InputYawScale_DEPRECATED'],
    'UActorComponent': ['PrimaryComponentTick', 'ComponentTags', 'AssetUserData', 'bAutoActivate',
                        'OnComponentActivated', 'OnComponentDeactivated', 'bWantsInitializeComponent'],
    'USceneComponent': ['AttachParent', 'AttachChildren', 'AttachSocketName', 'RelativeLocation',
                        'RelativeRotation', 'RelativeScale3D', 'ComponentVelocity', 'Mobility',
                        'bAbsoluteLocation', 'bAbsoluteRotation', 'bAbsoluteScale', 'bVisible',
                        'bHiddenInGame', 'PhysicsVolumeChangedDelegate', 'TransformUpdated'],
    'UPrimitiveComponent': ['BodyInstance', 'OnComponentHit', 'OnComponentBeginOverlap', 'OnComponentEndOverlap',
                            'LightingChannels', 'CastShadow', 'MinDrawDistance', 'LDMaxDrawDistance',
                            'CachedMaxDrawDistance', 'TranslucencySortPriority', 'BoundsScale'],
    'USubsystem': [], 'UGameInstanceSubsystem': [], 'UWorldSubsystem': [], 'UTickableWorldSubsystem': [],
    'ULocalPlayerSubsystem': [], 'UEngineSubsystem': [],
    'UUserWidget': ['ColorAndOpacity', 'ForegroundColor', 'Padding', 'Priority', 'bIsFocusable', 'WidgetTree'],
    'UAnimInstance': ['RootMotionMode', 'OnMontageBlendingOut', 'OnMontageStarted', 'OnMontageEnded'],
}

KEYWORDS = set('''alignas alignof and asm auto bool break case catch char char8_t char16_t char32_t class co_await
co_return co_yield concept const consteval constexpr constinit const_cast continue decltype default delete do double
dynamic_cast else enum explicit export extern false float for friend goto if inline int long mutable namespace new
noexcept not nullptr operator or private protected public register reinterpret_cast requires return short signed
sizeof static static_assert static_cast struct switch template this thread_local throw true try typedef typeid typename
union unsigned using virtual void volatile wchar_t while final override'''.split())
DECL_SPEC = {'const', 'constexpr', 'static', 'volatile', 'unsigned', 'signed', 'long', 'short', 'typename',
             'thread_local', 'register', 'mutable', 'inline', 'consteval', 'constinit', 'struct', 'class', 'enum'}
BUILTIN_TYPES = {'auto', 'bool', 'char', 'int', 'float', 'double', 'void', 'long', 'short', 'unsigned', 'signed',
                 'wchar_t', 'char16_t', 'char32_t', 'char8_t'}
NOT_A_TYPE = (KEYWORDS - BUILTIN_TYPES - {'const', 'constexpr', 'static', 'typename', 'struct', 'class', 'enum',
                                           'volatile', 'thread_local', 'mutable', 'inline'}) | {'case', 'default'}
CLOSE = {'(': ')', '[': ']', '{': '}'}


class Cls:
    def __init__(self, name, path, line, outer):
        self.name, self.path, self.line, self.outer = name, path, line, outer
        self.fields = set()          # non-static data members
        self.statics = set()         # static data members
        self.static_methods = set()
        self.methods = set()         # non-static
        self.bases = []


def match_close(t, i):
    """index of the token closing the bracket at t[i]"""
    o = t[i][1]
    c = CLOSE[o]
    d = 0
    for j in range(i, len(t)):
        v = t[j][1]
        if t[j][0] == 'punct':
            if v == o:
                d += 1
            elif v == c:
                d -= 1
                if d == 0:
                    return j
    return len(t) - 1


def skip_angle(t, i):
    """t[i] is '<' after a template name: index after the matching '>'"""
    d = 0
    j = i
    while j < len(t):
        v = t[j][1] if t[j][0] == 'punct' else None
        if v == '<':
            d += 1
        elif v == '>':
            d -= 1
        elif v == '>>':
            d -= 2
        elif v in ('(', '[', '{'):
            j = match_close(t, j)
        elif v in (';', '}', ')'):
            return j
        j += 1
        if d <= 0:
            return j
    return j


def split_top(t, a, b, sep=','):
    """split t[a:b] at top-level separators (outside () [] {} and <> after an identifier)"""
    parts, s, j, ang = [], a, a, 0
    while j < b:
        k, v = t[j][0], t[j][1]
        if k == 'punct':
            if v in ('(', '[', '{'):
                j = match_close(t, j) + 1
                continue
            if v == '<' and j > a and t[j - 1][0] == 'id':
                ang += 1
            elif v == '>' and ang:
                ang -= 1
            elif v == '>>' and ang:
                ang = max(0, ang - 2)
            elif v == sep and ang == 0:
                parts.append((s, j))
                s = j + 1
        j += 1
    parts.append((s, b))
    return parts


def param_names(t, a, b):
    """named parameters in the list t[a:b] (inside the parentheses): [(name, line)]"""
    out = []
    for s, e in split_top(t, a, b):
        # cut a default value
        for j in range(s, e):
            if t[j][0] == 'punct' and t[j][1] == '=':
                e = j
                break
        # an array parameter: the name before '['
        for j in range(s, e):
            if t[j][0] == 'punct' and t[j][1] == '[':
                e = j
                break
        if e - s < 2:
            continue
        last, prev = t[e - 1], t[e - 2]
        if last[0] != 'id' or last[1] in KEYWORDS:
            continue
        if prev[0] == 'id' and prev[1] in DECL_SPEC - {'struct', 'class', 'enum'}:
            continue      # `const FString`, `unsigned int`
        if prev[0] == 'punct' and prev[1] not in ('*', '&', '&&', '>', '>>'):
            continue      # `Foo::Bar` (unnamed), `(*Fn)`
        out.append((last[1], last[2]))
    return out


def parse_decl_at(t, i, end, header=False):
    """A declaration starting at t[i]? -> ([(name, line)], index after the type and first name) or None. In a control
    statement's header (header=True) only `Type Name =`, `Type Name{` and `Type Name :` (range-for) count."""
    j = i
    seen_type = False
    while j < end and t[j][0] == 'id' and t[j][1] in DECL_SPEC:
        j += 1
    if j >= end or t[j][0] != 'id' or t[j][1] in NOT_A_TYPE:
        if j < end and t[j][0] == 'punct' and t[j][1] == '::':
            pass
        else:
            return None
    # the type: [::] id (:: id)* [<...>] (:: id ...)*, or builtin words
    if t[j][0] == 'punct' and t[j][1] == '::':
        j += 1
    while j < end:
        if t[j][0] != 'id' or t[j][1] in NOT_A_TYPE:
            return None
        j += 1
        seen_type = True
        if j < end and t[j][1] == '<' and t[j][0] == 'punct':
            j = skip_angle(t, j)
        if j < end and t[j][0] == 'punct' and t[j][1] == '::':
            j += 1
            continue
        # builtin multi-word types: unsigned long long, long double
        if t[j - 1][1] in BUILTIN_TYPES and j < end and t[j][0] == 'id' and t[j][1] in BUILTIN_TYPES:
            continue
        break
    if not seen_type:
        return None
    # cv, pointers, references
    while j < end and ((t[j][0] == 'punct' and t[j][1] in ('*', '&', '&&')) or (t[j][0] == 'id' and t[j][1] in ('const', 'volatile'))):
        j += 1
    if j >= end:
        return None
    # structured binding
    if t[j][0] == 'punct' and t[j][1] == '[' and t[i][1] in ('auto', 'const') or (t[j][1] == '[' and any(t[x][1] == 'auto' for x in range(i, j))):
        if t[j][0] == 'punct' and t[j][1] == '[':
            k = match_close(t, j)
            if k + 1 < end and t[k + 1][0] == 'punct' and t[k + 1][1] in ('=', ':', '{', '('):
                names = [(t[x][1], t[x][2]) for x in range(j + 1, k) if t[x][0] == 'id']
                return names, k + 1
        return None
    if t[j][0] != 'id' or t[j][1] in KEYWORDS:
        return None
    if j + 1 >= end:
        return None
    nxt = t[j + 1]
    if nxt[0] != 'punct' or nxt[1] not in (('=', '{', ':') if header else ('=', ';', '(', '{', '[', ',')):
        return None
    if nxt[1] == '(':
        # `Type Name(args)`: a variable with constructor args. `Foo Bar(` where Foo isn't a type would be a call:
        # only take it when the type looks declared (builtin or capitalised, or has a qualifier/pointer)
        pass
    return [(t[j][1], t[j][2])], j + 1


def more_declarators(t, j, end):
    """after the first declarator of a declaration statement: the following ones up to ';'"""
    out = []
    # find the end of this statement at top level
    k = j
    while k < end:
        v = t[k][1]
        if t[k][0] == 'punct' and v in ('(', '[', '{'):
            k = match_close(t, k) + 1
            continue
        if t[k][0] == 'punct' and v == ';':
            break
        k += 1
    parts = split_top(t, j, k)
    for s, e in parts[1:]:
        x = s
        while x < e and t[x][0] == 'punct' and t[x][1] in ('*', '&', '&&'):
            x += 1
        if x < e and t[x][0] == 'id' and t[x][1] not in KEYWORDS and (x + 1 == e or t[x + 1][1] in ('=', '[', '{', '(')):
            out.append((t[x][1], t[x][2]))
    return out


def scan_body(t, a, b, check, hits, ctx):
    """declarations in the body t[a:b] (exclusive of the braces); check(name, line) reports"""
    starts = True
    ctrl_close = {}
    j = a
    while j < b:
        k, v = t[j][0], t[j][1]
        if k == 'punct' and v == '[' and is_lambda_intro(t, j):
            j = scan_lambda(t, j, b, check, hits, ctx)
            starts = False
            continue
        if k == 'id' and v in ('struct', 'class', 'union', 'enum') and starts:
            # a local type: skip its body
            x = j + 1
            while x < b and not (t[x][0] == 'punct' and t[x][1] in ('{', ';')):
                x += 1
            if x < b and t[x][1] == '{':
                j = match_close(t, x) + 1
                starts = False
                continue
        if k == 'id' and v in ('if', 'for', 'while', 'switch') and j + 1 < b and t[j + 1][1] == '(':
            c = match_close(t, j + 1)
            ctrl_close[c] = True
            # the header: init-statement / condition / range-for declaration
            hs, he = j + 2, c
            for s, e in split_top(t, hs, he, ';'):
                d = parse_decl_at(t, s, e, True) if s < e else None
                if d:
                    for nm, ln in d[0]:
                        check(nm, ln)
                    for nm, ln in more_declarators(t, d[1], e):
                        check(nm, ln)
                # lambdas inside the header
                x = s
                while x < e:
                    if t[x][0] == 'punct' and t[x][1] == '[' and is_lambda_intro(t, x):
                        x = scan_lambda(t, x, e, check, hits, ctx)
                        continue
                    x += 1
            j = c + 1
            starts = True
            continue
        if starts:
            d = parse_decl_at(t, j, b)
            if d:
                for nm, ln in d[0]:
                    check(nm, ln)
                for nm, ln in more_declarators(t, d[1], b):
                    check(nm, ln)
                j = d[1]
                starts = False
                continue
        starts = (k == 'punct' and v in ('{', '}', ';')) or (k == 'id' and v in ('else', 'do')) or \
                 (k == 'punct' and v == ':' and j > a and t[j - 1][1] in ('public', 'private', 'protected', 'default'))
        j += 1


def is_lambda_intro(t, j):
    if j == 0:
        return True
    p = t[j - 1]
    if p[0] == 'id' and p[1] not in ('return', 'case', 'else', 'do', 'co_return', 'co_yield'):
        return False          # A[i], Foo()[0]
    if p[0] == 'punct' and p[1] in (')', ']', '>'):
        return False
    if p[0] in ('str', 'num', 'chr'):
        return False
    k = match_close(t, j)
    return k + 1 < len(t) and t[k + 1][1] in ('(', '{', 'mutable', '->')


def scan_lambda(t, j, b, check, hits, ctx):
    k = match_close(t, j)
    caps = [x[1] for x in t[j + 1:k]]
    with_this = 'this' in caps
    x = k + 1
    params = None
    if x < b and t[x][1] == '(':
        pc = match_close(t, x)
        params = (x + 1, pc)
        x = pc + 1
    while x < b and t[x][1] != '{':
        x += 1
    if x >= b:
        return x
    bc = match_close(t, x)
    if with_this:
        if params:
            for nm, ln in param_names(t, params[0], params[1]):
                check(nm, ln)
        scan_body(t, x + 1, bc, check, hits, ctx)
    # a lambda without `this`: clang doesn't look (its nested [this] lambdas can't capture this either)
    return bc + 1


def read_classes(path, toks, classes):
    """class/struct definitions and their members; also returns the inline member function bodies"""
    inline = []   # (cls, name, is_ctor, is_static, params(a,b), body(a,b))
    stack = []    # ('class', Cls, open index) or ('other', None, open index)

    def cur_class():
        return stack[-1][1] if stack and stack[-1][0] == 'class' else None

    t = toks
    n = len(t)
    i = 0
    stmt = 0      # start of the current statement at class scope
    while i < n:
        k, v = t[i][0], t[i][1]
        cls = cur_class()
        if k == 'id' and v in ('class', 'struct', 'union') and (i == 0 or t[i - 1][1] not in ('enum',)):
            # a definition: class [MACRO_API] [alignas(..)] Name [final] [: bases] {
            x = i + 1
            name = None
            while x < n and t[x][0] == 'id' or (x < n and t[x][1] == '(' and t[x - 1][1] == 'alignas'):
                if t[x][1] == '(':
                    x = match_close(t, x) + 1
                    continue
                if t[x][1] not in ('final', 'alignas') and not t[x][1].endswith('_API'):
                    name = t[x][1]
                x += 1
            if x < n and t[x][1] == '<' and name:      # explicit specialisation
                x = skip_angle(t, x)
            bases = []
            if x < n and t[x][1] == ':' and name:
                y = x + 1
                while y < n and t[y][1] not in ('{', ';'):
                    if t[y][1] == '<':
                        y = skip_angle(t, y)
                        continue
                    if t[y][0] == 'id' and t[y][1] not in ('public', 'private', 'protected', 'virtual') and \
                            (y + 1 >= n or t[y + 1][1] in (',', '{', '<')):
                        bases.append(t[y][1])
                    y += 1
                x = y
            if x < n and t[x][1] == '{' and name:
                c = Cls(name, path, t[i][2], cls)
                c.bases = bases
                classes[name].append(c)
                stack.append(('class', c, x))
                i = x + 1
                stmt = i
                continue
            # not a definition (forward declaration, elaborated type): fall through
        if k == 'punct' and v == '{':
            if cls is not None:
                # a function body in the class, or a brace initialiser of a field
                decl = classify_member(t, stmt, i, cls)
                close = match_close(t, i)
                if decl and decl[0] == 'func':
                    _, fname, is_ctor, is_static, pa = decl
                    inline.append((cls, fname, is_ctor, is_static, pa, (i + 1, close), path))
                    (cls.static_methods if is_static else cls.methods).add(fname)
                    i = close + 1
                    stmt = i
                    continue
                if decl and decl[0] == 'field':
                    i = close + 1
                    continue
                stack.append(('other', None, i))
                i += 1
                stmt = i
                continue
            stack.append(('other', None, i))
            i += 1
            continue
        if k == 'punct' and v == '}':
            if stack:
                stack.pop()
            i += 1
            stmt = i
            continue
        if cls is not None:
            if k == 'punct' and v == ';':
                decl = classify_member(t, stmt, i, cls)
                if decl and decl[0] == 'field':
                    for nm in decl[1]:
                        (cls.statics if decl[2] else cls.fields).add(nm)
                elif decl and decl[0] == 'func':
                    (cls.static_methods if decl[3] else cls.methods).add(decl[1])
                i += 1
                stmt = i
                continue
            if k == 'punct' and v == ':' and i > 0 and t[i - 1][1] in ('public', 'private', 'protected'):
                i += 1
                stmt = i
                continue
            if k == 'punct' and v in ('(', '['):
                i = match_close(t, i) + 1
                continue
        i += 1
    return inline


UE_MACROS = ('UPROPERTY', 'UFUNCTION', 'UE_DEPRECATED', 'GENERATED_BODY', 'GENERATED_UCLASS_BODY',
             'GENERATED_USTRUCT_BODY', 'UMETA', 'UPARAM', 'DECLARE_DYNAMIC_MULTICAST_DELEGATE', 'alignas')


def classify_member(t, s, e, cls):
    """the class-scope statement t[s:e] (e at ';' or '{'): ('field', names, static) / ('func', name, ctor, static, (a,b)) / None"""
    # drop leading UE macros with their arguments
    while s < e and t[s][0] == 'id' and (t[s][1] in UE_MACROS or t[s][1].startswith('UE_')) and s + 1 < e and t[s + 1][1] == '(':
        s = match_close(t, s + 1) + 1
    while s < e and t[s][0] == 'id' and t[s][1] in ('GENERATED_BODY',):
        s += 1
    if s >= e:
        return None
    first = t[s][1]
    if first in ('typedef', 'using', 'friend', 'template', 'enum', 'class', 'struct', 'union', 'namespace',
                 'static_assert', 'public', 'private', 'protected', 'operator') or t[s][0] != 'id' and first != '~':
        return None
    if t[s][0] == 'id' and first.isupper() and s + 1 < e and t[s + 1][1] == '(' and match_close(t, s + 1) + 1 >= e:
        return None   # a macro line: DECLARE_DELEGATE(...)
    is_static = any(t[x][1] == 'static' for x in range(s, e) if t[x][0] == 'id')
    # top-level '(' before any '=' -> a function
    j = s
    ang = 0
    while j < e:
        kk, v = t[j][0], t[j][1]
        if kk == 'punct':
            if v == '<' and j > s and t[j - 1][0] == 'id':
                ang += 1
            elif v == '>' and ang:
                ang -= 1
            elif v == '>>' and ang:
                ang = max(0, ang - 2)
            elif v == '=' and ang == 0:
                break
            elif v == '(' and ang == 0:
                # name before it
                nm = t[j - 1][1] if j > s and t[j - 1][0] == 'id' else None
                if nm is None:
                    return None
                if j - 2 >= s and t[j - 2][1] == 'operator':
                    return None
                c = match_close(t, j)
                is_ctor = nm == cls.name or (j - 2 >= s and t[j - 2][1] == '~')
                return ('func', nm, is_ctor, is_static, (j + 1, c))
            elif v in ('[', '{') and ang == 0:
                break
        j += 1
    # a field declaration: names of the declarators
    names = []
    for ps, pe in split_top(t, s, e):
        x = pe
        for y in range(ps, pe):
            if t[y][0] == 'punct' and t[y][1] in ('=', '[', '{', ':'):
                if t[y][1] == ':' and (y + 1 < pe and t[y + 1][1] == ':' or y > ps and t[y - 1][1] == ':'):
                    continue
                x = y
                break
        if x > ps and t[x - 1][0] == 'id' and t[x - 1][1] not in KEYWORDS:
            if ps == s and x - 1 == ps:
                continue      # a lone word: not a declaration
            names.append(t[x - 1][1])
    if names:
        return ('field', names, is_static)
    return None


def out_of_line(path, toks, classes):
    """`Class::Func(...) ... {` definitions at namespace scope: (cls name, func, params(a,b), body(a,b))"""
    t = toks
    n = len(t)
    out = []
    depth_stack = []   # 'ns' or 'block'
    i = 0
    while i < n:
        k, v = t[i][0], t[i][1]
        if k == 'id' and v == 'namespace':
            x = i + 1
            while x < n and t[x][1] not in ('{', ';', '='):
                x += 1
            if x < n and t[x][1] == '{':
                depth_stack.append('ns')
                i = x + 1
                continue
        if k == 'punct' and v == '{':
            # a block at namespace scope not a function we recognise (class body, initialiser): skip it
            i = match_close(t, i) + 1
            continue
        if k == 'punct' and v == '}':
            if depth_stack:
                depth_stack.pop()
            i += 1
            continue
        if k == 'punct' and v == '::' and i + 1 < n and i > 0:
            # Class :: [~] Name (
            x = i + 1
            if t[x][1] == '~':
                x += 1
            if x + 1 < n and t[x][0] == 'id' and t[x][1] != 'operator' and t[x + 1][1] == '(':
                # class name before '::' (skip a template's <...>)
                y = i - 1
                if t[y][1] == '>':
                    d = 0
                    while y >= 0:
                        if t[y][1] == '>':
                            d += 1
                        elif t[y][1] == '<':
                            d -= 1
                            if d == 0:
                                y -= 1
                                break
                        y -= 1
                cname = t[y][1] if y >= 0 and t[y][0] == 'id' else None
                fname = t[x][1]
                pc = match_close(t, x + 1)
                z = pc + 1
                # const noexcept override -> T : init-list ... {
                while z < n and t[z][1] not in ('{', ';', ')', ','):
                    if t[z][1] == ':' and not (z + 1 < n and t[z + 1][1] == ':'):
                        # constructor init list: Member(…) or Member{…}, separated by commas
                        z += 1
                        while z < n and t[z][1] != '{':
                            if t[z][1] in ('(', '{') and t[z][1] == '(':
                                z = match_close(t, z) + 1
                                continue
                            if t[z][0] == 'id' and z + 1 < n and t[z + 1][1] == '{':
                                z = match_close(t, z + 1) + 1
                                continue
                            if t[z][1] == '<':
                                z = skip_angle(t, z)
                                continue
                            z += 1
                        break
                    if t[z][1] == '(':
                        z = match_close(t, z) + 1
                        continue
                    z += 1
                if z < n and t[z][1] == '{' and cname and cname in classes:
                    bc = match_close(t, z)
                    out.append((cname, fname, fname == cname or t[i + 1][1] == '~', (x + 2, pc), (z + 1, bc), t[x][2]))
                    i = bc + 1
                    continue
        i += 1
    return out


def resolve(classes, cname, path):
    cands = classes.get(cname, [])
    if not cands:
        return None
    same = [c for c in cands if c.path == path]
    if len(same) == 1:
        return same[0]
    stem = os.path.splitext(os.path.basename(path))[0]
    hdr = [c for c in cands if os.path.splitext(os.path.basename(c.path))[0] == stem]
    if len(hdr) == 1:
        return hdr[0]
    if len(cands) == 1:
        return cands[0]
    return None


def visible(c):
    """(fields, statics) the methods of c see without a base: its own and those of classes it is nested in"""
    f, s = set(), set()
    x = c
    while x is not None:
        f |= x.fields
        s |= x.statics
        x = x.outer
    return f, s


def inherited(c, classes, seen=None):
    seen = seen or set()
    out = {}
    for b in c.bases:
        if b in seen:
            continue
        seen.add(b)
        for bc in classes.get(b, [])[:1]:
            for nm in bc.fields | bc.statics:
                out.setdefault(nm, b)
            for nm, w in inherited(bc, classes, seen).items():
                out.setdefault(nm, w)
        for nm in ENGINE_BASES.get(b, []):
            out.setdefault(nm, b)
    return out


def main(argv):
    with_bases = '--with-bases' in argv
    verbose = '-v' in argv
    files = source_files(SRC)
    toks = {}
    classes = collections.defaultdict(list)
    inline = []
    for p in files:
        with open(p, encoding='utf-8', errors='replace') as f:
            text = f.read()
        try:
            toks[p] = list(lex(text))
        except LexError as e:
            print('%s:%d: cannot tokenize: %s' % (os.path.relpath(p, ROOT), e.line, e))
            continue
        inline += read_classes(p, toks[p], classes)
    # a function's static-ness comes from its declaration in the class
    hits, notes = [], []
    nfun = 0

    def run(c, fname, is_ctor, params, body, path, is_static=None):
        nonlocal nfun
        nfun += 1
        if is_static is None:
            is_static = fname in c.static_methods and fname not in c.methods
        fields, statics = visible(c)
        names = statics if is_static else (fields | statics)
        inh = inherited(c, classes) if with_bases and not is_static else {}
        t = toks[path]
        rel = os.path.relpath(path, ROOT)

        def check(nm, ln):
            if nm in names:
                if (rel, fname, nm) in KNOWN:
                    return
                kind = 'static data member' if nm in statics and nm not in fields else 'field'
                hits.append('%s:%d: %s::%s: \'%s\' shadows a %s of %s' % (rel, ln, c.name, fname, nm, kind, c.name))
            elif nm in inh:
                notes.append('note: %s:%d: %s::%s: \'%s\' is also a member of base %s (clang -Wshadow does not warn)'
                             % (rel, ln, c.name, fname, nm, inh[nm]))
        if params and not is_ctor:
            for nm, ln in param_names(t, params[0], params[1]):
                check(nm, ln)
        scan_body(t, body[0], body[1], check, hits, None)

    for c, fname, is_ctor, is_static, pa, body, path in inline:
        run(c, fname, is_ctor, pa, body, path, is_static)
    for p in files:
        if p not in toks:
            continue
        for cname, fname, is_ctor, pa, body, ln in out_of_line(p, toks[p], classes):
            c = resolve(classes, cname, p)
            if c is None:
                continue
            run(c, fname, is_ctor, pa, body, p)
    for h in sorted(set(hits)):
        print(h)
    if with_bases:
        for nt in sorted(set(notes)):
            print(nt)
    if verbose:
        print('%d classes, %d function bodies read' % (sum(len(v) for v in classes.values()), nfun))
    print('%d files, %d shadowed members' % (len(files), len(set(hits))))
    return 1 if hits else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
