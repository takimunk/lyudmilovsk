#!/usr/bin/env python3
"""The lines of voiced speakers that have no recording yet, per language: what the next voice run has to make and what it costs.

Offline, read-only, sends nothing. A speaker is voiced in a language when audio/voice/<lang>/ holds at least one take of
theirs (line.<speaker>.<scene>.<n>.wav); every line key of theirs in the tables tools/gen_voice.py voices (strings_<lang>.json,
quests/, spacecraft/) without a take in that language is listed, with its text length in characters. Speakers who have never
had a recording in a language (text-only is their normal) are left out, as are the generated tables' lines (barks, the ship's
talk...), which nothing voices.

In the game such a line is held back from a voiced speaker's everyday talk (an `again` exchange or a `sun.<state>` word of
Content/Dialogue/npc_dialogue.txt): UNpcDialogueSubsystem::StartTalk takes the voiced exchanges in turn instead, so the
column `use` says where each line is said (first, again, sun, quest, aside; `other` = not in npc_dialogue.txt: the quest
director, the transport, the flight...). Quest talk and the first conversation are never held back (docs/localization.md).

Characters: the text as the player reads it (`chars`) and the request text sent to the TTS (`request`: with the speaker's
direction tag in front, what fal bills; tools/gen_voice.py's plan). Price: gen_voice.py's PRICE_PER_1K (fal, per 1000
characters of the request text).

  python3 tools/unvoiced_lines.py                 # the report (markdown) on stdout
  python3 tools/unvoiced_lines.py --lang ru       # one language
"""
import argparse
import json
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_voice  # noqa: E402  (its plan, tables and price; nothing is sent on import)

ROOT = gen_voice.ROOT
DIALOGUE = os.path.join(ROOT, "unreal", "Lyudmilovsk", "Content", "Dialogue", "npc_dialogue.txt")


def load_tables(langs):
    tables = {}
    for lang in langs:
        with open(gen_voice.STRINGS % lang, encoding="utf-8") as f:
            tables[lang] = json.load(f)
        for sub in gen_voice.VOICED_SUBS:
            p = os.path.join(os.path.dirname(gen_voice.STRINGS), sub, "strings_%s.json" % lang)
            if os.path.isfile(p):
                with open(p, encoding="utf-8") as f:
                    for k, v in json.load(f).items():
                        tables[lang].setdefault(k, v)
    return tables


def dialogue_uses():
    """(line key -> set of uses in npc_dialogue.txt: first, again, sun, quest, aside;
        [(person's speaker name, use, keys of the exchange)])."""
    uses = {}
    exchanges = []
    person = None
    with open(DIALOGUE, encoding="utf-8") as f:
        for raw in f:
            raw = raw.strip()
            if raw.startswith("[") and raw.endswith("]"):
                person = raw[1:-1].strip().lower()
                continue
            if not raw or raw.startswith("#") or "=" not in raw:
                continue
            key, value = (s.strip() for s in raw.split("=", 1))
            if key in ("first", "again"):
                use = key
            elif key.startswith("sun."):
                use = "sun"
            elif key.startswith("quest."):
                use = "quest"
            elif key.startswith("aside."):
                use = "aside"
            else:
                continue
            keys = ["line." + part.strip() for part in value.split("|")]
            for k in keys:
                uses.setdefault(k, set()).add(use)
            exchanges.append((person, use, keys))
    return uses, exchanges


def held_back_keys(exchanges, have, speakers):
    """The keys of the everyday exchanges StartTalk passes over in this language (NpcDialogue.cpp Unheard): one of their
    lines is a voiced speaker's with no take; the hero's lines count only in a talk with a voiced person."""
    out = set()
    for person, use, keys in exchanges:
        if use not in ("again", "sun"):
            continue
        for k in keys:
            sp = gen_voice.speaker_of(k)
            if sp == "hero" and person not in speakers:
                continue
            if sp in speakers and k not in have:
                out.update(keys)
                break
    return out


def text_only_talk(k, exchanges, speakers):
    """A hero's line said only in talks with people who have no voice in this language (text there by design)."""
    people = {person for person, _, keys in exchanges if k in keys}
    return gen_voice.speaker_of(k) == "hero" and bool(people) and not (people & speakers)


def takes(lang):
    d = gen_voice.OUT % lang
    if not os.path.isdir(d):
        return set()
    return {f[:-4] for f in os.listdir(d) if f.endswith(".wav")}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--lang", action="append", help="only this language (repeatable)")
    a = ap.parse_args()
    with open(gen_voice.VOICE, encoding="utf-8") as f:
        man = json.load(f)
    langs = sorted(p[len("strings_"):-5] for p in os.listdir(os.path.dirname(gen_voice.STRINGS)) if re.match(r"strings_\w+\.json$", p))
    if a.lang:
        langs = [l for l in langs if l in a.lang]
    tables = load_tables(langs)
    uses, exchanges = dialogue_uses()
    order = {"again": 0, "sun": 1, "first": 2, "quest": 3, "aside": 4, "other": 5}

    missing = {}      # lang -> [(key, chars, request chars)]
    voiced_speakers = {}
    held = {}         # lang -> keys held back from the everyday talk
    text_only = {}    # lang -> hero keys said only to text-only people
    for lang in langs:
        have = takes(lang)
        speakers = {gen_voice.speaker_of(k) for k in have}
        voiced_speakers[lang] = speakers
        rows = []
        for k in sorted(tables[lang]):
            if not k.startswith("line.") or k.count(".") < 3 or gen_voice.speaker_of(k) not in speakers or k in have:
                continue
            text = tables[lang][k]
            request = len(gen_voice.request_text(gen_voice.plan(man, lang, k, text)[3]))
            rows.append((k, len(text), request))
        missing[lang] = rows
        held[lang] = held_back_keys(exchanges, have, speakers)
        text_only[lang] = {r[0] for r in rows if text_only_talk(r[0], exchanges, speakers)}

    def use_of(k):
        u = uses.get(k)
        return ",".join(sorted(u, key=order.get)) if u else "other"

    def held_back(k):
        return any(k in held[lang] for lang in langs)

    out = []
    p = out.append
    p("# Unvoiced lines of voiced speakers, 1222")
    p("")
    p("Made by `python3 tools/unvoiced_lines.py` (offline, nothing sent). A speaker counts as voiced in a language when "
      "`audio/voice/<lang>/` has at least one take of theirs; listed is every line of theirs in the voiced tables "
      "(`strings_<lang>.json`, `quests/`, `spacecraft/`) with no take in that language. `chars` is the text, `request` what "
      "the TTS is sent and bills (the direction tag in front). Price: %.2f $ per 1000 request characters "
      "(`tools/gen_voice.py` PRICE_PER_1K, fal's pricing of 2026-11-01); `python3 tools/gen_voice.py --cost` prices every missing "
      "line of every speaker, the text-only ones too." % gen_voice.PRICE_PER_1K)
    p("")
    p("Until they are voiced, the lines in `again`/`sun` exchanges are held back from that speaker's everyday talk "
      "(`held back` = yes; NpcDialogue.cpp, docs/localization.md \"Voiced speakers stay voiced\"); quest talk, first "
      "conversations and other systems still say them, silently.")
    p("")
    p("## Totals per language")
    p("")
    p("| lang | voiced speakers | lines | of them held back | hero's to text-only people | chars | request chars | estimate |")
    p("|---|---:|---:|---:|---:|---:|---:|---:|")
    tl = tc = tr = 0
    for lang in langs:
        rows = missing[lang]
        n, c, r = len(rows), sum(x[1] for x in rows), sum(x[2] for x in rows)
        tl, tc, tr = tl + n, tc + c, tr + r
        p("| %s | %d | %d | %d | %d | %d | %d | %.2f $ |" % (lang, len(voiced_speakers[lang]), n, sum(1 for x in rows if x[0] in held[lang]),
                                                            len(text_only[lang]), c, r, r / 1000 * gen_voice.PRICE_PER_1K))
    p("| all | | %d | | | %d | %d | %.2f $ |" % (tl, tc, tr, tr / 1000 * gen_voice.PRICE_PER_1K))
    p("")
    p("The smallest run that gives the everyday talk back its held-back exchanges (only the `held back` lines):")
    p("")
    p("| lang | lines | chars | request chars | estimate |")
    p("|---|---:|---:|---:|---:|")
    hl = hc = hr = 0
    for lang in langs:
        rows = [x for x in missing[lang] if x[0] in held[lang]]
        n, c, r = len(rows), sum(x[1] for x in rows), sum(x[2] for x in rows)
        hl, hc, hr = hl + n, hc + c, hr + r
        p("| %s | %d | %d | %d | %.2f $ |" % (lang, n, c, r, r / 1000 * gen_voice.PRICE_PER_1K))
    p("| all | %d | %d | %d | %.2f $ |" % (hl, hc, hr, hr / 1000 * gen_voice.PRICE_PER_1K))
    p("")
    p("`hero's to text-only people`: the hero's lines said only in talks with people who have no voice (the North's campers, "
      "the ranger, the ship's people): text there by design, not held back; they need a take only if those people are voiced.")
    p("")
    p("## Per speaker")
    p("")
    p("Lines / characters of text / request characters, per language.")
    p("")
    p("| speaker | " + " | ".join(langs) + " |")
    p("|---|" + "---:|" * len(langs))
    speakers = sorted({gen_voice.speaker_of(x[0]) for lang in langs for x in missing[lang]})
    for sp in speakers:
        cells = []
        for lang in langs:
            rows = [x for x in missing[lang] if gen_voice.speaker_of(x[0]) == sp]
            cells.append("%d / %d / %d" % (len(rows), sum(x[1] for x in rows), sum(x[2] for x in rows)) if rows else "-")
        p("| %s | %s |" % (sp, " | ".join(cells)))
    p("")
    p("## Lines")
    p("")
    p("Characters of text per language (`-`: recorded there, or no text).")
    p("")
    p("| key | use | held back | " + " | ".join(langs) + " |")
    p("|---|---|---|" + "---:|" * len(langs))
    by_lang = {lang: {x[0]: x[1] for x in missing[lang]} for lang in langs}
    for k in sorted({x[0] for lang in langs for x in missing[lang]}):
        use = use_of(k) + (" (text-only talk)" if any(k in text_only[lang] for lang in langs) else "")
        p("| `%s` | %s | %s | %s |" % (k, use, "yes" if held_back(k) else "", " | ".join(
            str(by_lang[lang][k]) if k in by_lang[lang] else "-" for lang in langs)))
    sys.stdout.write("\n".join(out) + "\n")


if __name__ == "__main__":
    main()
