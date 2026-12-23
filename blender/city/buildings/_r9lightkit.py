"""Round 9 (light by time of day) helpers for the public rooms: retune a building's existing lamps in place.

The lamps keep their count and position (nothing is added, moved or removed): only lumens, colour and radius
change, so the game's lamp budget, the night kinds ("closed", "stair", "lobby") and every thing/spot stay as they are.
Each building module calls `retune(B, TABLE)` at the end of its build(), TABLE a list of
(x, y, z, lumens, colour, radius, why[, kind]) rows: the lamp at (x, y, z) (to 5 cm) gets the new values (None = keep).
The optional kind moves a lamp to another schedule (citykit.Building.lamp: "public" = the open hours, "lobby" = dusk to
dawn); used only where a room went black at an hour it is used (a game room in a lobby, a porter's lobby at night).
A row that finds no lamp, or two, raises: a lamp moved by someone else must not be retuned silently.
"""
import math


def retune(B, table, tol=0.05):
    for row in table:
        x, y, z, lm, col, rad, _why = row[:7]
        kind = row[7] if len(row) > 7 else None
        hits = [l for l in B.lamps if math.dist(l["pos"], (x, y, z)) <= tol]
        if len(hits) != 1:
            raise ValueError("%s: retune finds %d lamps at (%.2f, %.2f, %.2f)" % (B.type_id if hasattr(B, "type_id") else "?",
                                                                                 len(hits), x, y, z))
        l = hits[0]
        if lm is not None:
            l["lumens"] = lm
        if col is not None:
            l["colour"] = col
        if rad is not None:
            l["radius"] = rad
        if kind is not None:
            l["kind"] = kind
