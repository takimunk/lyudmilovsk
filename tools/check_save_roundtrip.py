#!/usr/bin/env python3
"""Save round trip: what a save writes is read back, what a load reads was written, and what outlives a level is cleared.

    python3 tools/check_save_roundtrip.py          # errors (exit 1) and warnings
    python3 tools/check_save_roundtrip.py -v       # also every pair and field checked

A value written and never read is work lost on every load; a key read and never written is a load that always takes the
default; a field of a system that outlives the level (a UGameInstanceSubsystem) that nothing clears is carried from the game
left into an older save that lacks it (LyudSave.h OnBeforeLoad: "a record only overwrites the fields it has").
docs/audits/unconnected_j_1222.md. What it checks, in the source text only (Source/Lyudmilovsk):

1. The models' flat maps: every struct with Save/SaveState(std::map<std::string, std::string>& Out) and
   LoadState(const std::map<...>& In) (CityThings, CityCups, Home, Music, Garden, Letters, Friends, DayLog, CircleGuest). Each
   key written (`Out["key"]`, or a prefix `Out["p:" + ...]`) must be read in LoadState (the literal "key"/"p:" there, or a
   `case 'p':` of a one-letter "p:" prefix); each key LoadState asks for (`== "key"`, `compare(0, n, "p:")`,
   `StartsWith(.., "p:")`, `find("key")`) must be written. Old keys a load still understands are in LEGACY with a reason.
2. Records by key: every Save->WriteObject(K, ..) / Records.FindOrAdd(K) has a ReadObject(K, ..) / Records.Find(K) in the
   same file, and the other way round.
3. The SaveGame flag inside structs: the members of every USTRUCT stored in a UPROPERTY(SaveGame) field must be
   UPROPERTY(SaveGame) themselves (the save archive is ArIsSaveGame: an unflagged member is silently skipped).
4. Who saves a class's UPROPERTY(SaveGame) fields: an ILyudSaveable actor, an object registered with RegisterSaveObject, or
   one written with WriteObject; a class with such fields and none of these never saves them.
5. A UGameInstanceSubsystem's SaveGame fields are each cleared somewhere a new game or a load passes: a function of the
   class called Reset/Clear/Forget/..., an OnBeforeLoad/OnNewGame lambda, an inline Reset in its header, or a world's
   OnWorldBeginPlay (the level a load reopens). ALLOW_KEEP lists the fields that are meant to outlive a load.
6. A SaveGame field something reads and something sets (NEVER_READ lists those kept on purpose).
"""
import glob
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
SRC = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Source", "Lyudmilovsk")

# (file, key) -> why LoadState still reads a key no SaveState writes (an older save's)
LEGACY = {
}
# (file, key) -> why SaveState writes a key LoadState does not read
WRITE_ONLY = {
    ("Private/People/Friends.cpp", "v"): "the format's version stamp (\"1\"), written for a later LoadState that must tell "
                                          "an old map from a new one; today's reads every bond by its field count",
}
# (class, field) -> why a game-instance field outlives a load on purpose
ALLOW_KEEP = {
}
# (class, field) -> why a SaveGame field is saved though nothing reads it
NEVER_READ = {
    ("ULyudBeachBook", "CastleBegun"): "the day the castle was begun is kept with it (set in LyudBeach StartCastle), "
                                       "nothing shows the castle's age yet: a feature, not a wire",
}


def read(p):
    with open(p, encoding="utf-8", errors="replace") as f:
        return f.read()


def strip_comments(s):
    s = re.sub(r"/\*.*?\*/", lambda m: re.sub(r"[^\n]", " ", m.group(0)), s, flags=re.S)
    return re.sub(r"//[^\n]*", "", s)


def body_at(src, brace):
    """The text between src[brace] == '{' and its match."""
    d, j = 0, brace
    while j < len(src):
        c = src[j]
        if c == "{":
            d += 1
        elif c == "}":
            d -= 1
            if d == 0:
                return src[brace + 1:j]
        elif c == '"':
            j += 1
            while j < len(src) and src[j] != '"':
                j += 2 if src[j] == "\\" else 1
        elif c == "'" and j + 2 < len(src):
            j += 3 if src[j + 1] != "\\" else 4
            continue
        j += 1
    return src[brace + 1:]


def function_bodies(src, name_re):
    """[(name, body)] of every function definition whose name matches name_re (members inline or Class::Name)."""
    out = []
    for m in re.finditer(r"\b(?:\w+::)*(%s)\s*\(([^;{}]*)\)\s*(?:const\s*)?(?:override\s*)?\{" % name_re, src):
        out.append((m.group(1), body_at(src, m.end() - 1)))
    return out


SOURCES = {}


def sources():
    if not SOURCES:
        for p in sorted(glob.glob(os.path.join(SRC, "**", "*.h"), recursive=True) +
                        glob.glob(os.path.join(SRC, "**", "*.cpp"), recursive=True)):
            SOURCES[os.path.relpath(p, SRC)] = strip_comments(read(p))
    return SOURCES


ERRORS, WARNINGS, NOTES = [], [], []


# ------------------------------------------------------------------------------------------------ 1. the models' maps
MAP_ARG = r"std::map<std::string,\s*std::string>&\s*\w+"


def model_pairs():
    """{model file stem: {"save": body, "load": body, "where": file}} for Save/SaveState + LoadState over a flat map."""
    pairs = {}
    for rel, src in sources().items():
        for kind, rx in (("save", r"\b(?:\w+::)*(?:Save|SaveState)\s*\(\s*" + MAP_ARG + r"\s*\)\s*const\s*\{"),
                         ("load", r"\b(?:\w+::)*LoadState\s*\(\s*const\s+" + MAP_ARG + r"\s*\)\s*\{")):
            for m in re.finditer(rx, src):
                stem = os.path.splitext(rel)[0]
                pairs.setdefault(stem, {}).setdefault(kind, []).append((rel, body_at(src, m.end() - 1)))
    return pairs


def written_keys(body):
    """[(kind, key)]: ("lit", "day") for Out["day"], ("pre", "t:") for Out["t:" + ...]; ("var", expr) otherwise."""
    out = []
    for m in re.finditer(r"\bOut\s*\[\s*", body):
        rest = body[m.end():m.end() + 160]
        mm = re.match(r'(?:std::string\()?"((?:[^"\\]|\\.)*)"\)?\s*(\+|\])', rest)
        if mm:
            out.append(("pre" if mm.group(2) == "+" else "lit", mm.group(1)))
        else:
            out.append(("var", rest.split("]")[0]))
    for m in re.finditer(r"\bOut\.(?:emplace|insert)\(\s*(?:std::make_pair\()?\"((?:[^\"\\]|\\.)*)\"", body):
        out.append(("lit", m.group(1)))
    return out


def asked_keys(body):
    """The keys LoadState compares against: [(kind, key)] ("lit" for == / find, "pre" for compare(0, n, ..) / StartsWith)."""
    out = []
    for m in re.finditer(r'==\s*"((?:[^"\\]|\\.)*)"', body):
        out.append(("lit", m.group(1)))
    for m in re.finditer(r'"((?:[^"\\]|\\.)*)"\s*==', body):
        out.append(("lit", m.group(1)))
    for m in re.finditer(r'\bIn_?\s*\.\s*(?:find|count|at)\(\s*"((?:[^"\\]|\\.)*)"', body):
        out.append(("lit", m.group(1)))
    for m in re.finditer(r'\b\w+\(\s*In_?\s*,\s*"((?:[^"\\]|\\.)*)"', body):     # Get(In, "key") helpers
        out.append(("lit", m.group(1)))
    # (only tests of the key, `.first`: a value's own prefixes, "item:" in a slot's value, are no keys)
    for m in re.finditer(r'\.first\.compare\(\s*0\s*,\s*\w+\s*,\s*"((?:[^"\\]|\\.)*)"\s*\)', body):
        out.append(("pre", m.group(1)))
    for m in re.finditer(r'\.first\.rfind\(\s*"((?:[^"\\]|\\.)*)"\s*,\s*0\s*\)', body):
        out.append(("pre", m.group(1)))
    for m in re.finditer(r'StartsWith\(\s*\w+\.first\s*,\s*"((?:[^"\\]|\\.)*)"\s*\)', body):
        out.append(("pre", m.group(1)))
    for m in re.finditer(r"case\s+'(\w)'\s*:", body):
        if re.search(r"\[1\]\s*==\s*':'", body):
            out.append(("pre", m.group(1) + ":"))
    return out


def check_models(verbose):
    for stem, p in sorted(model_pairs().items()):
        if "save" not in p or "load" not in p:
            # the pair may be split over the .h and the .cpp: join by the stem's base name
            continue
        save_body = "\n".join(b for _, b in p["save"])
        load_body = "\n".join(b for _, b in p["load"])
        where = p["load"][0][0]
        lits_in_load = set(re.findall(r'"((?:[^"\\]|\\.)*)"', load_body))
        # a one-letter prefix tested as a character: KV.first[0] != 'd'
        lits_in_load |= set(re.findall(r"\.first\[0\]\s*[!=]=\s*'(\w)'", load_body))
        cases = set(re.findall(r"case\s+'(\w)'\s*:", load_body)) if re.search(r"\[1\]\s*==\s*':'", load_body) else set()
        wrote = written_keys(save_body)
        for kind, k in wrote:
            if kind == "var":
                continue
            ok = k in lits_in_load or (kind == "pre" and len(k) == 2 and k[1] == ":" and k[0] in cases)
            if kind == "pre" and not ok:
                # a nested prefix "k:s:" read as compare(0, 4, "k:s:") is in lits; a prefix read by a shorter one ("k:")
                ok = any(k.startswith(l) and l for l in lits_in_load if l.endswith(":"))
            if not ok and (where, k) not in WRITE_ONLY:
                ERRORS.append("%s: SaveState writes %s %r, LoadState never reads it" % (where, "prefix" if kind == "pre" else "key", k))
        asked = asked_keys(load_body)
        for kind, k in asked:
            if not k or not re.match(r"^[\w:./@-]+$", k):
                continue
            ok = False
            for wk, w in wrote:
                if wk == "var":
                    ok = ok or False
                elif kind == "lit" and wk == "lit" and w == k:
                    ok = True
                elif kind == "lit" and wk == "pre" and k.startswith(w):
                    ok = True
                elif kind == "pre" and (w.startswith(k) or k.startswith(w)) and wk == "pre":
                    ok = True
                elif kind == "pre" and wk == "lit" and w.startswith(k):
                    ok = True
            if not ok:
                # a value compared in LoadState need not be a key ("1", a state's name): only words that look like keys
                # in the save's own vocabulary count (a prefix with ':' or a key the save writes elsewhere)
                if kind == "pre" or k.endswith(":"):
                    if (where, k) not in LEGACY:
                        ERRORS.append("%s: LoadState reads prefix %r, SaveState never writes it" % (where, k))
                elif verbose:
                    NOTES.append("%s: LoadState compares %r (not a key SaveState writes: a value?)" % (where, k))
        if verbose:
            NOTES.append("%s: %d keys written, %d asked" % (where, len(wrote), len(asked)))


# ---------------------------------------------------------------------------------------------- 2. records by key
def check_records(verbose):
    for rel, src in sorted(sources().items()):
        writes = set(re.findall(r"WriteObject\(\s*(TEXT\(\"\w+\"\)|\w+)", src))
        writes |= set(re.findall(r"Records\.FindOrAdd\(\s*([^;]+?)\)\s*;", src))
        reads = set(re.findall(r"ReadObject\(\s*(TEXT\(\"\w+\"\)|\w+)", src))
        reads |= set(re.findall(r"Records\.Find\(\s*([^;]+?)\)\s*(?:;|:)", src))
        if rel.endswith("LyudSave.cpp"):
            continue
        norm = lambda s: re.sub(r"\s+", "", s)
        w, r = {norm(x) for x in writes}, {norm(x) for x in reads}
        for k in sorted(w - r):
            ERRORS.append("%s: a save record written under %s is never read back in this file" % (rel, k))
        for k in sorted(r - w):
            # a record written elsewhere (the save subsystem's own: Calendar) is fine when some file writes it
            if not any(k in norm(s) for s in sources().values() if "WriteObject(" + k in norm(s) or "RegisterSaveObject(" + k in norm(s)):
                WARNINGS.append("%s: a save record %s is read but nothing in the source writes it" % (rel, k))


# --------------------------------------------------------------------------------- 3./4./5. the SaveGame fields
def classes():
    """[(rel, kind, name, bases, body)] for every UCLASS/USTRUCT."""
    out = []
    for rel, src in sources().items():
        if not rel.endswith(".h"):
            continue
        for m in re.finditer(r"\b(UCLASS|USTRUCT)\([^)]*\)\s*(?:class|struct)\s+(?:\w+_API\s+)?(\w+)\s*(?:final\s*)?(?::\s*([^{]+))?\{", src):
            out.append((rel, m.group(1), m.group(2), m.group(3) or "", body_at(src, m.end() - 1)))
    return out


def saved_fields(body):
    return [(m.group(1), m.group(2).strip()) for m in re.finditer(r"UPROPERTY\(([^)]*)\)\s*([^;]+);", body)]


def field_name(decl):
    decl = re.sub(r"\s*=.*$", "", decl)
    decl = re.sub(r"\{.*$", "", decl).strip()
    m = re.search(r"(\w+)\s*$", decl)
    return m.group(1) if m else decl


def check_fields(verbose):
    cls = classes()
    structs = {n: b for _, k, n, _, b in cls if k == "USTRUCT"}
    allsrc = "\n".join(sources().values())
    # 3. structs inside saved fields
    need, todo = set(), []
    for _, _, _, _, b in cls:
        for flags, decl in saved_fields(b):
            if "SaveGame" in flags:
                todo += re.findall(r"\b(F\w+)\b", decl)
    while todo:
        t = todo.pop()
        if t in structs and t not in need:
            need.add(t)
            for flags, decl in saved_fields(structs[t]):
                if "SaveGame" in flags:
                    todo += re.findall(r"\b(F\w+)\b", decl)
                else:
                    ERRORS.append("struct %s (saved in a SaveGame field): member %s is not UPROPERTY(SaveGame): never saved"
                                  % (t, field_name(decl)))
    # 4./5. classes: every member function's body by class, once; the text of everything that clears, once
    members = {}
    for src in sources().values():
        for m in re.finditer(r"\b(U\w+|A\w+)::~?\w+\s*\([^;{}]*\)\s*(?:const\s*)?\{", src):
            members.setdefault(m.group(1), []).append(body_at(src, m.end() - 1))
    clear = ""
    for src in sources().values():
        for fn, b in function_bodies(src, r"\w*(?:Reset|Clear|Forget|NewGame|BeforeLoad|OnWorldBeginPlay)\w*"):
            clear += b + "\n"
        for m in re.finditer(r"(?:OnBeforeLoad|OnNewGame)\.Add\w*Lambda\(", src):
            j = src.find("{", m.end())
            if j > 0:
                clear += body_at(src, j) + "\n"
    for rel, kind, name, bases, body in cls:
        if kind != "UCLASS":
            continue
        fields = [field_name(d) for f, d in saved_fields(body) if "SaveGame" in f]
        if not fields or name in ("ULyudSaveGame",):
            continue
        saveable = "ILyudSaveable" in bases
        own = "\n".join(members.get(name, []))
        registered = re.search(r"RegisterSaveObject\([^;]*,\s*this\s*\)", own) or re.search(r"WriteObject\([^;]*,\s*this\s*\)", own)
        if not registered:
            # registered by its owner: RegisterSaveObject(.., Book) where Book is a member of this type
            registered = re.search(r"RegisterSaveObject\([^;]*,\s*\w+\s*\)", allsrc) and any(
                re.search(r"TObjectPtr<%s>\s+(\w+)" % name, s) and re.search(
                    r"RegisterSaveObject\([^;]*,\s*%s\s*\)" % re.search(r"TObjectPtr<%s>\s+(\w+)" % name, s).group(1), allsrc)
                for s in sources().values())
        if not (saveable or registered or "OnBeforeSave" in own):
            ERRORS.append("%s %s: UPROPERTY(SaveGame) %s but nothing saves it (not ILyudSaveable, never registered or "
                          "written)" % (rel, name, ", ".join(fields)))
        if "GameInstanceSubsystem" not in bases:
            continue   # world subsystems and actors are made anew with the level a load opens
        # 5. cleared where a new game or a load passes
        inline = "\n".join(re.findall(r"void\s+\w*Reset\w*\(\)\s*\{([^}]*)\}", body))
        for fld in fields:
            if (name, fld) in ALLOW_KEEP:
                continue
            if not re.search(r"\b%s\b" % re.escape(fld), clear + inline):
                ERRORS.append("%s %s.%s: a game-instance field nothing clears on a new game or a load: an older save "
                              "without it keeps the game left's" % (rel, name, fld))
        if verbose:
            NOTES.append("%s %s: %d SaveGame fields" % (rel, name, len(fields)))


# ------------------------------------------------------------------------------- 6. saved and never read, or never set
def check_used(verbose):
    """A UPROPERTY(SaveGame) field of a class nothing reads (only assigned: written to the save for nobody) or nothing
    assigns (always its default: a load restores what no game ever set)."""
    allsrc = "\n".join(sources().values())
    at = {}
    for m in re.finditer(r"\b[A-Za-z_]\w*\b", allsrc):
        at.setdefault(m.group(0), []).append(m.start())
    for rel, kind, name, bases, body in classes():
        if kind != "UCLASS" or name == "ULyudSaveGame":
            continue
        for flags, decl in saved_fields(body):
            if "SaveGame" not in flags:
                continue
            fld = field_name(decl)
            reads = writes = 0
            for p in at.get(fld, []):
                after = allsrc[p + len(fld):p + len(fld) + 40]
                before = allsrc[max(0, p - 80):p]
                if re.search(r"UPROPERTY\([^)]*\)\s*[^;]*$", before):
                    continue        # the declaration
                if re.match(r"\s*(=[^=]|\.(Reset|Empty|Add|AddUnique|Emplace|Append)\()", after):
                    writes += 1
                else:
                    reads += 1
            if (name, fld) in NEVER_READ:
                continue
            if reads == 0:
                ERRORS.append("%s %s.%s: saved, but nothing ever reads it" % (rel, name, fld))
            elif writes == 0 and not re.search(r"[(&,]\s*%s\b|\b%s\s*(\+\+|--|\+=|-=|\[|\.(FindOrAdd|Remove|Pop|Insert|SetNum))"
                                               % (re.escape(fld), re.escape(fld)), allsrc):
                WARNINGS.append("%s %s.%s: saved, but nothing ever sets it (a load restores its default)" % (rel, name, fld))


def main():
    verbose = "-v" in sys.argv
    check_models(verbose)
    check_records(verbose)
    check_fields(verbose)
    check_used(verbose)
    for n in NOTES:
        print("info  ", n)
    for w in WARNINGS:
        print("warn  ", w)
    for e in ERRORS:
        print("ERROR ", e)
    print("check_save_roundtrip: %d errors, %d warnings" % (len(ERRORS), len(WARNINGS)))
    return 1 if ERRORS else 0


if __name__ == "__main__":
    sys.exit(main())
