"""The town by night: HLSL of the lit wall-flat windows, the street lamps' lenses and their fake light pools
(docs/city_night.md "The town after dark"). Pure Python (no `unreal`), so tools/city_night/window_view.py can compile
the same code as C++ and draw a facade offline; unreal/scripts/make_city_materials.py builds the materials from it.

M_City_WindowGlow (ALyudCityWindows' panes; unlit, opaque, one instance a window). Per instance custom data
(ALyudCityWindows::RebuildInstances, set once):
  0 Kind   0 curtained room, 1 open room (tulle, a wardrobe, a ceiling lamp), 2 kitchen strip light, 3 TV in a dark
           room, 4 shop, 5 street lamp lens, 6 blinds
  1 Hash   0..1 of the window: the curtains' colour and width, the lamp's place, the plants on the sill
  2 Level  its lamp's strength (0.3..1.3: the hall light through a door, a 40 W bulb, a five-arm chandelier);
           negative for a shut shop whose window display stays lit
  3 W, 4 H the opening in metres (less the frame)
  5 Cz     the pane's centre height, cm (world): the room's up, whatever way the plane's UVs run
The material's Color x Intensity (the tint's MID, ALyudCityWindows) is the lamp; the pattern only shades it, so the
twilight boost and the fallback to M_TR_Glow (no custom data) keep working.

M_City_LampPool: an additive unlit quad lying on the lane under each lamp (ALyudCityWindows' Pools): a soft ellipse
brighter under the head, stretched along the lane a little, the lamp's warm colour. No light, no shadow, no decal.
"""

# in: UV (plane 0..1), Kind, Hash, Level, Wm, Hm, Cz (cm), WP (world cm), T (s), Col (rgb), Int; out: emissive rgb
WINDOW_GLOW = r"""
float u = frac(UV.x);
float w = Wm > 0.05 ? Wm : 1.5, h = Hm > 0.05 ? Hm : 1.3;
float v = Hm > 0.05 ? saturate((WP.z - Cz) / (h * 100.0) + 0.5) : saturate(1.0 - UV.y);
float r = Hash, r2 = frac(Hash * 41.37 + 0.13), r3 = frac(Hash * 97.11 + 0.71);
float lvl = abs(Level) > 0.05 ? abs(Level) : 1.0;
float shut = Level < 0.0 ? 1.0 : 0.0;                         // a shop after hours: only its window display left on
float k = Kind + 0.5;
float3 c = Col;
// the pixel's size on the pane, m: fine patterns (tulle, folds, slats, tiles) fade to their mean before they would
// shimmer (a window 100 m off is a dozen pixels)
float fpx = max(max(abs(ddx(u)), abs(ddy(u))) * w, max(abs(ddx(WP.z)), abs(ddy(WP.z))) * 0.01);
float fine = saturate(1.5 - fpx * 30.0);        // 1 under ~1.7 cm a pixel, 0 past 5 cm
float x = u * w, y = v * h;                                  // metres from the opening's bottom left
float3 e = c;
if (k > 5.0 && k < 6.0)                                      // a street lamp's lens: a hot middle in a frosted rim
{
    float2 q = (frac(UV) - 0.5) * 2.0;
    float d = dot(q, q);
    return c * Int * (0.55 + 1.25 * exp(-d * 2.2)) * saturate(6.0 * (1.0 - max(abs(q.x), abs(q.y))) + 0.35);
}
// the room: a ceiling lamp over a place of its own (brighter toward the ceiling, a soft round patch on the back wall)
float lx = 0.25 + 0.5 * r2;
float spot = exp(-((u - lx) * (u - lx) * w * w * 2.2 + (v - 0.95) * (v - 0.95) * h * h * 2.6));
float room = lerp(0.42, 0.85, v) + 0.75 * spot;
if (k > 4.0 && k < 5.0)                                      // a shop: tube lights along the top, shelves and goods below
{
    float tube = smoothstep(0.86, 0.9, v) * (1.0 - smoothstep(0.95, 0.97, v));
    float shelf = frac(y / 0.42);
    float goods = (y < 1.45 && y > 0.25) ? lerp(0.45, 0.85, step(0.18, shelf)) : 1.0;
    float bay = floor(x / 0.7);
    float gh = frac(sin(bay * 12.9898 + floor(y / 0.42) * 78.233 + r * 37.0) * 43758.5453);
    goods *= 0.6 + 0.4 * gh;
    // the goods' own colours on the shelves: tins, packets, bottles (a tint a shelf bay, pale over the tubes' white)
    float3 ware = gh < 0.25 ? float3(1.0, 0.55, 0.35) : (gh < 0.5 ? float3(0.55, 0.8, 0.6) : (gh < 0.7 ? float3(0.6, 0.7, 1.0) : float3(1.0, 0.92, 0.7)));
    float3 shelfCol = (y < 1.45 && y > 0.25) ? ware : float3(1.0, 1.0, 1.0);
    float counter = (y < 0.95 && abs(x - w * (0.3 + 0.4 * r)) < 0.9) ? 0.55 : 1.0;
    e = c * shelfCol * (0.6 + 0.2 * v) * goods * counter + c * 1.4 * tube;
    // shut: the tubes off, the room dark, a spot or two on the goods in the window (the lower 1.3 m, near the glass)
    float sx = frac(x / 2.2 + r) - 0.5;
    float disp = exp(-sx * sx * 9.0) * (1.0 - smoothstep(0.8, 1.4, y));
    e = lerp(e, c * shelfCol * (0.05 + 1.6 * disp) * goods, shut);
    // the shop front's own posts every ~1.5 m and a dark sill
    float post = abs(frac(x / (w / max(1.0, floor(w / 1.5 + 0.5)))) - 0.5) * (w / max(1.0, floor(w / 1.5 + 0.5)));
    e *= (post > 0.5 * (w / max(1.0, floor(w / 1.5 + 0.5))) - 0.035) ? 0.06 : 1.0;
    e *= y < 0.06 ? 0.1 : 1.0;
    return e * Int * lvl;
}
if (k > 3.0 && k < 4.0)                                      // TV: a dark room, a blue light that jumps with the picture
{
    float tt = T * 1.7 + r * 61.0;
    float i0 = floor(tt), f0 = frac(tt);
    float a = frac(sin(i0 * 12.9898 + r * 7.0) * 43758.5453), b = frac(sin((i0 + 1.0) * 12.9898 + r * 7.0) * 43758.5453);
    float cut = lerp(a, b, smoothstep(0.85, 1.0, f0));        // a cut every ~0.6 s, held between
    float jitter = 0.92 + 0.08 * frac(sin(floor(T * 11.0 + r * 5.0) * 4.1) * 1373.7);
    float tx = 0.2 + 0.6 * r3;
    float pool = exp(-((u - tx) * (u - tx) * w * w * 1.4 + (v - 0.25) * (v - 0.25) * h * h * 1.2));
    e = c * (0.18 + 0.9 * pool) * (0.45 + 0.75 * cut) * jitter;
    e += float3(1.0, 0.55, 0.22) * 0.05 * (1.0 - v);           // a table lamp's warmth low in the room
}
else if (k > 2.0 && k < 3.0)                                 // a kitchen: a strip light, wall cupboards, a kettle on the sill
{
    float3 tube = float3(0.86, 1.0, 0.93);
    // the tiled wall over the worktop (15 cm tiles, a faint grout), the dark wall cupboards with their doors' edges,
    // the strip light under them; a warmer room lamp left on in a few (r3 > 0.7)
    float2 tl = abs(frac(float2(x, y) / 0.15) - 0.5);
    float tiles = (v > 0.38 && v < 0.66) ? 0.92 - 0.12 * step(0.44, max(tl.x, tl.y)) * fine : 0.78;
    // the strip light's cool white whatever the flat's lamp tint (the cool tint's brightness, its colour mostly gone)
    float3 cool = tube * dot(c, float3(0.3, 0.59, 0.11));
    e = lerp(lerp(c * tube, cool, 0.8), c * float3(1.0, 0.8, 0.55), step(0.7, r3)) * lerp(0.6, 0.8, v) * tiles;
    float doorEdge = step(0.47, abs(frac(x / 0.5) - 0.5));
    float cup = (v > 0.68 && v < 0.94) ? 0.1 + 0.06 * doorEdge : 1.0;
    e *= cup;
    e += c * tube * 0.7 * smoothstep(0.61, 0.66, v) * (1.0 - smoothstep(0.66, 0.68, v));   // the strip under the cupboards
}
else if (k > 6.0 && k < 7.0)                                 // venetian blinds half down: slats lit edge on
{
    float slat = lerp(0.62, 0.25 + 0.75 * smoothstep(0.1, 0.45, abs(frac(y / 0.05) - 0.5)), fine);
    float down = v > 0.12 + 0.5 * r2 ? 1.0 : 0.0;           // let down to here, the room open under them
    float bar = abs(v - (0.12 + 0.5 * r2)) < 0.012 ? 0.15 : 1.0;   // the bottom rail
    e = c * room * lerp(1.0, slat * 0.7, down) * bar;
}
else if (k > 1.0 && k < 2.0)                                 // an open room: tulle, a wardrobe, the lamp seen
{
    float tulle = 0.82 + 0.1 * fine * sin(x * 31.0 + sin(x * 7.0 + r * 9.0) * 2.0);
    float wx = r3 < 0.5 ? x : w - x;
    float ward = (r3 > 0.25 && r3 < 0.75 && wx < 0.42 && y < 1.05) ? 0.18 : 1.0;   // a wardrobe's dark side
    e = c * room * tulle * ward;
    float shade = exp(-((u - lx) * (u - lx) * w * w * 60.0 + (v - 0.9) * (v - 0.9) * h * h * 90.0));
    e += c * 1.4 * shade;                                     // the lampshade itself hanging in view
}
else                                                         // curtains drawn to the sides, a warm glow through them
{
    float3 cloth = r < 0.3 ? float3(0.95, 0.42, 0.25) : (r < 0.55 ? float3(1.0, 0.72, 0.35)
                 : (r < 0.75 ? float3(0.75, 0.82, 0.42) : float3(1.0, 0.6, 0.55)));
    float gap = r2 > 0.82 ? 0.0 : 0.12 + 0.3 * r2;           // half the gap between the curtains (closed for some)
    float dx = abs(u - 0.5);
    float drape = smoothstep(gap - 0.015, gap + 0.015, dx);
    float folds = 0.75 + 0.25 * fine * sin(x * 38.0 + r * 20.0) * sin(x * 13.0 + 1.3);
    float3 through = c * cloth * (0.32 + 0.18 * v) * folds;   // lamplight through the cloth
    float tulle = 0.85 + 0.08 * fine * sin(x * 29.0 + r * 3.0);
    e = lerp(c * room * tulle, through, drape);
}
// the Soviet frame: a mullion (two leaves), a transom with the fortochka over one leaf, dark sashes and a sill
if (k < 4.0 || k > 6.0)
{
    float bar = 0.022;
    float mullion = abs(x - w * 0.5) < bar ? 0.05 : 1.0;
    float tr = (abs(y - h * 0.72) < bar && (r < 0.5 ? x < w * 0.5 : x > w * 0.5)) ? 0.05 : 1.0;
    e *= w > 0.9 ? mullion * tr : 1.0;
    // a pot plant or two on the sill (a dark leafy shape against the light)
    float px = r3 * w * 0.7 + 0.15;
    float pd = length(float2((x - px) * 1.1, (y - 0.16) * 1.4));
    float plant = (r2 < 0.55 && k < 3.0) ? smoothstep(0.17, 0.12, pd + 0.03 * sin(atan2(y - 0.16, x - px) * 7.0 + r * 9.0)) : 0.0;
    float pot = (r2 < 0.55 && k < 3.0 && abs(x - px) < 0.07 && y < 0.11) ? 1.0 : 0.0;
    e *= 1.0 - 0.88 * max(plant, pot);
}
return e * Int * lvl;
"""

# in: UV (plane 0..1), Col (rgb), Int, WP (world cm), Cam (camera cm), FadeFrom, FadeTo (cm: 0 = never faded);
# out: emissive rgb (additive). The lanes' plane is 2 R long, 1.6 R across; the squares' round. The public spaces fade
# their pools in only past FadeFrom (nearer, their pooled point lights light the paving for real).
LAMP_POOL = r"""
float2 q = (frac(UV) - 0.5) * 2.0;
float d2 = dot(q, q);
float core = exp(-d2 * 7.0), wide = exp(-d2 * 2.4);
float edge = saturate((1.0 - sqrt(d2)) * 3.0);
float fade = FadeTo > FadeFrom ? smoothstep(FadeFrom, FadeTo, length(WP - Cam)) : 1.0;
return Col * Int * fade * (0.65 * core + 0.35 * wide) * edge;
"""

# M_City_Window (import_city._window_master: the Blender buildings' window cards): the lamp colour of a lit texel
# becomes a room. In: Lc (the warm..cool lamp colour the graph made), G (the texel's warmth draw, 0..1, a hash per
# window: ALyudCityBuilding), Seed (UV1: the texel), T (s). Out: rgb (before the level, the height gradient, the curtain
# and Intensity). One window in eight is a TV room (blue, cutting every ~0.6 s), one in ten a kitchen's strip light.
BUILDING_TONE = r"""
float3 c = Lc;
if (G < 0.125)
{
    float s = frac(Seed.x * 37.13 + Seed.y * 91.71);
    float tt = T * 1.7 + s * 61.0;
    float i0 = floor(tt), f0 = frac(tt);
    float a = frac(sin(i0 * 12.9898 + s * 7.0) * 43758.5453), b = frac(sin((i0 + 1.0) * 12.9898 + s * 7.0) * 43758.5453);
    c = float3(0.38, 0.5, 1.0) * (0.22 + 0.45 * lerp(a, b, smoothstep(0.85, 1.0, f0)));
}
else if (G > 0.9)
{
    c = float3(0.86, 1.0, 0.93) * 0.85;
}
return c;
"""

# The fountains at night (make_fountain_materials: M_FountainStream, M_FountainDrops; the Sun fountain and the
# Academgorodok's): lamps under the water round the stem light the falling water from below, a warm white. In: UV
# (strands, flight time s), A (0..1 along the sheet, kind: 0 jet 1 bell 2 veil), T (s), L (the sun's direction),
# Glow; out: emissive rgb (a translucent material: it shows only where the strands are). Nothing by day.
FOUNTAIN_GLOW = r"""
float night = 1.0 - smoothstep(-0.035, 0.10, L.z);
float tf = UV.y - T;
float air = saturate(A.x * 0.9 + 0.12 * sin(UV.x * 6.2832 * 3.0 + tf * 13.0) + 0.12);
float low = A.y < 0.5 ? lerp(1.0, 0.45, A.x) : lerp(0.45, 1.0, A.x);
return float3(1.0, 0.93, 0.8) * (night * Glow * low * lerp(0.5, 1.0, air));
"""

# the splashes at night: the same lamps catch every drop (in: L, Glow; out: rgb)
DROP_GLOW = r"""
float night = 1.0 - smoothstep(-0.035, 0.10, L.z);
return float3(1.0, 0.95, 0.85) * (night * Glow);
"""
