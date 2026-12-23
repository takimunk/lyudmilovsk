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


# ------------------------------------------------------------------------------------------------------------ walks

def first_alt(ev):
    return [a for a in ev.split('|') if a][0]


def feed(sim, t, o, count, consumed):
    """The player does objective o's step. An event the game tells once is not told a second time (consumed)."""
    ev = first_alt(o.event)
    key = (low(ev), low(questsim.concrete_target(t, ev, o.target)))
    if low(ev) in ONCE and o.target.endswith('*'):
        # any piece of a set: the next one is another piece (tools/city/quest_audit.py proves the set has enough)
        n = sum(1 for c in consumed if c[0] == low(ev) and c[1].startswith(low(o.target[:-1])))
        o = engine.Objective({'id': o.id, 'event': ev, 'target': '%s%d' % (o.target[:-1], n + 1), 'need': o.need})
        key = (low(ev), low(o.target))
    if low(ev) in ONCE:
        if key in consumed:
            return
        consumed.add(key)
    questsim.feed_objective(sim, t, o, count)


def take(sim, t, d):
    """The quest is taken: its start_on happens (or, begun by another quest's reward, it is begun: questsim proves that
    path); the starting event goes to the quests like any other."""
    if sim.state(d.id) != engine.INACTIVE:
        return
    if d.start_event:
        ev, tgt = questsim.start_event_of(t, d)
        if low(ev) == 'reach':
            sim.inside = set()
            sim.reach(tgt)
        elif low(ev) == 'stamp':
            sim.give_stamp(tgt)
        else:
            sim.handle_event(ev, tgt, 1)
    if sim.state(d.id) == engine.INACTIVE:
        sim.start(d.id)


def run(sim, t, d, consumed, until=None, snaps=None):
    """Plays quest d onwards, one step at a time; 'done', 'stuck' (a step changes nothing), 'at' (reached stage `until`)."""
    for _ in range(400):
        p = sim.find_progress(d.id)
        if not p or p.state == engine.DONE:
            return 'done'
        if p.state != engine.ACTIVE:
            return 'inactive'
        if until is not None and p.stage >= until:
            return 'at'
        if snaps is not None:
            snaps.append((sim.save(), set(sim.inside), finishes(sim, d), set(consumed)))
        if sim.stage_met(p, d):
            sim.handle_event('__any_event__', '', 1)
            continue
        before = (p.state, p.stage, list(p.counts))
        s = d.stages[p.stage]
        for i, o in enumerate(s.objectives):
            if p.counts[i] < o.need:
                feed(sim, t, o, p.counts[i], consumed)
                break
        p = sim.find_progress(d.id)
        if (p.state, p.stage, list(p.counts)) == before:
            return 'stuck'
    return 'loop'


def finishes(sim, d):
    return [x[2] for x in sim.trace if x[0] == 'finish' and low(x[1]) == low(d.id)]


def new_sim(t):
    return engine.Sim(t.defs, t.rules, t.start_items)


def check_before(t, allow, used, verbose):
    """Every step done before the quest is taken, then the quest played: counted, forgotten (done again), or stuck."""
    probs, stats = [], {}
    for d in t.defs:
        for k, s in enumerate(d.stages):
            for i, o in enumerate(s.objectives):
                sim, consumed = new_sim(t), set()
                feed(sim, t, o, 0, consumed)
                took = sim.state(d.id) != engine.INACTIVE
                take(sim, t, d)
                st = run(sim, t, d, consumed)
                if took:
                    kind = 'starts the quest'
                elif low(o.event) in STATEFUL or (low(o.event) == 'bring'):
                    kind = 'counted when its stage begins'
                else:
                    kind = 'forgotten, done again'
                stats[kind] = stats.get(kind, 0) + 1
                if st != 'done':
                    key = 'before %s.%s.%s' % (d.id, s.id, o.id)
                    if key in allow:
                        used.add(key)
                        continue
                    probs.append('%s.%s: %s %s done before the quest is taken leaves it %s (the game tells it once)'
                                 % (d.id, s.id, o.event, o.target, st))
    return probs, ['steps done before taking: ' + ', '.join('%s %d' % kv for kv in sorted(stats.items()))], None


def check_order(t, allow, used, verbose):
    """Every step of a later stage done while an earlier stage is on: skip-ahead counts it, or it is ignored and done
    again; a once-only event ignored is a dead end."""
    probs, stats = [], {}
    for d in t.defs:
        for j in range(len(d.stages)):
            for k in range(j + 1, len(d.stages)):
                for i, o in enumerate(d.stages[k].objectives):
                    if low(o.event) == 'have':
                        continue   # the pocket is read when its stage begins
                    sim, consumed = new_sim(t), set()
                    take(sim, t, d)
                    if run(sim, t, d, consumed, until=j) != 'at' or sim.find_progress(d.id).stage != j:
                        continue
                    mark = len(sim.trace)
                    feed(sim, t, o, 0, consumed)
                    skipped = any(x[0] == 'skip' and low(x[1]) == low(d.id) for x in sim.trace[mark:])
                    kind = 'counted (skip-ahead)' if skipped else 'ignored, done again'
                    stats[kind] = stats.get(kind, 0) + 1
                    st = run(sim, t, d, consumed)
                    if st != 'done':
                        key = 'order %s.%s.%s' % (d.id, d.stages[k].id, o.id)
                        if key in allow:
                            used.add(key)
                            continue
                        probs.append('%s: %s %s (stage %s) done while on stage %s leaves it %s'
                                     % (d.id, o.event, o.target, d.stages[k].id, d.stages[j].id, st))
    return probs, ['steps done early: ' + ', '.join('%s %d' % kv for kv in sorted(stats.items()))], None


def saved_fields_problems(t):
    """The fields the copy's save keeps are the C++ SaveGame ones."""
    h = t.cpp.get(os.path.join('Public', 'UI', 'LyudQuests.h'), '')
    out = []
    for field in ('Quest', 'State', 'Stage', 'Counts'):
        if not re.search(r'UPROPERTY\(SaveGame\)\s+[\w<>:, ]+\s%s\b' % field, h):
            out.append('LyudQuests.h: FLyudQuestProgress.%s is not UPROPERTY(SaveGame): a load loses it' % field)
    for field in ('Progress', 'Tracked'):
        if not re.search(r'UPROPERTY\(SaveGame\)\s+[\w<>:, ]+\s%s;' % field, h):
            out.append('LyudQuests.h: ULyudQuests.%s is not UPROPERTY(SaveGame)' % field)
    cpp = t.quests_cpp
    for what, pat in (('Inside cleared', r'Inside\.Reset\(\);'), ('counts kept per objective', r'P\.Counts\.SetNumZeroed'),
                      ('owed quests begun', r'TArray<FName> Owed;'), ('auto-start ones begun', r'AutoOwed')):
        if not re.search(pat, cpp.split('OnAfterLoad', 1)[-1].split('FDateTime ULyudQuests::Today', 1)[0]):
            out.append('LyudQuests.cpp OnAfterLoad: no longer "%s" as the copy (engine.Sim.load) does' % what)
    return out


def check_saveload(t, allow, used, verbose):
    """A save after every step of every quest and a load into a new game session: the same stage and counts come back,
    and the rest of the quest finishes the same stages the same way. The hero loads where he saved: the place he stands
    in is reported again (Inside is cleared on load)."""
    probs = saved_fields_problems(t)
    loads = 0
    for d in t.defs:
        ref, consumed = new_sim(t), set()
        take(ref, t, d)
        snaps = []
        if run(ref, t, d, consumed, snaps=snaps) != 'done':
            continue   # questsim reports a quest that does not play through
        ref_fin = finishes(ref, d)
        for n, (snap, inside, fin_before, told) in enumerate(snaps):
            loads += 1
            sim = new_sim(t)
            sim.load(snap)
            p = sim.find_progress(d.id)
            q = [x for x in snap['progress'] if low(x[0]) == low(d.id)][0]
            if (p.state, p.stage, p.counts) != (q[1], q[2], q[3]):
                probs.append('%s: loaded at step %d the quest stands on %s %s %s, saved %s %s %s'
                             % (d.id, n, p.state, p.stage, p.counts, q[1], q[2], q[3]))
                continue
            mark = len(sim.trace)
            for place in sorted(inside):
                sim.reach(place)
            st = run(sim, t, d, set(told))
            fin_after = [x[2] for x in sim.trace[mark:] if x[0] == 'finish' and low(x[1]) == low(d.id)]
            if st != 'done' or fin_before + fin_after != ref_fin or sim.rubles != ref.rubles:
                key = 'saveload %s' % d.id
                if key in allow:
                    used.add(key)
                    break
                probs.append('%s: a load at step %d (stage %s) ends %s, stages finished %s instead of %s, rubles %d/%d'
                             % (d.id, n, d.stages[q[2]].id if q[2] < len(d.stages) else q[2], st,
                                fin_before + fin_after, ref_fin, sim.rubles, ref.rubles))
                break
    return probs, ['loads walked: %d' % loads], None

# ------------------------------------------------------------------------------------------------------------ hints

SLACK_M = 20.0   # a door or a bench just outside a place's circle is still "there"
# places whose map circle is only a marker on a long strip: not judged
STRIPS = {'promenade': "the sea front runs the town's whole length (city_plan promenade_units W1-U01..); map.json's circle "
                       "(r 40 at y 850) only marks it"}
# events that begin a walk elsewhere and end at the marked place (a stage's jump lands at the walk's start)
WALKS = {'reach', 'animal_walk_reach'}


def where_index(t):
    """Every id the data gives a ground position (metres, x/y as map.json): map places, people_places places and flats,
    the plan's plots, spots and promenade units, the developer's teleports. Kinds of people_places places too."""
    pos, kinds = {}, {}

    def put(i, xy):
        if i and xy and low(i) not in pos:
            pos[low(i)] = (float(xy[0]), float(xy[1]))
    for p in t.map_json.get('places', []):
        put(p['id'], (p['x'], p['y']))
    pp = t.opt_json('PeopleData', 'people_places.json') or {}
    for p in pp.get('places', []):
        xy = p.get('door') or (p.get('slots') or [{}])[0].get('pos')
        put(p['id'], xy)
        if xy:
            kinds.setdefault(low(p.get('kind', '')), []).append((low(p['id']), (float(xy[0]), float(xy[1]))))
    for f in pp.get('flats', []) if isinstance(pp.get('flats'), list) else []:
        put(f.get('id'), f.get('door'))
    plan = t.opt_json('City', 'city_plan.json') or {}
    for k in ('plots', 'spots', 'promenade_units'):
        for o in plan.get(k, []):
            if isinstance(o, dict):
                put(o.get('id'), o.get('map') or o.get('front') or o.get('door'))
    tps = {}
    for f in sorted(questsim.glob.glob(os.path.join(t.content, 'Dev', 'teleports', '*.json'))):
        for tp in questsim.read_json(f).get('teleports', []):
            if 'x' in tp and 'y' in tp:
                tps.setdefault(low(tp['id']), (float(tp['x']), float(tp['y'])))
    return pos, kinds, tps


def resolve(pos, i):
    """A position for an id; a sub-place (P-SANATORIUM-DINING, P-T1H2/3-02) falls back to the plot it is part of."""
    i = low(i or '')
    while i:
        if i in pos:
            return pos[i]
        cut = max(i.rfind('-'), i.rfind('/'))
        if cut <= 0:
            return None
        i = i[:cut]
    return None


def person_spots(t, pos, kinds):
    """Where each person is to be found: (label, (x, y), hours) for each duty and the home."""
    acts = {a['id']: a for a in (t.opt_json('PeopleData', 'activities.json') or {}).get('activities', [])}
    out = {}
    for f in ('people.json', 'townsfolk.json'):
        for p in (t.opt_json('PeopleData', f) or {}).get('people', []):
            spots = []
            for du in p.get('duties', []):
                hours = '%s-%s' % tuple(du.get('hours', ['?', '?'])[:2])
                if du.get('place'):
                    xy = resolve(pos, du['place'])
                    if xy:
                        spots.append((du['place'], xy, hours))
                        continue
                for kind in acts.get(du.get('activity'), {}).get('places', []):
                    for pid, xy in kinds.get(low(kind), []):
                        spots.append((pid, xy, hours))
            if p.get('home'):
                xy = resolve(pos, p['home'])
                if xy:
                    spots.append((p['home'], xy, 'home'))
            out[low(p['key'])] = spots
            if p.get('body'):
                out.setdefault(low(p['body'].split('/')[-1]), spots)
    return out


def inside(t, place, xy):
    pl = t.places.get(low(place))
    if not pl or not pl.get('r') or pl.get('kind') in ('town', 'land') or low(place) in STRIPS:
        return None   # a region (club, valley, sea; the town, the land): its marker is "somewhere there", not judged
    return ((pl['x'] - xy[0]) ** 2 + (pl['y'] - xy[1]) ** 2) ** 0.5 <= pl['r'] + SLACK_M


def check_hints(t, allow, used, verbose):
    """Each objective's map marker ("place") is a map place; a reach's marker is its own target; the stage's developer
    jump lands inside the marked place; the person a talk/bring marks is found inside it (a duty or the home)."""
    pos, kinds, tps = where_index(t)
    people = person_spots(t, pos, kinds)
    probs, stats, warns = [], {}, []
    seen_unknown = set()
    devs = {(low(q.get('id', '')), low(st.get('id', ''))): st.get('dev') or {}
            for q in t.quests_json.get('quests', []) for st in q.get('stages', [])}

    def fail(key, text):
        if key in allow:
            used.add(key)
        else:
            probs.append(text)
    for d in t.defs:
        for s in d.stages:
            marked = []
            for o in s.objectives:
                if not o.place:
                    stats['no marker'] = stats.get('no marker', 0) + 1
                    continue
                if low(o.place) not in t.places:
                    fail('hint %s.%s' % (d.id, o.id), '%s.%s: marker "%s" is no map place' % (d.id, o.id, o.place))
                    continue
                if low(o.event) not in WALKS:
                    marked.append(o.place)   # a reach stage's jump lands where the walk begins, away from its end
                if low(o.event) == 'reach' and low(o.target) != low(o.place):
                    fail('hint %s.%s' % (d.id, o.id), '%s.%s: reach %s marked at %s' % (d.id, o.id, o.target, o.place))
                if low(o.event) in ('talk', 'bring'):
                    who = low(o.target.split('@')[-1])
                    spots = [sp for sp in people.get(who, []) if sp[2] != 'home']
                    if who in people and not spots:
                        stats['person without a duty spot (home only, the club)'] = stats.get('person without a duty spot (home only, the club)', 0) + 1
                        continue
                    if not spots:
                        seen_unknown.add(who)
                        stats['person not placed by the data'] = stats.get('person not placed by the data', 0) + 1
                        continue
                    ins = [inside(t, o.place, xy) for _l, xy, _h in spots]
                    if None in ins:
                        stats['region marker'] = stats.get('region marker', 0) + 1
                    elif any(ins):
                        stats['person inside the marker'] = stats.get('person inside the marker', 0) + 1
                    else:
                        near = sorted(spots, key=lambda sp: (t.places[low(o.place)]['x'] - sp[1][0]) ** 2 + (t.places[low(o.place)]['y'] - sp[1][1]) ** 2)[:3]
                        # a person's duty is not all their day (they walk, shop, sit out): told, not failed
                        warns.append('%s.%s: %s %s marked at %s; their duties are at %s'
                                     % (d.id, o.id, o.event, o.target, o.place, ', '.join('%s (%s)' % (l, h) for l, _xy, h in near)))
            tp = devs.get((low(d.id), low(s.id)), {}).get('tp')
            # (a stage with a walk lands at the walk's start; one with markers at several places, at one of its rounds)
            walks = any(low(o.event) in WALKS for o in s.objectives) or len({low(m) for m in marked}) > 1
            if tp and marked and not walks:
                xy = tps.get(low(tp)) or resolve(pos, tp)
                if not xy:
                    stats['dev jump without a fixed spot'] = stats.get('dev jump without a fixed spot', 0) + 1
                    continue
                ins = [inside(t, m, xy) for m in marked]
                if any(ins) or all(x is None for x in ins):
                    stats['dev jump inside the marker'] = stats.get('dev jump inside the marker', 0) + 1
                else:
                    fail('jump %s.%s' % (d.id, s.id), '%s.%s: the developer jump %s lands %.0f m from the marked %s'
                         % (d.id, s.id, tp, min(((t.places[low(m)]['x'] - xy[0]) ** 2 + (t.places[low(m)]['y'] - xy[1]) ** 2) ** 0.5
                                                 - t.places[low(m)]['r'] for m in marked if inside(t, m, xy) is not None),
                            '/'.join(marked)))
    info = ['markers: ' + ', '.join('%s %d' % kv for kv in sorted(stats.items()))] + ['person: ' + w for w in warns]
    if verbose and seen_unknown:
        info.append('people the data does not place (aboard the ship, the club): ' + ', '.join(sorted(seen_unknown)))
    return probs, info, None


# ------------------------------------------------------------------------------------------------------------ windows

RECURRING = {'weekly', 'date', 'nth_weekday', 'easter_orthodox', 'new_moon', 'full_moon', 'weekday_on_after', 'trigger'}


def check_windows(t, allow, used, verbose):
    """A step bound to a festival's day (festival, festival_visit/_watch/_lantern/_wish <festival>[.<phase>], a start_on
    festival) names a festival whose calendar rule comes back (each year, week or with its trigger): missed, it waits."""
    fe = t.opt_json('PeopleData', 'festivals.json') or {}
    rules = {low(f['id']): (f.get('when') or {}).get('rule', '') for f in fe.get('festivals', [])}
    probs, n = [], 0
    for d in t.defs:
        wants = [('start', d.start_event, d.start_target)] + [(s.id, o.event, o.target) for s in d.stages for o in s.objectives]
        for where, ev, tgt in wants:
            # (festival_lantern's target is the lantern's kind, sky_lantern / water_lantern: its day is the quest's start_on)
            if not low(ev).startswith('festival') or low(ev) == 'festival_lantern' or not tgt or tgt.endswith('*'):
                continue
            n += 1
            fid = low(tgt.split('.')[0])
            rule = rules.get(fid)
            if rule is None:
                probs.append('%s.%s: %s %s names no festival' % (d.id, where, ev, tgt))
            elif rule not in RECURRING:
                key = 'window %s.%s' % (d.id, where)
                if key in allow:
                    used.add(key)
                else:
                    probs.append('%s.%s: %s %s: festival %s comes by rule "%s", not known to recur' % (d.id, where, ev, tgt, fid, rule))
    return probs, ['festival steps: %d, rules: %s' % (n, ', '.join(sorted(set(rules.values()))))], None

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
    checks = [('endings: every quest ends with a response of its own', check_endings),
              ('before: a step done before the quest is taken never leaves it stuck', check_before),
              ('order: a step done out of order is counted or can be done again', check_order),
              ('saveload: a save and load after any step restores the stage and the quest ends the same', check_saveload),
              ('hints: every marker is where its step happens (map place, the jump, the person)', check_hints),
              ('windows: a festival step waits for the festival to come again', check_windows)]
    for name, fn in checks:
        probs, info, _extra = fn(t, allow_all, used, verbose)
        r.check(name, probs)
        for line in info:
            print('       %s' % line)
    # the walks would see the fault this round fixed: without BeginStage's stamp pre-count, a stamp got early is a dead end
    planted = []
    if t.rules.begin_stamp:
        t.rules.begin_stamp = False
        if not check_before(t, {}, set(), False)[0]:
            planted.append('with BeginStage reading no stamps, "before" finds no stuck quest (the walk does not feed once-only events)')
        t.rules.begin_stamp = True
    r.check('self-test: the walk finds a planted fault (BeginStage without the stamp pre-count)', planted)
    stale = sorted(set(allow_all) - used)
    r.check('allow-list: no stale lines (tools/check_quest_walk_allow.json)', ['stale: %s' % k for k in stale])
    if r.fails:
        print('%d of %d checks failed' % (r.fails, r.checks))
        return r.fails
    print('all ok (%d checks)' % r.checks)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
