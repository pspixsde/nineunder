"""What both creatures are animated with. Joints rest without any turn, so a turn is given in the creature's own axes
(degrees about x, y, z), on top of what its parent does. Weight comes from `lag` and `ring`: loose parts trail behind
what carries them and swing out."""
import numpy as np


def quat(axis, deg):
    a = np.radians(np.asarray(deg, float)) / 2
    axis = np.asarray(axis, float)
    axis = axis / np.linalg.norm(axis)
    return np.concatenate([np.sin(a)[..., None] * axis, np.cos(a)[..., None]], -1)


def times(p, q):
    x, y, z, w = np.moveaxis(np.asarray(p), -1, 0)
    a, b, c, d = np.moveaxis(np.asarray(q), -1, 0)
    return np.stack([w * a + x * d + y * c - z * b, w * b - x * c + y * d + z * a, w * c + x * b - y * a + z * d, w * d - x * a - y * b - z * c], -1)


def between(a, b):
    """The turn that takes direction a to b."""
    a, b = np.asarray(a, float) / np.linalg.norm(a), np.asarray(b, float) / np.linalg.norm(b)
    c = np.cross(a, b)
    if np.linalg.norm(c) < 1e-6:
        return np.array([0, 0, 0, 1.0]) if a @ b > 0 else quat([0, 0, 1] if abs(a[2]) < .9 else [1, 0, 0], np.array(180.0))
    q = np.r_[c, 1 + a @ b]
    return q / np.linalg.norm(q)


def slerp(a, b, t):
    a, b = np.broadcast_arrays(np.asarray(a, float), np.asarray(b, float))
    d = (a * b).sum(-1, keepdims=True)
    b = np.where(d < 0, -b, b)
    d = np.clip(np.abs(d), 0, 1)
    t = np.asarray(t, float)[..., None]
    o = np.arccos(d)
    s = np.sin(o)
    q = np.where(s < 1e-4, a * (1 - t) + b * t, (np.sin((1 - t) * o) * a + np.sin(t * o) * b) / np.maximum(s, 1e-6))
    return q / np.linalg.norm(q, axis=-1, keepdims=True)


class Clip:
    def __init__(self, rig, seconds, fps, loop=False):
        self.rig, self.fps, self.loop = rig, fps, loop
        self.n = int(round(seconds * fps)) + 1
        self.t = np.arange(self.n) / fps
        self.length = seconds
        J = len(rig.NAMES)
        self.q = np.tile([0, 0, 0, 1.0], (self.n, J, 1))
        self.p = np.zeros((self.n, J, 3))
        self.s = np.ones((self.n, J, 3))

    def keys(self, *points):
        """A line through (time, value) that eases in and out of every point."""
        x, y = np.array([p[0] for p in points], float), np.array([p[1] for p in points], float)
        k = np.clip(np.searchsorted(x, self.t, "right") - 1, 0, len(x) - 2)
        f = np.clip((self.t - x[k]) / np.maximum(x[k + 1] - x[k], 1e-9), 0, 1)
        return y[k] + (y[k + 1] - y[k]) * f * f * (3 - 2 * f)

    def snap(self, *points, power=3.0):
        """The same, but it leaves fast and arrives slowly: blows, jaws, anything thrown."""
        x, y = np.array([p[0] for p in points], float), np.array([p[1] for p in points], float)
        k = np.clip(np.searchsorted(x, self.t, "right") - 1, 0, len(x) - 2)
        f = np.clip((self.t - x[k]) / np.maximum(x[k + 1] - x[k], 1e-9), 0, 1)
        return y[k] + (y[k + 1] - y[k]) * (1 - (1 - f) ** power)

    def wave(self, turns, phase=0.0):
        """A sine that closes with the clip: whole turns over its length."""
        return np.sin(2 * np.pi * (turns * self.t / self.length + phase))

    def ring(self, at, hz, damping, size=1.0):
        """What a blow leaves behind: a swing that starts at `at` and dies away."""
        t = np.maximum(self.t - at, 0)
        w = 2 * np.pi * hz
        return size * np.exp(-damping * w * t) * np.sin(w * np.sqrt(max(1 - damping ** 2, .01)) * t) * (self.t >= at)

    def settle(self, at, hz, damping, start, end):
        """From start to end as a loose weight does it: past the goal, back, and at rest."""
        t = np.maximum(self.t - at, 0)
        w = 2 * np.pi * hz
        wd = w * np.sqrt(max(1 - damping ** 2, .01))
        return end + (start - end) * np.exp(-damping * w * t) * (np.cos(wd * t) + damping * w / wd * np.sin(wd * t))

    def lag(self, v, hz, damping=.35, gain=1.0):
        """v as a part feels it that hangs on by a spring. Loops are run in first, so they close."""
        v = np.asarray(v, float)
        rounds = 6 if self.loop else 1
        src = v[:-1] if self.loop else v
        w, dt = 2 * np.pi * hz, 1 / self.fps / 8
        x, u = float(src[0]), 0.0
        out = np.zeros(len(v))
        for r in range(rounds):
            for i in range(len(src)):
                a, b = src[i], src[(i + 1) % len(src)] if self.loop else src[min(i + 1, len(src) - 1)]
                out[i] = x
                for k in range(8):
                    goal = a + (b - a) * k / 8
                    u += (w * w * (goal - x) - 2 * damping * w * u) * dt
                    x += u * dt
        if self.loop:
            out[-1] = out[0]
        return v.mean() + (out - v.mean()) * gain if gain != 1 else out

    def turn(self, joint, x=0.0, y=0.0, z=0.0):
        """Adds a turn: first about z, then x, then y (as a neck does)."""
        i = self.rig.INDEX[joint]
        q = times(quat([0, 1, 0], np.broadcast_to(y, self.n)), times(quat([1, 0, 0], np.broadcast_to(x, self.n)), quat([0, 0, 1], np.broadcast_to(z, self.n))))
        self.q[:, i] = times(self.q[:, i], q)

    def spin(self, joint, q):
        i = self.rig.INDEX[joint]
        self.q[:, i] = times(q, self.q[:, i])

    def move(self, joint, x=0.0, y=0.0, z=0.0):
        i = self.rig.INDEX[joint]
        self.p[:, i] += np.stack([np.broadcast_to(v, self.n) for v in (x, y, z)], 1)

    def grow(self, joint, x=1.0, y=None, z=None):
        i = self.rig.INDEX[joint]
        self.s[:, i] *= np.stack([np.broadcast_to(v, self.n) for v in (x, x if y is None else y, x if z is None else z)], 1)

    def both(self, what, joint, x=0.0, y=0.0, z=0.0):
        """Left as given, right mirrored."""
        f = getattr(self, what)
        f(joint + "_l", x, y, z)
        if what == "turn":
            f(joint + "_r", x, -np.asarray(y, float), -np.asarray(z, float))
        elif what == "move":
            f(joint + "_r", -np.asarray(x, float), y, z)
        else:
            f(joint + "_r", x, y, z)

    def solved(self):
        q = self.q / np.linalg.norm(self.q, axis=-1, keepdims=True)
        for i in range(1, self.n):                                            # no long way round between two frames
            flip = (q[i] * q[i - 1]).sum(-1) < 0
            q[i, flip] *= -1
        if self.loop:
            q[-1] = np.where((q[0] * q[-1]).sum(-1, keepdims=True) < 0, -q[0], q[0])
            self.p[-1], self.s[-1] = self.p[0], self.s[0]
        return q, self.p + self.rig.OFFSET, self.s
