"""The player who follows the quests (tools/firstdays/README.md): always does what the journal says next, takes every quest
offered (a person met who starts one, a building entered that starts one), buys what a quest asks for.

Each act(): the quests in the journal's order (the tracked one first), each open objective of their stage, each way of
doing it (Game.ways); the first way open now and still open on arrival, the nearest, is done. Nothing doable: the
reasons are kept (Game.blocked) and the player waits half an hour where he is (an idle stretch).
"""

import datetime

import firstdays as F
from engine import low

IDLE_STEP = 30          # minutes waited when the journal has nothing to do now
SPECIES_FOR_ANY = 'GreatTit'
# markers that only mark a long strip or one end of an area (tools/check_quest_walk.py STRIPS; the club door marks the club)
STRIPS = {'promenade', 'club_door'}
MARKER_SLACK = 40       # a door, a station lobby just outside a marker's circle is still "there"


class Player:
    name = 'quests'
    takes_offers = True

    def begin(self, g):
        self.offered_seen = set()
        self.misplaced = set()
        self.cant_afford = []
        self.done_at = {}        # quest -> datetime done

    # ------------------------------------------------------------------ offers
    def take_offers(self, g):
        if not self.takes_offers:
            return False
        """A person standing near who starts a quest on a talk is talked to (the follower takes every quest offered)."""
        for d in g.w.t.defs:
            if low(d.start_event) != 'talk' or g.sim.state(d.id) != 'inactive' or d.id in self.offered_seen:
                continue
            for way in g.w.person_ways(d.start_target, g.now):
                if way.open_now and F.dist(way.xy, g.xy) <= F.MEET_R:
                    self.offered_seen.add(d.id)
                    g.say('offered: %s by %s' % (d.id, d.start_target))
                    g.go(way.xy, d.start_target)
                    g.talk(d.start_target)
                    return True
        return False

    # ------------------------------------------------------------------ one action
    def choose(self, g):
        reasons = []
        for d, p in g.active():
            for o in g.open_objectives(d, p):
                ways = g.ways(o)
                if all(w.kind == 'unmodelled' for w in ways):
                    g.unmodelled[(d.id, o.id)] = ways[0].why
                    continue
                cands = []
                inside = [w for w in ways if self.in_marker(g, o, w)]
                if inside and len(inside) < len(ways):
                    # the hint is followed: the ways inside the journal's marker first; elsewhere only when none of them is open
                    ways = inside + [w for w in ways if w not in inside]
                for w in ways:
                    if w.kind == 'unmodelled' or not w.open_now:
                        continue
                    mins, _pts, _how = g.w.route(g.xy, w.xy)
                    arrive = g.now + datetime.timedelta(minutes=mins)
                    if arrive.hour >= F.BED_HOUR or arrive.date() != g.now.date():
                        continue
                    still = [x for x in g.ways(o, arrive) if x.label == w.label and x.open_now]
                    if not still:
                        continue
                    if w.price > g.purse:
                        self.cant_afford.append((g.now, d.id, o.id, w.label, w.price, g.purse))
                        continue
                    cands.append((mins, w))
                if cands:
                    cands.sort(key=lambda c: (not self.in_marker(g, o, c[1]), c[0], c[1].price))
                    if inside and not self.in_marker(g, o, cands[0][1]):
                        g.find('shut', '%s.%s: day %d %s: nothing inside the marker %s is open (%s); done at %s instead'
                               % (d.id, o.id, g.day, g.now.strftime('%H:%M'), o.place, inside[0].why, cands[0][1].label))
                    return d, o, cands[0][1]
                shut = [w for w in ways if w.kind != 'unmodelled']
                why = shut[0].why if shut else 'no way'
                reasons.append('%s.%s: %s' % (d.id, o.id, why))
                g.blocked.setdefault((d.id, o.id), []).append((g.now, why))
        return None, None, reasons

    def act(self, g):
        if self.take_offers(g):
            return
        d, o, w = self.choose(g)
        if d is None:
            g.wait(IDLE_STEP, 'nothing in the journal can be done now: ' + ('; '.join(w[:3]) if w else 'the journal is empty'))
            return
        g.focus = (d, o)
        self.check_marker(g, d, o, w)
        g.go(w.xy, w.label)
        ev = low(o.event).split('|')[0]
        if w.kind == 'here':
            if ev in ('leave_computer', 'walk'):
                g.event('leave_computer', '', 1)
            else:
                g.advance(1)
        elif w.kind == 'place':
            g.sim.reach(o.target)
            g.sync_money()
        elif w.kind in ('person',):
            g.talk(w.person)
        elif w.kind in ('eat', 'use'):
            item = w.item if not w.item.endswith('*') else next(k for k in g.sim.inv if k.startswith(low(w.item[:-1])))
            g.sim.inv_remove(item, 1)
            if low(item).startswith('drink_'):
                g.sim.inv_add('empty_bottle', 1)   # a soda drunk leaves its bottle (LyudInventory: EmptyBottle)
            if ev == 'eat':
                g.event('eat', item, 5)
            else:
                g.advance(1)
        elif w.kind == 'wear':
            g.sim.wear(w.item)
            g.advance(1)
        elif w.kind == 'spring':
            g.sim.inv_remove('empty_bottle', 1)
            g.sim.inv_add('water', 1)
            g.event('use', 'spring', 1)
        elif w.kind in ('booth', 'buy', 'counter', 'machine'):
            g.buy(w)
        elif w.kind in ('do', 'win'):
            g.do(w, ev)
        elif w.kind == 'ask':
            g.enter(w.plot)
            g.event('ask', o.target, 2)
        elif w.kind == 'read':
            g.enter(w.plot)
            g.event('read', o.target, 5)
        elif w.kind == 'visit':
            g.enter(w.plot)
            g.advance(2)
        elif w.kind == 'feeder':
            place = low(o.target.partition('@')[2] or o.place)
            g.sim.inv_remove(w.item, 1)
            g.feeders[place] = (w.item, g.now)
            g.event(ev, o.target, 2)
        elif w.kind == 'feeder_wait':
            g.advance(F.BIRD_FEEDER_VISIT_MIN)
            g.event('feeder_visit', SPECIES_FOR_ANY if o.target in ('*', '') else o.target, 0)
        elif w.kind == 'tame':
            g.advance(F.BIRD_TAME_MIN)
            g.tamed.add(low(o.target))
            g.event('bird_tamed', o.target, 0)
        elif w.kind == 'call':
            g.event('bird_call', o.target, 2)
        else:
            g.advance(1)
        for q in [x.quest for x in g.sim.progress if x.state == 'done']:
            self.done_at.setdefault(q, g.now)

    @staticmethod
    def marker(g, o):
        if not o.place:
            return None
        pl = g.w.places.get(low(o.place))
        if not pl or not pl.get('r') or pl.get('kind') in ('town', 'land') or low(o.place) in STRIPS:
            return None
        return pl

    def in_marker(self, g, o, w):
        pl = self.marker(g, o)
        if pl is None or w.xy is None:
            return True
        return F.dist(w.xy, (pl['x'], pl['y'])) <= pl['r'] + MARKER_SLACK

    def check_marker(self, g, d, o, w):
        """The step is done where its journal marker points (a region marker is not judged)."""
        if not o.place or w.xy is None or w.kind == 'here':
            return
        pl = g.w.places.get(low(o.place))
        if not pl or not pl.get('r') or pl.get('kind') in ('town', 'land'):
            return
        off = F.dist(w.xy, (pl['x'], pl['y'])) - pl['r']
        if off > MARKER_SLACK and self.marker(g, o) is not None and (d.id, o.id) not in self.misplaced:
            self.misplaced.add((d.id, o.id))
            g.find('hint', '%s.%s: marked at %s, done at %s, %.0f m outside the marker' % (d.id, o.id, o.place, w.label, off))

    # ------------------------------------------------------------------ the suite's asserts
    def check(self, g):
        probs = []
        day = lambda dt: (dt.date() - F.START.date()).days + 1  # noqa: E731
        aw = self.done_at.get('awakening')
        if not aw or day(aw) != 1:
            probs.append('awakening is not done on day 1')
        for q in ('explore', 'owner_supper', 'town_road'):
            if q not in self.done_at:
                probs.append('%s (started by awakening) is not done in three days' % q)
        for dt, q, o, lab, price, purse in self.cant_afford:
            if day(dt) <= 2:
                probs.append('day %d %s: %s.%s asks for %s (%d) with %d in the purse' % (day(dt), dt.strftime('%H:%M'), q, o, lab, price, purse))
                break
        for a, b, why in g.idle_stretches(longer_than=180):
            probs.append('idle %s .. %s: %s' % (F.fmt_t(a), F.fmt_t(b), why[:160]))
        return probs


class Focused(Player):
    """The same follower who takes no offers: only awakening and what its rewards start (--player quests:Focused). Shows
    what the first quests alone ask of the purse and the clock."""
    name = 'quests (focused: no offers taken)'
    takes_offers = False

    def check(self, g):
        return [p for p in Player.check(self, g) if not p.startswith('idle')]
