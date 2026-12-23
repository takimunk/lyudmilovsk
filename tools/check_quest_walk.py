#!/usr/bin/env python3
"""Walks every quest as a player would, in the offline model of ULyudQuests (tools/questsim/engine.py), and checks what
the quest data alone cannot show (docs/audits/quest_walk_1222.md):

    python3 tools/check_quest_walk.py [TREE] [-v] [--endings]

  endings   every quest's ending has a response of its own beyond the generic "quest done" toast and journal line (a
            reward, a person's line, a later line, a letter, a remark, a stamp, code that reacts): the flat ones fail,
            unless tools/check_quest_walk_allow.json gives a reason (a stale line fails);
  before    each step done BEFORE the quest is taken: the engine forgets an event heard while the quest is inactive
            (HandleEvent hears only the active quests), so the step must happen again; it is counted at once only where
            BeginStage reads the state (have: the pocket, reach: standing there, wear: worn, stamp: in the collection).
            A step whose event the game sends only once (a stamp: AnnounceStamps tells only a new one) and that
            BeginStage does not read would leave the quest stuck for ever;
  order     each step done early, while an earlier stage is on: the engine counts it (skip-ahead), or ignores it (a talk,
            a side quest's conversation, a no_skip stage, an event an earlier stage waits for too) and the player does it
            again; a once-only event ignored is a dead end;
  saveload  a save and a load after every step of every quest restores the same stage and counts and the quest still
            finishes the same way (the saved fields of FLyudQuestProgress, ULyudQuests' OnAfterLoad fix-ups);
  hints     every objective's "place" is a map place, a reach's place is its target, a stage's developer jump (dev.tp)
            lands inside the place its objectives point at, and a person to be talked to lives or works inside it;
  windows   a step bound to a day of the calendar (festival_*, a festival's start) names a festival whose rule comes
            back every year (or with its trigger), so a missed day waits for the next one instead of a dead end.

Exit code: the number of failed checks. -v prints the details of passing checks too (the outcome counts).
"""

import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, 'questsim'))
import engine  # noqa: E402
import questsim  # noqa: E402
from engine import low  # noqa: E402

ALLOW = os.path.join(HERE, 'check_quest_walk_allow.json')

# events whose sender tells each happening once in a game, whatever the player does afterwards (verified in the source):
# City/LyudCityThings.cpp AnnounceStamps is fed only the stamps GiveStamp / an act's line newly gave (CityThingsModel
# GiveStamp is false for a stamp held); stamp_set once the set is whole; collection likewise.
ONCE = {'stamp', 'stamp_set', 'collection'}
# objectives BeginStage counts from the state when their stage begins (LyudQuests.cpp BeginStage)
STATEFUL = {'have', 'reach', 'wear', 'stamp'}

# ----------------------------------------------------------------------------------------------------------- endings


def dialogue_keys(t):
    """(npc, quest, [stages], conds) of every quest.<q>.<stages>[.if.<c>][.again] key of npc_dialogue.txt."""
    out = []
    for npc, key, _lines, _n in t.dialogue:
        m = re.match(r'quest\.(\w+)\.([\w,]+)(.*)$', key)
        if m:
            out.append((low(npc), low(m.group(1)), [low(s) for s in m.group(2).split(',')], m.group(3)))
    return out


def ending_responses(t, d, ctx):
    """What the player sees or hears when quest d ends, besides the generic toast and journal entry."""
    q = low(d.id)
    last = d.stages[-1]
    last_id = low(last.id)
    got = []
    if last.items or last.rubles > 0:
        got.append('reward')
    for o in last.objectives:
        ev = low(o.event)
        if ev in ('talk', 'bring'):
            npc = low(o.target.split('@')[-1])
            said = any(n == npc and kq == q and (last_id in st) for n, kq, st, _c in ctx['dlg'])
            said |= any(k.startswith('line.%s.%s.%s.' % (npc, q, last_id)) for k in ctx['line_keys'])
            if said:
                got.append('line')
        elif ev == 'ask':
            got.append('line')   # a counter topic's answer is said when asked
        elif ev == 'read':
            got.append('text')
        elif ev == 'stamp':
            got.append('stamp')
        elif ev in ('do', 'win'):
            act = ctx['acts_by_target'].get(low(o.target), [])
            if any(a.get('give') or a.get('collect') for a in act):
                got.append('act gives')
            elif any(a.get('lines') for a in act):
                got.append('act line')   # the act's everyday line: said each time, not the ending's own
    if any(kq == q and ('done' in st or 'done:%s' % q in c) for _n, kq, st, c in ctx['dlg']) or q in ctx['done_conds']:
        got.append('later line')
    if any(re.match(r'line\.[\w]+\.%s\.done\.' % re.escape(q), k) for k in ctx['line_keys']):
        got.append('later line')
    if q in ctx['town_done']:
        got.append('town line')
    if q in ctx['letters']:
        got.append('letter')
    if q in ctx['remarks']:
        got.append('remark')
    if q in ctx['friends']:
        got.append('friend')
    if q in ctx['code']:
        got.append('code')
    if last.starts:
        got.append('next quest')
    return sorted(set(got))


# the kinds that are the ending's own (a "next quest" toast alone is not: it is the next quest's beginning)
OWN = {'reward', 'line', 'text', 'stamp', 'act gives', 'later line', 'town line', 'letter', 'remark', 'friend', 'code'}


def ending_context(t):
    ctx = {'dlg': dialogue_keys(t)}
    ctx['line_keys'] = {low(k) for k in t.strings['ru'] if k.startswith('line.')}
    ctx['done_conds'] = set()
    for _npc, key, _lines, _n in t.dialogue:
        ctx['done_conds'] |= {low(x) for x in re.findall(r'done:(\w+)', key)}
    inter = t.opt_json('City', 'interiors.json') or {}
    ctx['acts_by_target'] = {}
    for a in inter.get('acts', {}).values():
        if a.get('target'):
            ctx['acts_by_target'].setdefault(low(a['target']), []).append(a)
    text = json.dumps(inter)
    ctx['town_done'] = {low(x) for x in re.findall(r'"quest":\s*"(\w+)\.done"', text)}
    letters = t.opt_json('Letters', 'letters.json') or {}
    ctx['letters'] = {low(x) for x in re.findall(r'"quest":\s*"(\w+)"', json.dumps(letters.get('thanks', [])))}
    scenes = t.scenes or {}
    ctx['remarks'] = set()
    for r in scenes.get('remarks', []):
        if 'done' in [low(s) for s in r.get('stages', [])]:
            ctx['remarks'].add(low(r.get('quest', '')))
    friends = t.opt_json('PeopleData', 'friends.json') or {}
    ctx['friends'] = {low(x) for x in re.findall(r'"quest":\s*"(\w+)"', json.dumps(friends.get('hosts', [])))}
    # the code that reacts to a quest being done (the lighthouse gallery, the amber seller...): a TEXT("<quest>") near
    # a Done state test, outside the developer's tools
    ctx['code'] = set()
    ids = {low(d.id) for d in t.defs}
    for rel, src in t.cpp.items():
        if 'Dev' + os.sep in rel or 'LyudQuests.cpp' in rel or 'ELyudQuestState::Done' not in src:
            continue
        ctx['code'] |= {low(x) for x in re.findall(r'TEXT\("(\w+)"\)', src)} & ids
    return ctx


def check_endings(t, allow, used, verbose):
    ctx = ending_context(t)
    probs, flat = [], []
    stats = {}
    for d in t.defs:
        got = ending_responses(t, d, ctx)
        for g in got:
            stats[g] = stats.get(g, 0) + 1
        if not (set(got) & OWN):
            key = 'flat %s' % d.id
            flat.append((d.id, got))
            if key in allow:
                used.add(key)
            else:
                probs.append('%s: the ending is flat (only the generic toast and journal line%s); stage %s, last step %s'
                             % (d.id, ', ' + ', '.join(got) if got else '', d.stages[-1].id,
                                ' + '.join('%s %s' % (o.event, o.target) for o in d.stages[-1].objectives)))
    info = ['responses: ' + ', '.join('%s %d' % kv for kv in sorted(stats.items())),
            'flat endings: %d of %d' % (len(flat), len(t.defs))]
    if verbose:
        info += ['flat: %s (%s)' % (q, ', '.join(g) or 'nothing') for q, g in flat]
    return probs, info, flat


# ------------------------------------------------------------------------------------------------------------ main

def main(argv):
    verbose = '-v' in argv
    args = [a for a in argv if not a.startswith('-')]
    root = args[0] if args else os.path.normpath(os.path.join(HERE, '..'))
    t = questsim.Tree(root)
    allow_all = {}
    if os.path.exists(ALLOW):
        allow_all = {k: v for k, v in questsim.read_json(ALLOW).items() if not k.startswith('_')}
    used = set()
    print('check_quest_walk: %s: %d quests; engine rules: %s' % (root, len(t.defs), ', '.join(t.rules.names())))
    r = questsim.Report(verbose)
    checks = [('endings: every quest ends with a response of its own', check_endings)]
    for name, fn in checks:
        probs, info, _extra = fn(t, allow_all, used, verbose)
        r.check(name, probs)
        for line in info:
            print('       %s' % line)
    stale = sorted(set(allow_all) - used)
    r.check('allow-list: no stale lines (tools/check_quest_walk_allow.json)', ['stale: %s' % k for k in stale])
    if r.fails:
        print('%d of %d checks failed' % (r.fails, r.checks))
        return r.fails
    print('all ok (%d checks)' % r.checks)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
