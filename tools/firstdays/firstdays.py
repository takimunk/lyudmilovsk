#!/usr/bin/env python3
"""The first three game days, played in the offline models by a scripted player (docs/audits/first_days_quests_1222.md).

    python3 tools/firstdays/firstdays.py [--player quests|wander|birds] [--days 3] [--hours] [--check] [--json out.json]

A new game: 2026-10-20 16:00 (UGameCalendar StartDate, a Tuesday), 100 roubles and the clothes and lyud.StartFeed handfuls
of bird feed (ULyudInventory::Reset), quest `awakening` auto-started (ULyudQuests). The driver (class Game) owns the
clock, the hero's position and purse and the quest engine (tools/questsim/engine.py, the mirror of LyudQuests.cpp), and
answers questions from the game's own data:

  where and when can this objective be done   things (Content/City/interiors.json: hours, days, needs_staff, price, give,
                                              shop goods, topics, games, read texts), the plan's staff shifts
                                              (city_plan.json via tools/city/interiors.py places()), the people's duties
                                              (PeopleData/people.json, townsfolk.json: hours, days; activities.json:
                                              pose "hidden"/away = not to be talked to), the owner's booth (BoothOwner.h)
  how long it takes to get there              straight-line distance x DETOUR at the hero's run (HeroCharacter.h
                                              RunSpeed 600) or the cable car (Transport/network.json: stations, lines,
                                              speed, headway), whichever is quicker; every map place the path crosses is
                                              "reached" (LyudQuests UpdatePosition)
  what is within reach of the hero there      the things with a prompt within PROMPT_R (3 m) of the spot

The PLAYER is a strategy (README.md): an object with `name` and `act(game)`; act() calls the Game's verbs (go, talk, buy,
do, wait, sleep...), each of which advances the clock. The driver calls act() until the last day ends and writes one row
per game hour (money in/out, purse, the next quest step and whether its place is open, idle minutes, prompts near).

What is NOT modelled (told in the report, never guessed silently): the birds' real trust (feeder visits and taming are a
fixed wait, see BIRD_*), the residents' free-time wandering (only duties place a person), weather, festivals' crowds, the
yacht school, fishing luck, the camera. A step the driver cannot model is "unmodelled" and the player moves on.

Stdlib only, deterministic.
"""

import argparse
import datetime
import importlib
import json
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
ROOT = os.path.dirname(TOOLS)
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(TOOLS, 'questsim'))
sys.path.insert(0, os.path.join(TOOLS, 'city'))
sys.path.insert(0, TOOLS)
import engine  # noqa: E402
import questsim  # noqa: E402
from engine import low  # noqa: E402

START = datetime.datetime(2026, 10, 20, 16, 0)   # GameCalendar.h StartDate
START_RUBLES = 100                                 # LyudInventory.cpp Reset
RUN_MPS = 6.0                                      # HeroCharacter.h RunSpeed 600 cm/s
DETOUR = 1.35                                      # paths, stairs, doors: a straight line is never walked
PROMPT_R = 3.0                                     # "competing E prompts within 3 m"
MEET_R = 20.0                                      # a person this near a spot the hero stands at is "met"
BED_HOUR, WAKE_HOUR = 23, 8                        # the scripted player's night
BIRD_FEEDER_VISIT_MIN = 25                         # minutes per feeder visit (crude: the birds' trust is not driven here)
BIRD_TAME_MIN = 90                                 # minutes of feeding at the feeder before a tame (crude)
BIRD_PALM_TAME_MIN = 2                             # a bird taking from the palm, no feeder (birds run: 46 s on day 1)
BIRD_DAY = (8, 17)                                 # feeder visits only in daylight hours (crude)
DAYS = ('mon', 'tue', 'wed', 'thu', 'fri', 'sat', 'sun')


def read_json(*rel):
    p = os.path.join(*rel)
    with open(p, encoding='utf-8') as f:
        return json.load(f)


def in_hours(h, hours):
    """h (float hour) inside [a, b) that may wrap midnight; [a, a] is never, [0, 24] always."""
    a, b = float(hours[0]), float(hours[1])
    if a == b:
        return False
    if a < b:
        return a <= h < b
    return h >= a or h < b


def dist(a, b):
    return math.hypot(a[0] - b[0], a[1] - b[1])


def fmt_t(dt):
    return dt.strftime('%a %d %H:%M')


class Way:
    """One way to do an objective: where (xy), what (a thing, a person, a shop), whether it can be done now, and why not."""

    def __init__(self, kind, xy, label, open_now, why='', price=0, thing=None, person=None, item=None, plot=None, z=None):
        self.kind, self.xy, self.label, self.open_now, self.why = kind, xy, label, open_now, why
        self.price, self.thing, self.person, self.item, self.plot, self.z = price, thing, person, item, plot, z

    def __repr__(self):
        return '<%s %s %s%s>' % (self.kind, self.label, 'open' if self.open_now else 'shut', (' ' + self.why) if self.why else '')


class World:
    """The game's data, read once."""

    def __init__(self, root=ROOT):
        import check_quest_walk as cqw
        import interiors as I
        self.I = I
        self.t = questsim.Tree(root)
        c = self.t.content
        self.pos, self.kinds, self.tps = cqw.where_index(self.t)
        self.resolve = lambda i: cqw.resolve(self.pos, i)
        self.places = self.t.places                      # map.json places by lowered id
        data = read_json(c, 'City', 'interiors.json')
        self.acts, self.shops, self.topics, self.texts = data['acts'], data['shops'], data['topics'], data['texts']
        # the motor ship and the Far Light sit at the cruise stage, outside the map's frame: only a cruise gets there
        fr = self.t.map_json['frame']
        self.things = [th for th in data['things'] if fr['x_min'] <= th['ue'][0] / 100.0 <= fr['x_max'] and fr['y_min'] <= th['ue'][1] / 100.0 <= fr['y_max']]
        self.cruise_things = [th for th in data['things'] if th not in self.things]
        plan = read_json(c, 'City', 'city_plan.json')
        if not I.CONTENT_EXTRA['places']:
            I.load_content()
        self.staff = {}                                  # plot -> [(role, hours, days)]
        for pl in I.places(plan):
            self.staff[pl['id']] = [(r[0], r[2], I.days_of(r[3]) if len(r) > 3 else set(range(7))) for r in pl.get('staff', [])]
        for pid, pl in I.CONTENT_EXTRA['places'].items():
            self.staff.setdefault(pid, [(r[0], r[2], I.days_of(r[3]) if len(r) > 3 else set(range(7))) for r in pl.get('staff', [])])
        self.plot_xy = {}
        for th in self.things:
            self.plot_xy.setdefault(th['plot'], (th['ue'][0] / 100.0, th['ue'][1] / 100.0))
        self.load_people()
        self.load_booth()
        self.load_counters()
        self.load_transport()
        self.strings = self.t.strings

    # ---------------------------------------------------------------- people
    def load_people(self):
        c = self.t.content
        acts = {a['id']: a for a in read_json(c, 'PeopleData', 'activities.json')['activities']}
        self.people = {}   # key -> [(label, xy, hours, days, visible)]
        self.names = {}
        for f in ('people.json', 'townsfolk.json'):
            for p in read_json(c, 'PeopleData', f)['people']:
                spots = []
                for du in p.get('duties', []):
                    a = acts.get(du.get('activity'), {})
                    visible = a.get('pose') != 'hidden' and not a.get('away')
                    days = set(du['days']) if du.get('days') else set(range(7))
                    hours = du.get('hours', [0, 0])
                    xys = []
                    if du.get('place'):
                        xy = self.resolve(du['place'])
                        if xy:
                            xys.append((du['place'], xy))
                    if not xys:
                        for kind in a.get('places', []):
                            for pid, xy in self.kinds.get(low(kind), [])[:1]:
                                xys.append((pid, xy))
                    for lab, xy in xys:
                        spots.append((lab, xy, hours, days, visible, du.get('activity')))
                # the club's regulars play at the club in their free time (activities.json play_club hours)
                if p.get('club_seat'):
                    spots.append(('club', (self.places['club']['x'], self.places['club']['y'] + 60), acts['play_club'].get('hours', [10, 1]),
                                  set(range(7)), True, 'play_club'))
                self.people[low(p['key'])] = spots
                if p.get('body'):
                    self.people.setdefault(low(p['body'].split('/')[-1]), spots)

    def person_ways(self, key, dt, activity=None):
        """Where the person can be talked to at dt: the visible duties on that weekday and hour (the people sim's free time is
        not modelled: a person off duty is "somewhere")."""
        h = dt.hour + dt.minute / 60.0
        wd = dt.weekday()
        out = []
        for lab, xy, hours, days, visible, act in self.people.get(low(key), []):
            if activity and act != activity:
                continue
            # a duty past midnight belongs to the day it began on
            day = wd if not (float(hours[0]) > float(hours[1]) and h < float(hours[1])) else (wd - 1) % 7
            now = visible and day in days and in_hours(h, hours)
            why = '' if now else ('%s is %s there (not to be met)' % (key, act) if not visible else '%s there %s-%s %s' % (
                act, hours[0], hours[1], ','.join(DAYS[d] for d in sorted(days)) if len(days) < 7 else 'daily'))
            out.append(Way('person', xy, '%s at %s' % (key, lab), now, why, person=key))
        return out

    # ---------------------------------------------------------------- the owner's booth (BoothOwner.h, BoothOwner.cpp Goods)
    def load_booth(self):
        h = questsim.read(os.path.join(self.t.src, 'Public', 'BoothOwner.h'))

        def v(name, d):
            m = re.search(r'int32 %s = (\d+);' % name, h)
            return int(m.group(1)) if m else d
        self.booth = [('bird_feed', v('FeedPrice', 12)), ('head_lamp', v('HeadLampPrice', 40)), ('binoculars', v('BinocularsPrice', 60))]
        club = self.places['club']
        self.booth_xy = (club['x'], club['y'] + 40)

    # ---------------------------------------------------------------- people who sell while at work, and the soda machines
    def load_counters(self):
        """PeopleData/counters.json (ULyudCounterTradeSubsystem: T while the person does that activity at its place) and the
        soda machines (VendingMachine.cpp Drinks: four bottles at 25, bird feed at 15 for 5 handfuls): the club hall's
        (owner_supper: "the machine in the hall") and the plan's street_machines of kind soda."""
        c = read_json(self.t.content, 'PeopleData', 'counters.json')
        self.counters = c['counters']
        src = questsim.read(os.path.join(self.t.src, 'Private', 'VendingMachine.cpp'))
        self.soda = [(m.group(1), int(m.group(2)), int(m.group(3))) for m in re.finditer(r'\{ TEXT\("(\w+)"\), [^,]+, (\d+), (\d+) \}', src)]
        club = self.places['club']
        self.machines = [('club hall machine', (club['x'], club['y'] + 30))]
        # the station lobbies' machines (Transport/lobby.json: each vestibule style's Vending stock; price 0 = the item's own)
        inv = questsim.read(os.path.join(self.t.src, 'Private', 'LyudInventory.cpp'))
        own = {m.group(1): int(m.group(2)) for m in re.finditer(
            r'Good\(TEXT\("(\w+)"\),\s*K::\w+,\s*L::\w+,\s*FVector\([^)]*\),\s*FLinearColor\([^)]*\),\s*(\d+)', inv)}
        lobby = read_json(self.t.content, 'Transport', 'lobby.json')
        net = read_json(self.t.content, 'Transport', 'network.json')
        self.lobby_machines = []   # (station, xy, [(item, price, count)])
        for st in net['stations']:
            for r in lobby['layout'].get(st.get('style'), {}).get('replace', []):
                if r.get('item') == 'Vending' and r.get('stock') in lobby['stock']:
                    goods = [(g['item'], int(g.get('price') or own.get(g['item'], 0)), int(g.get('count', 1))) for g in lobby['stock'][r['stock']]]
                    self.lobby_machines.append((st['id'], tuple(st['at']), goods))
        plan = read_json(self.t.content, 'City', 'city_plan.json')
        for m in plan.get('street_machines', []):
            if m.get('kind') == 'soda':
                xy = m.get('map') or m.get('front')
                self.machines.append((m['id'], (xy[0], xy[1])))

    def counter_ways(self, item, dt, pat=None):
        out = []
        for c in self.counters:
            for g in c['goods']:
                if low(g['item']) == low(item) or (pat is not None and low(g['item']).startswith(low(pat))):
                    for x in self.person_ways(c['person'], dt, activity=c['activity']):
                        out.append(Way('counter', x.xy, '%s from %s' % (g['item'], x.label), x.open_now, x.why, price=int(g['price']),
                                       person=c['person'], item=g['item']))
        return out

    def machine_ways(self, item):
        out = []
        for it, price, count in self.soda:
            if low(it) == low(item):
                for mid, xy in self.machines:
                    out.append(Way('machine', xy, '%s from the soda machine %s' % (it, mid), True, price=price, item=it))
                    out[-1].count = count
        for st, xy, goods in self.lobby_machines:
            for it, price, count in goods:
                if low(it) == low(item):
                    out.append(Way('machine', xy, '%s from the machine in the %s station lobby' % (it, st), True, price=price, item=it))
                    out[-1].count = count
        return out

    # ---------------------------------------------------------------- the cable car (Transport/network.json)
    def load_transport(self):
        n = read_json(self.t.content, 'Transport', 'network.json')
        self.stations = {s['id']: tuple(s['at']) for s in n['stations']}
        self.cab_speed = float(n['defaults'].get('speed', 6.0))
        self.headway = float(n['defaults'].get('headway', 28.0))
        self.lines = [l['stops'] for l in n['lines']]

    def ride_minutes(self, a, b):
        """Cable car minutes from station a to b (one change at a shared stop at most), or None."""
        best = None
        for line in self.lines:
            if a in line and b in line:
                d = sum(dist(self.stations[line[i]], self.stations[line[i + 1]]) for i in range(min(line.index(a), line.index(b)), max(line.index(a), line.index(b))))
                m = (d / self.cab_speed + self.headway / 2 + 14 * abs(line.index(a) - line.index(b))) / 60.0
                best = m if best is None else min(best, m)
        if best is None:
            for la in self.lines:
                for lb in self.lines:
                    if la is lb or a not in la or b not in lb:
                        continue
                    for x in set(la) & set(lb):
                        m1, m2 = self.ride_minutes(a, x), self.ride_minutes(x, b)
                        if m1 is not None and m2 is not None:
                            best = m1 + m2 + 1 if best is None else min(best, m1 + m2 + 1)
        return best

    def route(self, a, b):
        """(minutes, [points]) the quicker of on foot and by cable car."""
        walk = dist(a, b) * DETOUR / RUN_MPS / 60.0
        best = (walk, [a, b], 'foot')
        for sa, pa in self.stations.items():
            for sb, pb in self.stations.items():
                if sa == sb:
                    continue
                r = self.ride_minutes(sa, sb)
                if r is None:
                    continue
                m = (dist(a, pa) + dist(pb, b)) * DETOUR / RUN_MPS / 60.0 + r
                if m < best[0] - 0.5:
                    best = (m, [a, pa, pb, b], 'cable %s-%s' % (sa, sb))
        return best

    # ---------------------------------------------------------------- things
    def thing_xyz(self, th):
        return (th['ue'][0] / 100.0, th['ue'][1] / 100.0, th['ue'][2] / 100.0)

    def staffed(self, th, act, dt):
        ns = act.get('needs_staff', '')
        if ns in ('', '*') or act.get('any_hour'):
            return True, ''
        h = dt.hour + dt.minute / 60.0
        for role, hours, days in self.staff.get(th['plot'], []):
            if role == ns and dt.weekday() in days and in_hours(h, hours):
                return True, ''
        shifts = ['%s-%s %s' % (hh[0], hh[1], ','.join(DAYS[d] for d in sorted(dd)) if len(dd) < 7 else 'daily')
                  for r, hh, dd in self.staff.get(th['plot'], []) if r == ns]
        return False, 'no %s on shift (%s)' % (ns, '; '.join(shifts) or 'never staffed')

    def thing_open(self, th, dt):
        act = self.acts.get(th.get('act'), {})
        if act.get('any_hour'):
            return True, ''
        h = dt.hour + dt.minute / 60.0
        if dt.weekday() not in self.I.days_of(th.get('days', 'mon-sun')) or not in_hours(h, th.get('hours', [0, 24])):
            return False, 'open %s-%s %s' % (th.get('hours', [0, 24])[0], th.get('hours', [0, 24])[1], th.get('days', 'mon-sun'))
        return self.staffed(th, act, dt)

    def thing_way(self, kind, th, dt, label, price=0, item=None):
        ok, why = self.thing_open(th, dt)
        x, y, z = self.thing_xyz(th)
        return Way(kind, (x, y), label, ok, why, price=price, thing=th, item=item, plot=th['plot'], z=z)

    def prompts_near(self, xy, z=None, r=PROMPT_R, plot=None):
        """The things with an E prompt within r of a spot (3D when the spot's height is known; same plot when given)."""
        out = []
        for th in self.things:
            if plot and th['plot'] != plot:
                continue
            x, y, tz = self.thing_xyz(th)
            d = math.sqrt((x - xy[0]) ** 2 + (y - xy[1]) ** 2 + ((tz - z) ** 2 if z is not None else 0))
            if d <= r and self.acts.get(th.get('act'), {}).get('prompt'):
                out.append(th['id'])
        return out

    def text(self, key, lang='en'):
        return self.strings.get(lang, {}).get(key, '')


class Game:
    """The clock, the hero and the quest engine; the verbs a player strategy calls."""

    def __init__(self, world, days=3, lang='en'):
        self.w = world
        self.lang = lang
        self.sim = engine.Sim(world.t.defs, world.t.rules, world.t.start_items)
        self.now = START
        self.end = START.replace(hour=0, minute=0) + datetime.timedelta(days=days)   # midnight after the last day (day 1 = Tue 16:00..24:00)
        self.xy = (world.places['club']['x'], world.places['club']['y'])
        self.purse = START_RUBLES
        self._sim_rubles = 0
        self.money = []        # (dt, +/-n, why)
        self.log = []          # (dt, text)
        self.idle = []         # (dt0, dt1, why)
        self.hours = []        # the per-hour rows
        self.unmodelled = {}   # (quest, objective) -> why
        self.blocked = {}      # (quest, objective) -> [why at dt]
        self.found = []        # findings the run raises (kind, text)
        self.feeders = {}      # place -> (feed item, filled at)
        self.feeder_visits = {}
        self.tamed = set()
        self.asleep = False
        self.focus = None      # (QuestDef, Objective) the player works on: a player sets it, the hour row shows it
        self.plot_in = None
        self._hour_mark = self.now.replace(minute=0)
        self._hour_in = self._hour_out = 0
        self._hour_idle = 0.0
        self._hour_step = None
        self.say('new game: %d roubles, quest awakening' % self.purse)

    # ---------------------------------------------------------------- helpers
    @property
    def hour(self):
        return self.now.hour + self.now.minute / 60.0

    @property
    def day(self):
        return (self.now.date() - START.date()).days + 1

    def done(self):
        return self.now >= self.end

    def say(self, text):
        self.log.append((self.now, text))

    def find(self, kind, text):
        if (kind, text) not in self.found:
            self.found.append((kind, text))

    def sync_money(self):
        if self.sim.rubles != self._sim_rubles:
            n = self.sim.rubles - self._sim_rubles
            self._sim_rubles = self.sim.rubles
            self.purse += n
            self.money.append((self.now, n, 'quest reward'))
            self._hour_in += n
            self.say('reward +%d (purse %d)' % (n, self.purse))

    def advance(self, minutes, idle_why=None):
        """Moves the clock; closes the hour rows it crosses."""
        minutes = max(0.0, float(minutes))
        target = self.now + datetime.timedelta(minutes=minutes)
        if idle_why:
            self.idle.append((self.now, target, idle_why))
        while self._hour_mark + datetime.timedelta(hours=1) <= target:
            nxt = self._hour_mark + datetime.timedelta(hours=1)
            if idle_why:
                self._hour_idle += (nxt - max(self.now, self._hour_mark)).total_seconds() / 60.0
            self.now = nxt
            self.close_hour()
        if idle_why:
            self._hour_idle += (target - max(self.now, self._hour_mark)).total_seconds() / 60.0
        self.now = target

    def close_hour(self):
        step = self.focus if self.focus and self.sim.state(self.focus[0].id) == engine.ACTIVE else self.next_step()
        row = {'t': self._hour_mark.strftime('%a %d %H:00'), 'day': (self._hour_mark.date() - START.date()).days + 1,
               'hour': self._hour_mark.hour, 'in': self._hour_in, 'out': self._hour_out, 'purse': self.purse,
               'idle': round(self._hour_idle), 'asleep': self.asleep}
        if step:
            q, o = step
            ways = self.ways(o, self._hour_mark)
            open_ways = [w for w in ways if w.open_now]
            best = open_ways[0] if open_ways else (ways[0] if ways else None)
            row.update({'quest': q.id, 'obj': o.id, 'line': self.w.text('quest.%s.%s.obj' % (q.id, o.id), self.lang),
                        'open': bool(open_ways), 'ways': len(ways), 'why': '' if open_ways or not ways else ways[0].why,
                        'marker': o.place or ''})
            if best and best.kind != 'unmodelled':
                row['prompts'] = len(self.w.prompts_near(best.xy, best.z, plot=best.plot)) if best.thing else len(
                    self.w.prompts_near(best.xy, None))
        self.hours.append(row)
        self._hour_mark += datetime.timedelta(hours=1)
        self._hour_in = self._hour_out = 0
        self._hour_idle = 0.0

    # ---------------------------------------------------------------- what the journal says
    def active(self):
        """The active quests, the tracked one first (the journal's order), then main ones, then by start."""
        tracked = low(self.sim.shown_quest())
        act = [p for p in self.sim.progress if p.state == engine.ACTIVE]
        act.sort(key=lambda p: (low(p.quest) != tracked, not (self.sim.find_def(p.quest) or engine.QuestDef({})).main))
        return [(self.sim.find_def(p.quest), p) for p in act if self.sim.find_def(p.quest)]

    def open_objectives(self, d, p):
        s = d.stages[p.stage]
        return [o for i, o in enumerate(s.objectives) if i >= len(p.counts) or p.counts[i] < o.need]

    def next_step(self):
        """The first open objective in the journal's order that the day-player can model (else the first at all)."""
        first = None
        for d, p in self.active():
            for o in self.open_objectives(d, p):
                first = first or (d, o)
                if any(w.kind != 'unmodelled' for w in self.ways(o, self._hour_mark)):
                    return d, o
        return first

    # ---------------------------------------------------------------- where and when an objective can be done
    def ways(self, o, dt=None):
        dt = dt or self.now
        ev, tgt = low(o.event).split('|')[0], o.target or ''
        w = self.w
        out = []
        if ev in ('leave_computer', 'walk'):
            return [Way('here', self.xy, 'anywhere', True)]
        if ev == 'reach':
            pl = w.places.get(low(tgt))
            xy = (pl['x'], pl['y']) if pl else w.resolve(tgt)
            return [Way('place', xy, tgt, True)] if xy else [Way('unmodelled', None, tgt, False, 'no position for %s' % tgt)]
        if ev in ('talk',):
            if low(tgt) == 'owner':
                return [Way('person', w.booth_xy, 'owner at the booth', in_hours(dt.hour + dt.minute / 60.0, [12, 2]), 'booth 12-2', person='owner')]
            return w.person_ways(tgt, dt) or [Way('unmodelled', None, tgt, False, '%s is placed by no duty' % tgt)]
        if ev == 'bring':
            item, _, who = tgt.partition('@')
            if self.sim.count(item) < o.need:
                return self.item_ways(item, dt)
            o2 = engine.Objective({'event': 'talk', 'target': who})
            return self.ways(o2, dt)
        if ev in ('have', 'get'):
            if ev == 'have' and self.sim.count(tgt) >= o.need:
                return [Way('here', self.xy, 'in the pocket', True)]
            out = self.item_ways(tgt, dt)
            if low(tgt) == 'water' and self.sim.count('empty_bottle') > 0:
                # South/LyudSouthUses.cpp: the spring and the fountains fill an empty bottle (any soda drunk leaves one)
                pl = w.places.get('south_spring')
                out.insert(0, Way('spring', (pl['x'], pl['y']), 'fill a bottle at the spring', True, item='water'))
            return out
        if ev == 'do' and low(tgt).startswith('aton_'):
            return [Way('unmodelled', None, tgt, False, 'the LAB-2 terminal (LyudAtonLab, code) is not modelled')]
        if ev in ('do', 'win'):
            for th in w.things:
                a = w.acts.get(th.get('act'), {})
                if engine.target_matches(tgt, a.get('target', ''), self.sim.rules) and (ev == 'do' or a.get('game')):
                    if ev == 'do' and a.get('event') != 'do':
                        continue
                    out.append(w.thing_way(ev, th, dt, '%s at %s' % (a.get('target'), th['id']), price=int(a.get('price', 0) or 0)))
            return out or [Way('unmodelled', None, tgt, False, 'no thing runs %s %s' % (ev, tgt))]
        if ev == 'ask':
            for th in w.things:
                a = w.acts.get(th.get('act'), {})
                if tgt in (th.get('topics') or []) or tgt in (a.get('topics') or []):
                    out.append(w.thing_way('ask', th, dt, 'ask %s at %s' % (tgt, th['id'])))
            return out or [Way('unmodelled', None, tgt, False, 'no counter offers topic %s' % tgt)]
        if ev == 'read':
            for th in w.things:
                a = w.acts.get(th.get('act'), {})
                if a.get('read') == tgt:
                    out.append(w.thing_way('read', th, dt, 'read %s at %s' % (tgt, th['id'])))
            return out or [Way('unmodelled', None, tgt, False, 'no thing reads %s' % tgt)]
        if ev == 'visit':
            ths = [th for th in w.things if th['plot'] == tgt or th['plot'].startswith(tgt + '/')]
            opened = [w.thing_way('visit', th, dt, 'visit %s' % tgt) for th in ths[:40]]
            opened.sort(key=lambda x: not x.open_now)
            return opened[:1] or [Way('unmodelled', None, tgt, False, 'plot %s has no things' % tgt)]
        if ev in ('eat', 'use', 'wear'):
            if self.sim.count(tgt) >= 1 or (tgt.endswith('*') and any(k.startswith(low(tgt[:-1])) for k in self.sim.inv)):
                return [Way(ev, self.xy, '%s %s' % (ev, tgt), True, item=tgt)]
            return self.item_ways(tgt, dt)
        if ev == 'feeder_fill':
            if self.sim.count('feeder') < 1:
                return self.item_ways('feeder', dt)
            feeds = [k for k in self.sim.inv if k.startswith('feed_') or k == 'bird_feed']
            if not feeds:
                return self.item_ways('bird_feed', dt)
            pl = w.places.get(low(o.place))
            xy = (pl['x'], pl['y']) if pl else self.xy
            return [Way('feeder', xy, 'put up and fill a feeder at %s' % (o.place or 'here'), True, item=feeds[0])]
        if ev == 'feeder_fill_at':
            feed, _, place = tgt.partition('@')
            for need in ('feeder', feed):
                if self.sim.count(need) < 1:
                    return self.item_ways(need, dt)
            pl = w.places.get(low(place))
            return [Way('feeder', (pl['x'], pl['y']), 'fill the feeder at %s' % place, True, item=feed)] if pl else [
                Way('unmodelled', None, tgt, False, 'no place %s' % place)]
        if ev == 'feeder_visit':
            place = low(o.place)
            pl = w.places.get(place)
            if place not in self.feeders:
                return [Way('unmodelled', None, tgt, False, 'no feeder filled at %s' % place)]
            h = dt.hour + dt.minute / 60.0
            return [Way('feeder_wait', (pl['x'], pl['y']), 'watch the feeder at %s' % place, in_hours(h, BIRD_DAY),
                        'birds come to feeders %d-%d (crude)' % BIRD_DAY)]
        if ev == 'bird_tamed':
            place = low(o.place)
            pl = w.places.get(place)
            if not pl:
                return [Way('unmodelled', None, tgt, False, 'no place %s' % place)]
            if place not in self.feeders and not any(k.startswith('feed_') or k == 'bird_feed' for k in self.sim.inv):
                return self.item_ways('bird_feed', dt)   # tamed from the palm: any feed in the hand
            h = dt.hour + dt.minute / 60.0
            return [Way('tame', (pl['x'], pl['y']), 'tame a %s at %s' % (tgt, place), in_hours(h, BIRD_DAY), 'daylight %d-%d (crude)' % BIRD_DAY)]
        if ev == 'bird_call':
            bird, _, who = tgt.partition('.')
            if low(bird) not in self.tamed:
                return [Way('unmodelled', None, tgt, False, 'no tame %s' % bird)]
            return [Way('call', x.xy, 'call the %s to %s' % (bird, x.label), x.open_now, x.why, person=who) for x in w.person_ways(who, dt)]
        return [Way('unmodelled', None, tgt, False, 'event %s is not modelled by the day-player' % ev)]

    def item_ways(self, item, dt):
        w = self.w
        out = []
        if low(item) in [low(i) for i, _p in w.booth]:
            price = dict(w.booth)[low(item)]
            out.append(Way('booth', w.booth_xy, 'the owner\'s booth', in_hours(dt.hour + dt.minute / 60.0, [12, 2]), 'booth 12-2', price=price, item=item))
        pat = item[:-1] if item.endswith('*') else None
        out += w.counter_ways(item, dt, pat)
        if pat is None:
            out += w.machine_ways(item)
        for th in w.things:
            a = w.acts.get(th.get('act'), {})
            for g in w.shops.get(a.get('shop', ''), {}).get('goods', []):
                if low(g['item']) == low(item) or (pat is not None and low(g['item']).startswith(low(pat))):
                    out.append(w.thing_way('buy', th, dt, 'buy %s at %s (%s)' % (g['item'], th['id'], a.get('shop')), price=int(g['price']), item=g['item']))
            for g in a.get('give', []):
                if low(g[0]) == low(item) or (pat is not None and low(g[0]).startswith(low(pat))):
                    out.append(w.thing_way('do', th, dt, '%s gives %s at %s' % (a.get('target'), g[0], th['id']), price=int(a.get('price', 0) or 0), item=g[0]))
        return out or [Way('unmodelled', None, item, False, 'nothing in the data sells or gives %s' % item)]

    # ---------------------------------------------------------------- verbs (each advances the clock)
    def go(self, xy, label=''):
        if xy is None:
            return
        mins, pts, how = self.w.route(self.xy, xy)
        if mins < 0.05:
            return
        # the map places the path crosses are "reached" in order (LyudQuests UpdatePosition, radius); sampled every 4 m
        crossed = []
        for a, b in zip(pts, pts[1:]):
            if 'cable' in how and pts.index(a) == 1:
                crossed.append(self.station_place(b))
                continue
            n = max(1, int(dist(a, b) / 4.0))
            for i in range(n + 1):
                p = (a[0] + (b[0] - a[0]) * i / n, a[1] + (b[1] - a[1]) * i / n)
                for pid, pl in self.w.places.items():
                    if pl.get('r') and dist(p, (pl['x'], pl['y'])) <= pl['r'] and (not crossed or crossed[-1] != pid):
                        crossed.append(pid)
        self.say('go %s (%s, %.0f min)' % (label, how, mins))
        self.plot_in = None
        self.advance(mins)
        self.xy = xy
        for pid in crossed:
            if pid:
                self.sim.reach(pid)
        self.sync_money()

    def station_place(self, xy):
        for pid, pl in self.w.places.items():
            if pl.get('kind') == 'transport' and dist(xy, (pl['x'], pl['y'])) <= max(pl.get('r', 0), 25):
                return pid
        return None

    def enter(self, plot):
        if plot and plot != self.plot_in:
            self.plot_in = plot
            top = plot.split('/')[0]
            self.sim.handle_event('visit', top, 1)
            self.sync_money()

    def talk(self, key, minutes=3):
        self.say('talk %s' % key)
        self.advance(minutes)
        self.sim.handle_event('talk', key, 1)
        self.sync_money()

    def spend(self, n, why):
        if n <= 0:
            return True
        if self.purse < n:
            return False
        self.purse -= n
        self._hour_out += n
        self.money.append((self.now, -n, why))
        return True

    def buy(self, way, minutes=2):
        if not self.spend(way.price, 'buy %s' % way.item):
            return False
        if way.thing:
            self.enter(way.thing['plot'])
        self.say('buy %s for %d (purse %d)' % (way.item, way.price, self.purse))
        self.advance(minutes)
        n = getattr(way, 'count', 0) or (5 if way.kind == 'booth' and low(way.item) == 'bird_feed' else 1)
        self.sim.inv_add(way.item, n)
        self.sync_money()
        return True

    def do(self, way, ev='do'):
        th = way.thing
        a = self.w.acts.get(th.get('act'), {})
        if not self.spend(int(a.get('price', 0) or 0), 'act %s' % a.get('target')):
            return False
        self.enter(th['plot'])
        self.say('%s %s' % (ev, a.get('target')))
        self.advance(max(1, int(a.get('minutes', 0) or 0)))
        for g in a.get('give', []):
            self.sim.inv_add(g[0], int(g[1]) if len(g) > 1 else 1)
        self.sim.handle_event('do', a.get('target', ''), 1)
        if a.get('game') and ev == 'win':
            self.sim.handle_event('win', a.get('target', ''), 1)
        self.sync_money()
        return True

    def event(self, ev, target, minutes=1, n=1):
        self.say('%s %s' % (ev, target))
        self.advance(minutes)
        self.sim.handle_event(ev, target, n)
        self.sync_money()

    def wait(self, minutes, why):
        self.advance(minutes, idle_why=why)

    def sleep(self):
        """Back to the club and to bed at BED_HOUR; up at WAKE_HOUR (the hero room: docs/hero_room.md)."""
        club = (self.w.places['club']['x'], self.w.places['club']['y'])
        if dist(self.xy, club) > 30:
            self.go(club, 'home to sleep')
        wake = (self.now + datetime.timedelta(hours=12)).replace(hour=WAKE_HOUR, minute=0)
        if self.now.hour < WAKE_HOUR:
            wake = self.now.replace(hour=WAKE_HOUR, minute=0)
        self.say('sleep until %s' % fmt_t(wake))
        self.asleep = True
        self.advance((min(wake, self.end) - self.now).total_seconds() / 60.0)
        self.asleep = False

    def bedtime(self):
        return self.now.hour >= BED_HOUR or self.now.hour < WAKE_HOUR

    # ---------------------------------------------------------------- the run
    def run(self, player):
        self.say('player: %s' % player.name)
        self.player = player
        if hasattr(player, 'begin'):
            player.begin(self)
        guard = 0
        while not self.done():
            before = self.now
            if self.bedtime():
                self.sleep()
                continue
            player.act(self)
            if self.now <= before:
                self.wait(10, 'the player did nothing')
            guard += 1
            if guard > 20000:
                raise RuntimeError('the player never moves the clock')
        return self

    # ---------------------------------------------------------------- the report
    def idle_stretches(self, longer_than=60):
        """Waking stretches of idle time longer than `longer_than` minutes, merged across consecutive waits."""
        out = []
        for a, b, why in self.idle:
            if out and abs((a - out[-1][1]).total_seconds()) < 90:
                out[-1] = (out[-1][0], b, out[-1][2] if why == out[-1][2] else out[-1][2] + '; ' + why)
            else:
                out.append((a, b, why))
        return [(a, b, why) for a, b, why in out if (b - a).total_seconds() / 60.0 > longer_than]

    def day_money(self):
        out = {}
        for dt, n, why in self.money:
            d = (dt.date() - START.date()).days + 1
            r = out.setdefault(d, {'in': 0, 'out': 0, 'items': []})
            r['in' if n > 0 else 'out'] += abs(n)
            r['items'].append('%s %+d %s' % (dt.strftime('%H:%M'), n, why))
        return out

    def report(self, hours=False, out=sys.stdout):
        p = lambda *a: print(*a, file=out)  # noqa: E731
        p('== first days: %s, %s .. %s' % (getattr(self, 'player_name', '?'), fmt_t(START), fmt_t(self.end)))
        if hours:
            p('-- hours (in/out/purse, idle min, next step [open?], prompts within %.0f m)' % PROMPT_R)
            for r in self.hours:
                if r['asleep']:
                    continue
                p('%s  +%-3d -%-3d %4d  idle %2d  %s.%s [%s]%s%s' % (
                    r['t'], r['in'], r['out'], r['purse'], r['idle'], r.get('quest', '-'), r.get('obj', '-'),
                    'open' if r.get('open') else 'SHUT', ('  prompts %d' % r['prompts']) if 'prompts' in r else '',
                    ('  (' + r['why'] + ')') if r.get('why') else ''))
        p('-- money per day')
        for d, r in sorted(self.day_money().items()):
            p('day %d: in %d, out %d; %s' % (d, r['in'], r['out'], ', '.join(r['items'])))
        p('purse at the end: %d' % self.purse)
        p('-- quests')
        for q in self.sim.progress:
            p('%-26s %s%s' % (q.quest, q.state, (' at stage %d' % q.stage) if q.state == engine.ACTIVE else ''))
        p('-- idle stretches over an hour (awake)')
        for a, b, why in self.idle_stretches():
            p('%s .. %s  %s' % (fmt_t(a), fmt_t(b), why))
        if self.unmodelled:
            p('-- steps the day-player cannot model')
            for (q, o), why in sorted(self.unmodelled.items()):
                p('%s.%s: %s' % (q, o, why))
        if hasattr(self, 'player') and hasattr(self.player, 'report'):
            self.player.report(self, out)
        if self.found:
            p('-- findings')
            for k, t in self.found:
                p('%s: %s' % (k, t))


def load_player(name):
    """A strategy module tools/firstdays/<name>.py with a class Player (README.md); 'module:Class' picks another class."""
    mod, _, cls = name.partition(':')
    return getattr(importlib.import_module(mod), cls or 'Player')()


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--player', default='quests')
    ap.add_argument('--days', type=int, default=3)
    ap.add_argument('--hours', action='store_true', help='print the per-hour rows')
    ap.add_argument('--log', action='store_true', help='print every action')
    ap.add_argument('--check', action='store_true', help="run the player's asserts (Player.check(game) -> [problems])")
    ap.add_argument('--json', help='write the hour rows, money and findings here')
    ap.add_argument('--lang', default='en')
    a = ap.parse_args(argv)
    world = World()
    player = load_player(a.player)
    g = Game(world, a.days, a.lang)
    g.player_name = player.name
    g.run(player)
    if a.log:
        for dt, t in g.log:
            print(fmt_t(dt), t)
    g.report(hours=a.hours)
    if a.json:
        with open(a.json, 'w', encoding='utf-8') as f:
            json.dump({'hours': g.hours, 'money': [(fmt_t(d), n, w) for d, n, w in g.money], 'found': g.found,
                       'quests': [(q.quest, q.state, q.stage) for q in g.sim.progress]}, f, ensure_ascii=False, indent=1)
    if a.check:
        probs = player.check(g) if hasattr(player, 'check') else []
        for x in probs:
            print('FAIL', x)
        print('first days (%s): %s' % (player.name, 'all ok' if not probs else '%d problems' % len(probs)))
        return 1 if probs else 0
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
