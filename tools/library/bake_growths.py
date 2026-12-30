"""Movement for the things that grow where they should not.

  python tools/library/bake_growths.py        writes src/assets/library/growth-stir.bin (resource 7346)

Nobody recorded a mushroom, so it is made up here: for each model a calm loop (it breathes) and an upset one (it has noticed the
fire). Every frame is how far each vertex of the library OBJ is from where it was modelled. renderer/Growths.cpp plays them.

File: 'STR1', count; per model: slot, vertices, calm frames, upset frames, calm seconds, upset seconds, step (metres a unit);
the vertices as modelled; then the frames, three signed bytes a vertex.
"""
import json, os, struct
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
LIB = os.path.join(ROOT, 'src', 'assets', 'library')
CALM, UPSET, CALM_S, UPSET_S = 24, 16, 5.2, 1.3
TAU = 2 * np.pi
sin, cos = np.sin, np.cos


def ease(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def turn(P, w, at, axis, angle):
    """P turned about a line through `at`, each vertex by its own share w of the angle (radians)."""
    k = np.asarray(axis, float) / np.linalg.norm(axis)
    a = (np.asarray(w) * angle)[:, None]
    v = P - at
    return at + v * cos(a) + np.cross(np.broadcast_to(k, v.shape), v) * sin(a) + k * (v @ k)[:, None] * (1 - cos(a))


# Each takes the vertices (x, y across, z up, metres), the phase 0..1 of its loop and how upset it is (0 or 1).
def sway(P, t, u, reach, spread=1.6):
    """Every stalk on its own beat, nothing at the root."""
    h = ease(0, 1, P[:, 2] / P[:, 2].max()) * reach * (1 + 1.6 * u)
    a, b = TAU * t + spread * P[:, 0], TAU * t + spread * 1.3 * P[:, 1] + 1.1
    return P + np.stack([h * sin(a), .7 * h * cos(b), -.12 * h * (1 + sin(2 * a))], 1)


def breathe(P, t, u, much, lo, hi, rise=0., axis=(0, 0)):
    """In and out about its own middle, and up the length of it when rise says how many waves fit."""
    z, w = P[:, 2], ease(lo, lo + .3 * (hi - lo), P[:, 2]) * (1 - ease(lo + .75 * (hi - lo), hi, P[:, 2]))
    k = 1 + much * (1 + .9 * u) * w * sin(TAU * (t - rise * (z - lo) / (hi - lo)))
    Q = P.copy()
    Q[:, 0], Q[:, 1] = axis[0] + (P[:, 0] - axis[0]) * k, axis[1] + (P[:, 1] - axis[1]) * k
    return Q


def alien_fungus(P, t, u):
    Q = sway(P, t, u, .055, 2.4)
    cap = ease(1.15, 1.5, P[:, 2])
    c = P[P[:, 2] > 1.3].mean(0)                       # the big cap fills and empties
    k = cap * (.05 + .05 * u) * sin(TAU * t + .8)
    Q[:, 0] += (P[:, 0] - c[0]) * k
    Q[:, 1] += (P[:, 1] - c[1]) * k
    return Q


def spore_pod(P, t, u):
    r = np.hypot(P[:, 0], P[:, 1])
    Q = breathe(P, t, u, .055, .3, 1.35)
    # The mouth: shut most of the time, then a gape. Upset, it is a scream.
    gape = (max(0, sin(TAU * t)) ** 3) * (.26 + .16 * u) + .05 * u * sin(TAU * 3 * t)
    head = ease(.95, 1.3, P[:, 2])
    lip = ease(.05, -.2, P[:, 1])                      # towards -y is the way it faces
    Q = turn(Q, head * (1 - lip), np.array([0, .12, 1.0]), (1, 0, 0), -gape)
    Q = turn(Q, head * lip, np.array([0, -.1, 1.0]), (1, 0, 0), gape * .8)
    up = ease(.5, 1.7, P[:, 2]) * (.05 + .06 * u)
    Q[:, 0] += up * sin(TAU * t + 1.7)
    # Its feet feel about, one after another.
    feet = ease(.32, .7, r) * (1 - ease(.3, .5, P[:, 2]))
    a = np.arctan2(P[:, 1], P[:, 0])
    lift = np.maximum(0, sin(TAU * t + 3 * a)) * feet * (.06 + .05 * u)
    Q[:, 2] += lift
    Q[:, 0] -= sin(a) * lift * .9
    Q[:, 1] += cos(a) * lift * .9
    return Q


def slime_blob(P, t, u):
    r, a = np.hypot(P[:, 0], P[:, 1]), np.arctan2(P[:, 1], P[:, 0])
    h = P[:, 2] / P[:, 2].max()
    squash = (.06 + .05 * u) * sin(TAU * t)
    roll = (.035 + .03 * u) * sin(TAU * t * (1 if not u else 2) + 3 * a + 2 * h)
    Q = P.copy()
    k = 1 + (-.5 * squash + roll) * ease(0, .25, h)
    Q[:, 0] *= k
    Q[:, 1] *= k
    Q[:, 2] *= 1 + squash
    # The stalks round the edge look about.
    tip = ease(1.5, 2.1, r)
    Q[:, 0] += -sin(a) * tip * (.10 + .08 * u) * sin(TAU * t + 5 * a)
    Q[:, 1] += cos(a) * tip * (.10 + .08 * u) * sin(TAU * t + 5 * a)
    Q[:, 2] += tip * h * .12 * sin(TAU * t + 2 * a)
    return Q


def polyp_spire(P, t, u):
    top = P[:, 2].max()
    c = P[(P[:, 2] > .5) & (P[:, 2] < 1.2)].mean(0)
    Q = breathe(P, t, u, .10, .3, 1.45, rise=1.4, axis=c)          # swallowing, the wrong way round
    m = P[P[:, 2] > top - .22].mean(0)
    w = ease(top - .32, top - .08, P[:, 2])
    k = 1 + w * (.13 + .10 * u) * sin(TAU * t - TAU * 1.5)
    Q[:, 0], Q[:, 1] = m[0] + (Q[:, 0] - m[0]) * k, m[1] + (Q[:, 1] - m[1]) * k
    Q[:, 2] += w * .035 * sin(TAU * t - TAU * 1.25)
    h = ease(.15, top, P[:, 2]) * (.06 + .09 * u)
    Q[:, 0] += h * sin(TAU * t + .4)
    Q[:, 1] += h * .6 * cos(TAU * t)
    return Q


def angler_plant(P, t, u):
    """The belly breathes; the stalk is a chain, and what hangs off the end of it is for you."""
    Q = breathe(P, t, u, .05, .05, 1.0, axis=(P[P[:, 2] < .6][:, 0].mean(), P[P[:, 2] < .6][:, 1].mean()))
    joints = np.array([[.13, 1.07], [.2, 1.25], [.2, 1.43], [.08, 1.62], [-.1, 1.67], [-.26, 1.61], [-.36, 1.46], [-.39, 1.34]])
    x0 = P[P[:, 2] < .6][:, 0].mean() - .12
    # How far along the stalk a vertex is, in joints, by the nearest stretch of it.
    J = np.stack([joints[:, 0] + x0, joints[:, 1]], 1)
    p = P[:, [0, 2]]
    best, along = np.full(len(P), 9.), np.zeros(len(P))
    for i in range(len(J) - 1):
        d = J[i + 1] - J[i]
        s = np.clip(((p - J[i]) @ d) / (d @ d), 0, 1)
        far = np.linalg.norm(p - (J[i] + s[:, None] * d), axis=1)
        near = far < best
        best[near], along[near] = far[near], i + s[near]
    along[(P[:, 2] < 1.02)] = -1
    y = P[P[:, 2] > 1.1][:, 1].mean()
    for i in range(len(J) - 1, -1, -1):                 # from the lure back, so each joint carries everything after it
        w = ease(i - .5, i + .5, along)
        at = np.array([J[i][0], y, J[i][1]])
        Q = turn(Q, w, at, (0, 1, 0), (.045 + .05 * u) * sin(TAU * (t - .09 * i)))
        Q = turn(Q, w, at, (1, 0, 0), (.05 + .06 * u) * sin(TAU * (t - .11 * i) + 1.3))
    return Q


def fungal_tower(P, t, u):
    Q = sway(P, t, u, .035, .8)
    r, a = np.hypot(P[:, 0], P[:, 1]), np.arctan2(P[:, 1], P[:, 0])
    w = ease(.12, .5, r) * ease(.35, .6, P[:, 2])        # the shelves lift one after another, up the trunk
    Q[:, 2] += w * (.05 + .05 * u) * sin(TAU * t - 3.6 * P[:, 2] + a)
    return Q


def bulbs(P, t, u):
    return sway(P, t, u, .05 * P[:, 2].max(), 3.2 / max(.4, np.ptp(P[:, 0])))


def funnel(P, t, u):
    top = P[:, 2].max()
    Q = sway(P, t, u, .03 * top, 1.2)
    k = 1 + ease(.55 * top, top, P[:, 2]) * (.06 + .05 * u) * sin(TAU * t)
    Q[:, 0] *= k
    Q[:, 1] *= k
    return Q


def pod(P, t, u):
    top = P[:, 2].max()
    Q = breathe(P, t, u, .07, 0, top * 1.05)
    Q[:, 2] *= 1 + .05 * sin(TAU * t + .5)
    return Q


def slow(P, t, u):
    return sway(P, t, u, .018 * P[:, 2].max(), .8 / max(.4, np.ptp(P[:, 0])))


# (The shelf fungus is not here. It holds on to a wall, and the wall is not going anywhere.)
MOVES = {'grow_alien_fungus': alien_fungus, 'grow_spore_pod': spore_pod, 'grow_slime_blob': slime_blob, 'grow_polyp_spire': polyp_spire,
         'grow_fungal_tower': fungal_tower, 'grow_angler_plant': angler_plant, 'cave_fungus_bulbs': bulbs, 'cave_fungus_funnel': funnel,
         'cave_fungus_giant': slow, 'cave_fungus_spire': slow, 'cave_nest_pod': pod}


def main():
    slots = json.load(open(os.path.join(LIB, 'catalog.json'), encoding='utf8'))
    out = [b'STR1', struct.pack('<I', len(MOVES))]
    for name, move in MOVES.items():
        V = np.unique(np.round([[float(x) for x in l.split()[1:4]] for l in open(os.path.join(LIB, name + '.obj')) if l.startswith('v ')], 5), axis=0)
        P = np.stack([V[:, 0], -V[:, 2], V[:, 1]], 1)     # the OBJ has y up
        frames = [move(P, k / n, u) - P for n, u in ((CALM, 0), (UPSET, 1)) for k in range(n)]
        D = np.array(frames)
        still = ease(0, .06, P[:, 2])                      # what touches the ground stays on it
        D *= still[None, :, None]
        D = np.stack([D[..., 0], D[..., 2], -D[..., 1]], -1)
        assert np.isfinite(D).all(), name
        step = float(np.abs(D).max()) / 127
        q = np.round(D / step).astype(np.int8)
        out += [struct.pack('<iIII3f', slots[name]['slot'], len(V), CALM, UPSET, CALM_S, UPSET_S, step), V.astype('<f4').tobytes(), q.tobytes()]
        print('%-20s slot %3d  %4d vertices  furthest %.2f m calm, %.2f m upset' % (name, slots[name]['slot'], len(V), np.linalg.norm(D[:CALM], axis=-1).max(), np.linalg.norm(D[CALM:], axis=-1).max()))
    data = b''.join(out)
    open(os.path.join(LIB, 'growth-stir.bin'), 'wb').write(data)
    print(len(data), 'bytes')


if __name__ == '__main__':
    main()
