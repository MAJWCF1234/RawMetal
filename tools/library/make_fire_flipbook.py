"""Burns a small fire in a box and films it: src/assets/effects/fire.png, the flipbook every flame in the game is cut from.

A plain 2D smoke solver (Stam's, with vorticity put back in because the solver eats it). What is kept is heat, in grey:
the engine colours it (Particles.cpp, makeGlow). 8 x 4 frames of 96 x 128, and the last runs into the first.

    python tools/library/make_fire_flipbook.py [out.png]
"""
import sys
import numpy as np
from PIL import Image

W, H, COLS, ROWS, FRAMES, FADE = 96, 128, 8, 4, 32, 12
S = 2                       # solved at half the size of a cell and blown up: the big shapes are the fire, noise is the rest
w, h = W // S * 2, H // S * 2
rng = np.random.default_rng(11)
Y, X = np.mgrid[0:h, 0:w].astype(np.float32)


def sample(f, y, x):
    x = np.clip(x, 0, w - 1.001); y = np.clip(y, 0, h - 1.001)
    i, j = y.astype(int), x.astype(int); a, b = y - i, x - j
    return (f[i, j] * (1 - b) + f[i, j + 1] * b) * (1 - a) + (f[i + 1, j] * (1 - b) + f[i + 1, j + 1] * b) * a


def step(u, v, t, fuel, dt=1.0):
    # y runs up from the bed.
    bx, by = X - dt * u, Y - dt * v
    u, v, t, fuel = (sample(f, by, bx) for f in (u, v, t, fuel))
    v += dt * .17 * t
    curl = np.gradient(v, axis=1) - np.gradient(u, axis=0)
    gy, gx = np.gradient(np.abs(curl)); n = np.hypot(gx, gy) + 1e-4
    u += .30 * dt * gy / n * curl; v -= .30 * dt * gx / n * curl
    u *= .992; v *= .992
    div = np.gradient(u, axis=1) + np.gradient(v, axis=0)
    p = np.zeros_like(u)
    for _ in range(36):
        q = np.pad(p, 1, mode="edge"); q[-1] = 0
        p = (q[1:-1, :-2] + q[1:-1, 2:] + q[:-2, 1:-1] + q[2:, 1:-1] - div) * .25
    u -= np.gradient(p, axis=1); v -= np.gradient(p, axis=0); v[0] = np.maximum(v[0], 0)
    burn = np.minimum(fuel, .055 * dt); fuel = fuel - burn
    t = np.clip(t + burn * 1.5, 0, 1.35) * .985 - .012 * (fuel < .02)
    return u, v, np.maximum(t, 0), fuel


u = np.zeros((h, w), np.float32); v = u.copy(); t = u.copy(); fuel = u.copy()
jets = [(rng.uniform(.27, .73), rng.uniform(.04, .08), rng.uniform(.03, .10), rng.uniform(0, 6.28)) for _ in range(7)]
shots = []
for k in range(150 + (FRAMES + FADE) * 3):
    bed = np.zeros(w, np.float32); xs = np.arange(w) / w
    for at, wide, rate, phase in jets:
        bed += np.exp(-((xs - at - .03 * np.sin(k * rate * .6 + phase)) / wide) ** 2) * (.55 + .45 * np.sin(k * rate + phase))
    bed *= np.clip((.36 - np.abs(xs - .5)) * 9, 0, 1)
    for row in range(3, 9): fuel[row] = np.maximum(fuel[row], np.clip(bed, 0, 1) * .9)
    u[3:9] += rng.normal(0, .10, (6, w)); v[3:9] = np.maximum(v[3:9], bed * .5)
    u, v, t, fuel = step(u, v, t, fuel)
    if k >= 150 and k % 3 == 0: shots.append(t.copy())
film = np.array(shots[:FRAMES + FADE])
for k in range(FADE):
    a = (k + .5) / FADE; film[k] = film[k] * a + film[FRAMES + k] * (1 - a)
film = film[:FRAMES]

sheet = np.zeros((ROWS * H, COLS * W), np.uint8)
edge = np.clip((.5 - np.abs((np.arange(W) + .5) / W - .5)) * 12, 0, 1)[None, :] * np.clip((1 - (np.arange(H) + .5) / H) * 7, 0, 1)[:, None] \
    * np.clip((np.arange(H) + .5) / H * 16, 0, 1)[:, None]
for k, f in enumerate(film):
    im = np.asarray(Image.fromarray(f).resize((W, H), Image.BICUBIC))
    im = np.clip((im - .10) / 1.22, 0, 1) * edge
    r, c = divmod(k, COLS)
    sheet[r * H:(r + 1) * H, c * W:(c + 1) * W] = (np.clip(im, 0, 1) * 255).astype(np.uint8)[::-1]
out = sys.argv[1] if len(sys.argv) > 1 else "src/assets/effects/fire.png"
Image.fromarray(sheet // 4 * 4).save(out, optimize=True)
print(out, sheet.shape, "mean", sheet.mean().round(1), "max", sheet.max())
