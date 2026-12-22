"""Helper (not a building type; the leading underscore hides it from build_city): closed thin sheets over a
parametric grid. Used by shell_market and wave_canopy."""

from citykit import geom


def _cross_z(a, b, c):
    return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])


def _grid_normals(G, nu, nv, sign):
    """Normals at the grid's points from its neighbours (central differences, one-sided at the borders), turned to z * sign."""
    N = []
    for i in range(nu + 1):
        row = []
        for j in range(nv + 1):
            du = geom.sub(G[min(i + 1, nu)][j], G[max(i - 1, 0)][j])
            dv = geom.sub(G[i][min(j + 1, nv)], G[i][max(j - 1, 0)])
            n = geom.norm(geom.cross(du, dv))
            row.append(n if n[2] * sign >= 0 else (-n[0], -n[1], -n[2]))
        N.append(row)
    return N


def thick_sheet(m, f, nu, nv, thick, mat_top, mat_bot=None, mat_edge=None, edges="uUvV", flip=False, smooth=False):
    """A closed thin sheet. f(u, v) -> (x, y, z_top) for u, v in 0..1; thick(u, v) -> thickness measured straight
    down; the grid is nu x nv quads. The top faces up, the bottom down, `edges` (letters u=0, U=1, v=0, V=1)
    get an edge band facing outwards. Faces CCW from outside. smooth: the top and the bottom are shaded as the
    curved surface they sample (normals from the grid), so a coarser grid reads as smooth as a fine flat one;
    the edge band stays flat (a crisp rim)."""
    mat_bot = mat_bot or mat_top
    mat_edge = mat_edge or mat_top
    T = [[f(i / nu, j / nv) for j in range(nv + 1)] for i in range(nu + 1)]
    Bt = [[(p[0], p[1], p[2] - thick(i / nu, j / nv)) for j, p in enumerate(row)] for i, row in enumerate(T)]
    # orientation of the parametrisation seen from above
    c = _cross_z(T[0][0], T[nu][0], T[nu][nv]) + _cross_z(T[0][0], T[nu][nv], T[0][nv])
    up_ccw = (c > 0) != flip
    NT = _grid_normals(T, nu, nv, 1) if smooth else None
    NB = _grid_normals(Bt, nu, nv, -1) if smooth else None
    for i in range(nu):
        for j in range(nv):
            ij = ((i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1))
            q = [T[a][b_] for a, b_ in ij]
            b = [Bt[a][b_] for a, b_ in ij]
            nq = [NT[a][b_] for a, b_ in ij] if smooth else None
            nb = [NB[a][b_] for a, b_ in ij] if smooth else None
            if up_ccw:
                m.face(mat_top, q, nrm=nq)
                m.face(mat_bot, b[::-1], nrm=nb[::-1] if nb else None)
            else:
                m.face(mat_top, q[::-1], nrm=nq[::-1] if nq else None)
                m.face(mat_bot, b, nrm=nb)

    def edge(pa, pb, ba, bb, inner_mid):
        quad = [pa, pb, bb, ba]
        n = geom.cross(geom.sub(pb, pa), geom.sub(ba, pa))
        mid = tuple((pa[k] + pb[k]) / 2 for k in range(3))
        out = geom.sub(mid, inner_mid)
        # quad normal: (pb-pa) x (ba-pa)
        if sum(n[k] * out[k] for k in range(3)) < 0:
            quad = [pa, ba, bb, pb]
        m.face(mat_edge, quad)

    if "u" in edges:
        for j in range(nv):
            im = tuple((T[1][j][k] + T[1][j + 1][k]) / 2 for k in range(3))
            edge(T[0][j], T[0][j + 1], Bt[0][j], Bt[0][j + 1], im)
    if "U" in edges:
        for j in range(nv):
            im = tuple((T[nu - 1][j][k] + T[nu - 1][j + 1][k]) / 2 for k in range(3))
            edge(T[nu][j], T[nu][j + 1], Bt[nu][j], Bt[nu][j + 1], im)
    if "v" in edges:
        for i in range(nu):
            im = tuple((T[i][1][k] + T[i + 1][1][k]) / 2 for k in range(3))
            edge(T[i][0], T[i + 1][0], Bt[i][0], Bt[i + 1][0], im)
    if "V" in edges:
        for i in range(nu):
            im = tuple((T[i][nv - 1][k] + T[i + 1][nv - 1][k]) / 2 for k in range(3))
            edge(T[i][nv], T[i + 1][nv], Bt[i][nv], Bt[i + 1][nv], im)
    return T, Bt
