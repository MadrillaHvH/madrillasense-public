"""64 vs 256 spread seeds in the hitchance check. Numbers for docs/hitchance_seeds_math.md.

    python tools/hitchance_seeds_sim.py [situations]      (numpy only, fixed RNG seed, about a minute)

Real inputs: vstdlib's RandomSeed / RandomFloat (port, compared with the game's dll on all 256 seeds: max diff 5.3e-7),
skeet's seed order byte_4346FC50 (docs/skeet_spread_re.md), the spread formula of BuildSpreadSeeds, weapon values from
items_game.txt, hitbox capsules of tm_phoenix.mdl in its bind pose (lateral, up, depth).
ponytail: hitboxes are projected flat at the target's distance and nothing blocks the bullet. No walls, no damage test,
no arms in front. Enough to compare two samplings of the same rays, not a model of the game's trace.
"""
import math
import sys
import numpy as np

ORDER = np.array([int(x) for x in """
2,3,4,10,13,15,27,29,37,38,41,46,47,49,50,52,56,57,58,62,66,68,70,72,76,83,87,97,108,109,110,111,
113,121,122,125,135,1,5,6,8,17,25,26,28,31,32,36,39,44,51,61,67,71,74,77,78,79,80,81,84,89,90,91,
92,96,98,101,102,104,107,114,115,119,9,11,16,19,20,22,30,48,54,59,60,65,69,73,75,82,85,86,88,94,
99,103,105,112,116,117,118,124,0,7,12,14,18,21,23,24,33,34,35,40,42,43,45,53,55,63,64,93,95,100,
106,120,133,137""".replace("\n", "").split(",")])
SUB64, SUB32 = ORDER[::2], ORDER[::4]          # the entries rage_final_hitchance reads at stride 2 / 4

# name: (spread, stopped inaccuracy) as tangents: items_game value * 0.001
WEAPONS = {"SSG 08 scoped": (0.00023, 0.0030), "AWP scoped": (0.0002, 0.0020), "Deagle": (0.0020, 0.0042)}
# capsule (a, b, radius)
HEAD = [((.10, 70.38, -.16), (.20, 73.58, -1.36), 4.3)]
BODY = [((-3.2, 40.12, -1.75), (3.2, 40.12, -1.75), 6.0), ((3.1, 45.06, -1.81), (-3.1, 45.06, -1.81), 6.0),
        ((-2.4, 51.6, -1.5), (2.4, 51.6, -1.9), 6.5), ((-4.1, 57.29, -3.04), (4.1, 57.29, -3.04), 6.2),
        ((-6.0, 61.31, -3.92), (6.0, 61.31, -3.92), 5.0)]
BODY_AIM = (0.0, 51.6, -1.7)


class Ran1:
    """vstdlib CUniformRandomStream"""
    def __init__(self, seed):
        self.idum, self.iy, self.iv = -abs(seed), 0, [0] * 32

    def _step(self):
        k = self.idum // 127773
        self.idum = 16807 * (self.idum - k * 127773) - 2836 * k
        if self.idum < 0:
            self.idum += 2147483647

    def _int(self):
        if self.idum <= 0 or not self.iy:
            self.idum = max(1, -self.idum)
            for j in range(39, -1, -1):
                self._step()
                if j < 32:
                    self.iv[j] = self.idum
            self.iy = self.iv[0]
        self._step()
        j = self.iy // (1 + 2147483646 // 32)
        self.iy, self.iv[j] = self.iv[j], self.idum
        return self.iy

    def f(self, lo, hi):
        return min(self._int() / 2147483647, 1 - 1.2e-7) * (hi - lo) + lo


def draws():
    out = []
    for seed in range(256):
        r = Ran1(seed + 1)
        r0, t0, t1, r1 = r.f(0, 1), r.f(0, 2 * math.pi), r.f(0, 2 * math.pi), r.f(0, 1)  # table B order
        out.append((r0 * math.cos(t0), r0 * math.sin(t0), r1 * math.cos(t1), r1 * math.sin(t1)))
    return np.array(out)


D = draws()
rng = np.random.default_rng(1337)


def hits(spread, inacc, dist, yaw, caps, aim):
    """(N, 256) bool: does each game seed's bullet hit. Every argument is (N,), aim (N, 2) = lateral / up."""
    c = lambda a: np.asarray(a, float)[:, None]
    x = (c(np.minimum(inacc, 1)) * D[:, 0] + c(spread) * D[:, 2]) * c(dist) + aim[:, :1]
    y = (c(np.minimum(inacc, 1)) * D[:, 1] + c(spread) * D[:, 3]) * c(dist) + aim[:, 1:]
    out = np.zeros(x.shape, bool)
    for a, b, r in caps:
        ax, ay = c(a[0] * np.cos(yaw) + a[2] * np.sin(yaw)), a[1]
        bx, by = c(b[0] * np.cos(yaw) + b[2] * np.sin(yaw)), b[1]
        ux, uy = bx - ax, by - ay
        t = np.clip(((x - ax) * ux + (y - ay) * uy) / np.maximum(ux * ux + uy * uy, 1e-9), 0, 1)
        out |= (x - ax - t * ux) ** 2 + (y - ay - t * uy) ** 2 <= r * r
    return out


def center(caps, yaw):
    p = BODY_AIM if caps is BODY else [(u + v) / 2 for u, v in zip(*caps[0][:2])]
    return np.stack([p[0] * np.cos(yaw) + p[2] * np.sin(yaw), np.full(len(yaw), p[1])], 1)


def situations(n):
    """n mixed situations: 3 guns, head / body, 200-2500 u, gun stopped up to 12x its stopped inaccuracy, any yaw,
    aim point up to 60% of the radius off centre (multipoint)."""
    w = np.array(list(WEAPONS.values()))[rng.integers(0, 3, n)]
    dist = np.exp(rng.uniform(math.log(200), math.log(2500), n))
    inacc = w[:, 1] * np.exp(rng.uniform(0, math.log(12), n))
    yaw, ang, off = rng.uniform(0, 2 * math.pi, n), rng.uniform(0, 2 * math.pi, n), 0.6 * np.sqrt(rng.uniform(0, 1, n))
    H = np.zeros((n, 256), bool)
    body = rng.random(n) < 0.5
    for caps, m in ((HEAD, ~body), (BODY, body)):
        aim = center(caps, yaw[m]) + (caps[0][2] * off[m])[:, None] * np.stack([np.cos(ang[m]), np.sin(ang[m])], 1)
        H[m] = hits(w[m, 0], inacc[m], dist[m], yaw[m], caps, aim)
    return H


def se(p, n, fpc=True):
    return np.sqrt(p * (1 - p) / n * ((256 - n) / 255 if fpc else 1))


def hyper_ge(K, n, need):
    """P(at least `need` hits among n of 256 seeds, K of which hit)"""
    return sum(math.comb(K, h) * math.comb(256 - K, n - h) for h in range(need, min(K, n) + 1)) / math.comb(256, n)


def need(T, n):
    return math.ceil(T * n - 1e-9)


def head(title):
    print(f"\n### {title}\n")


def main(N):
    # self checks: RNG against three values read from the game's vstdlib.dll, subset facts, the variance formula
    r = Ran1(1)
    got = [r.f(0, 1), r.f(0, 2 * math.pi), r.f(0, 2 * math.pi), r.f(0, 1)]
    assert np.allclose(got, [0.415999353, 0.57783246, 4.75266743, 0.5297002], atol=2e-6)
    assert len(set(ORDER)) == 128 and len(set(SUB64)) == 64 and set(SUB32) < set(SUB64) and ORDER.max() < 256
    assert len(np.unique(D.round(9), axis=0)) == 256  # 256 different bullets
    var = sum(math.comb(180, h) * math.comb(76, 64 - h) * (h / 64 - 180 / 256) ** 2 for h in range(65)) / math.comb(256, 64)
    assert math.isclose(math.sqrt(var), se(180 / 256, 64), rel_tol=1e-9)

    head("1. One situation each: gun stopped or slowing, centre aim, target facing us")
    print("| gun | inaccuracy | target | distance | exact (256) | 64 seeds | error (points) | formula SE | RMS error over all yaws |\n|---|---|---|---|---|---|---|---|---|")
    for name, (spread, base) in WEAPONS.items():
        for mult, what in ((1, "stopped"), (4, "4x stopped")):
            for tname, caps in (("head", HEAD), ("body", BODY)):
                for dist in (500, 1000, 2000):
                    yaw = np.linspace(0, 2 * math.pi, 361)[:-1]
                    o = np.ones(len(yaw))
                    H = hits(o * spread, o * base * mult, o * dist, yaw, caps, center(caps, yaw))
                    p, q = H.mean(1), H[:, SUB64].mean(1)
                    if p[0] == 1:
                        print(f"| {name} | {what} | {tname} | {dist} | 100 | {q[0]*100:.1f} | {(q[0]-p[0])*100:+.1f} | 0 | {np.sqrt(((q-p)**2).mean())*100:.1f} |")
                        continue
                    print(f"| {name} | {what} | {tname} | {dist} | {p[0]*100:.1f} | {q[0]*100:.1f} | {(q[0]-p[0])*100:+.1f} | {se(p[0],64)*100:.1f} | {np.sqrt(((q-p)**2).mean())*100:.1f} |")

    H = np.concatenate([situations(min(20000, N - i)) for i in range(0, N, 20000)])
    p, q, q32, q128 = H.mean(1), H[:, SUB64].mean(1), H[:, SUB32].mean(1), H[:, ORDER].mean(1)
    rnd = rng.hypergeometric(H.sum(1), 256 - H.sum(1), 64) / 64  # control: a fresh random 64 of the 256 every time
    r0 = np.hypot(D[:, 0], D[:, 1])
    head("0. Where the bullets of each seed set land (r0: 0 = on the aim line, 1 = edge of the inaccuracy circle)")
    print("| seeds | mean r0 | r0 <= 0.1 | 0.25 | 0.5 | 0.75 | 0.9 |\n|---|---|---|---|---|---|---|")
    for nm, S in (("all 256", np.arange(256)), ("skeet's 128", ORDER), ("skeet's 64", SUB64), ("skeet's 32", SUB32)):
        print(f"| {nm} | {r0[S].mean():.3f} | " + " | ".join(f"{(r0[S] <= x).mean()*100:.0f}%" for x in (.1, .25, .5, .75, .9)) + " |")
    head(f"2. {N} mixed situations: error of skeet's fixed subset against the formula")
    print(f"exact hitchance is 0 or 100%: {((p==0)|(p==1)).mean()*100:.1f}% of situations; 64 seeds exactly right: {(q==p).mean()*100:.1f}%\n")
    print("| exact p | share | mean error 64 | RMS error 64 | formula SE 64 | worst 64 | RMS 128 | formula 128 | RMS 32 | formula 32 |\n|---|---|---|---|---|---|---|---|---|---|")
    for lo in np.arange(0.1, 1.0, 0.1):
        m = (p >= lo) & (p < lo + 0.1)
        e = lambda v: math.sqrt(((v[m] - p[m]) ** 2).mean()) * 100
        f = lambda n: math.sqrt((se(p[m], n) ** 2).mean()) * 100
        print(f"| {lo*100:.0f}-{lo*100+10:.0f}% | {m.mean()*100:.1f}% | {(q-p)[m].mean()*100:+.1f} | {e(q):.1f} | {f(64):.1f} | {np.abs(q-p)[m].max()*100:.1f} | {e(q128):.1f} | {f(128):.1f} | {e(q32):.1f} | {f(32):.1f} |")

    head("3. Wrong decisions, formula: subset of n drawn at random from the 256 (hypergeometric)")
    print("| setting | true p = setting -10 | -5 | -2 | +2 | +5 | +10 |\n|---|---|---|---|---|---|---|")
    for T in (0.5, 0.6, 0.7, 0.8, 0.9):
        row = []
        for d in (-0.10, -0.05, -0.02, 0.02, 0.05, 0.10):
            K = round((T + d) * 256)
            if K >= 256:
                row.append("0%")
                continue
            P = hyper_ge(K, 64, need(T, 64))
            row.append(f"fires {P*100:.0f}%" if K < need(T, 256) else f"holds {(1-P)*100:.0f}%")
        print(f"| {T*100:.0f}% | " + " | ".join(row) + " |")

    head("4. Both gates on the same situations, then one real bullet each (uniform seed)")
    seed = rng.integers(0, 256, N)
    hit = H[np.arange(N), seed]
    print("| setting | gate | shots | average true p of the shots | simulated hit rate | shots below the setting | good shots held | true p of the held ones | hits per 1000 situations | 64 gate matched to 256's shot count: hit rate 256 / 64 |\n|---|---|---|---|---|---|---|---|---|---|")
    for T in (0.5, 0.6, 0.7, 0.8, 0.9):
        A = p >= T
        for nm, v in (("256", p), ("skeet's 64", q), ("64, fresh random", rnd)):
            F = v >= T
            extra = "-"
            if nm != "256":  # same number of shots: the best shots by q (ties split evenly) against the best by p
                k = A.sum()
                o = np.lexsort((rng.random(N), -v))[:k]
                extra = f"{p[A].mean()*100:.2f} / {p[o].mean()*100:.2f}"
            print(f"| {T*100:.0f}% | {nm} | {F.sum()} | {p[F].mean()*100:.2f}% | {hit[F].mean()*100:.2f}% | {(F&~A).sum()/F.sum()*100:.2f}% | {(A&~F).sum()/A.sum()*100:.2f}% | {p[A&~F].mean()*100 if (A&~F).any() else 0:.1f}% | {p[F].sum()/N*1000:.0f} | {extra} |")
    print("\nOnly situations with exact p between 40 and 95% (where the check has something to decide):\n")
    print("| setting | hit rate of shots, 256 | 64 | shots below the setting, 64 | true p of those | good shots held, 64 |\n|---|---|---|---|---|---|")
    mid = (p > 0.4) & (p < 0.95)
    for T in (0.5, 0.6, 0.7, 0.8, 0.9):
        A, F = mid & (p >= T), mid & (q >= T)
        bad = F & ~A
        print(f"| {T*100:.0f}% | {p[A].mean()*100:.1f}% | {p[F].mean()*100:.1f}% | {bad.sum()/F.sum()*100:.1f}% | {p[bad].mean()*100:.1f}% | {(A&~F).sum()/A.sum()*100:.1f}% |")

    head("5. Re-check every tick until it passes, and best of several points")
    print("SSG scoped, head, target turning at random each tick, aim point redrawn within 60% of the radius.")
    print("16 ticks; inaccuracy and distance fixed per attempt.\n")
    M, K = 4000, 16
    dist = np.repeat(np.exp(rng.uniform(math.log(400), math.log(2000), M)), K)
    inacc = np.repeat(0.003 * np.exp(rng.uniform(0, math.log(12), M)), K)
    yaw, ang, off = rng.uniform(0, 2 * math.pi, M * K), rng.uniform(0, 2 * math.pi, M * K), 0.6 * np.sqrt(rng.random(M * K))
    aim = center(HEAD, yaw) + (4.3 * off)[:, None] * np.stack([np.cos(ang), np.sin(ang)], 1)
    R = hits(np.full(M * K, 0.00023), inacc, dist, yaw, HEAD, aim)
    P, Q = R.mean(1).reshape(M, K), R[:, SUB64].mean(1).reshape(M, K)
    G = rng.hypergeometric(R.sum(1), 256 - R.sum(1), 64).reshape(M, K) / 64
    print("Attempts whose true p stays below the setting on all 16 ticks (best tick within 10 points of it): fires anyway?\n")
    print("| setting | attempts | skeet's 64 fires within 1 / 4 / 16 ticks | fresh random 64, within 1 / 4 / 16 ticks | true p of the random-64 shots | what it reported |\n|---|---|---|---|---|---|")
    for T in (0.5, 0.6, 0.7, 0.8):
        m = (P.max(1) < T) & (P.max(1) >= T - 0.10)
        w = lambda v: " / ".join(f"{(v[m][:, :k] >= T).any(1).mean()*100:.0f}%" for k in (1, 4, 16))
        F = G[m] >= T
        i, f = F.any(1), F.argmax(1)
        print(f"| {T*100:.0f}% | {m.sum()} | {w(Q)} | {w(G)} | {P[m][i, f[i]].mean()*100:.1f}% | {G[m][i, f[i]].mean()*100:.1f}% |")
    print("\nStopping: SSG scoped, head, inaccuracy falls from 12x to 1x its stopped value over 32 ticks, yaw and aim point fixed.")
    print("First tick each gate allows the shot:\n")
    print("| setting | attempts that start below and reach it | skeet's 64 later | same tick | earlier | mean delay | more than 3 ticks late | never in 32 ticks |\n|---|---|---|---|---|---|---|---|")
    K2, M2 = 32, 4000
    keep = lambda v: np.repeat(v[::K][:M2], K2, 0)
    S = hits(np.full(M2 * K2, 0.00023), np.tile(0.003 * 12 ** np.linspace(1, 0, K2), M2), keep(dist), keep(yaw), HEAD, keep(aim))
    PS, QS = S.mean(1).reshape(M2, K2), S[:, SUB64].mean(1).reshape(M2, K2)
    for T in (0.5, 0.6, 0.7, 0.8, 0.9):
        a, b = PS >= T, QS >= T
        m = a.any(1) & ~a[:, 0]
        never = ~b[m].any(1)
        d = (b[m].argmax(1) - a[m].argmax(1))[~never]
        print(f"| {T*100:.0f}% | {m.sum()} | {(d>0).mean()*100:.0f}% | {(d==0).mean()*100:.0f}% | {(d<0).mean()*100:.0f}% | {d.mean():+.2f} ticks | {(d>3).mean()*100:.1f}% | {never.mean()*100:.1f}% |")
    print("\nBest of M points by each count (a point whose count is highest is also the luckiest):\n")
    print("| points compared | reported by 32 | its true p | reported by skeet's 64 | its true p | reported by a fresh random 64 | its true p | 256: reported = true |\n|---|---|---|---|---|---|---|---|")
    sel = (P.mean(1) > 0.4) & (P.mean(1) < 0.9)
    Q32 = R[:, SUB32].mean(1).reshape(M, K)
    for k in (1, 4, 16):
        o = []
        for v in (Q32, Q, G, P):
            b = v[sel, :k].argmax(1)
            o += [v[sel][np.arange(sel.sum()), b].mean() * 100, P[sel][np.arange(sel.sum()), b].mean() * 100]
        print(f"| {k} | {o[0]:.1f}% | {o[1]:.1f}% | {o[2]:.1f}% | {o[3]:.1f}% | {o[4]:.1f}% | {o[5]:.1f}% | {o[7]:.1f}% |")

    head("6. Cost: rays traced per check, and cheaper rules")
    print("Counted on situations with p > 0. Wrong = decision differs from all 256 seeds.\n")
    print("| setting | rule | rays (mean) | wrong, all | wrong, 40-95% only |\n|---|---|---|---|---|")
    live = p > 0
    L, pl, ml = H[live], p[live], mid[live]
    C = np.cumsum(L, 1)
    CR = np.cumsum(L[:, np.concatenate([SUB64, np.setdiff1d(np.arange(256), SUB64)])], 1)  # skeet's 64 first, then the rest
    for T in (0.5, 0.7, 0.9):
        want, nd = pl >= T, need(T, 256)

        def row(name, dec, rays):
            print(f"| {T*100:.0f}% | {name} | {np.mean(rays):.0f} | {(dec!=want).mean()*100:.2f}% | {(dec!=want)[ml].mean()*100:.1f}% |")
        row("64 fixed", CR[:, 63] >= need(T, 64), 64)
        row("128 fixed (skeet's whole list)", L[:, ORDER].sum(1) >= need(T, 128), 128)
        for batch in (64, 32, 1):
            n = np.arange(batch, 257, batch)
            c = C[:, n - 1]
            done = (c >= nd) | (c + 256 - n < nd)
            row(f"256, exact early exit every {batch}" + (" (code before 2026-12-02)" if batch == 64 else ""), c[np.arange(len(c)), done.argmax(1)] >= nd, n[done.argmax(1)])
            assert ((c[np.arange(len(c)), done.argmax(1)] >= nd) == want).all()
        q0 = CR[:, 63] / 64
        for z in (2, 3):
            w = z * se(T, 64)
            sure = np.abs(q0 - T) > w
            row(f"64 first, all 256 only when within {w*100:.0f} points", np.where(sure, q0 >= T, want), np.where(sure, 64, 256))
    head("7. Shots needed to see the difference in a hit log")
    T = 0.6
    a, b = p[p >= T].mean(), p[q >= T].mean()
    v = a * (1 - a) + b * (1 - b)
    print(f"setting 60%: {a*100:.2f}% vs {b*100:.2f}%: about {(1.96+0.84)**2*v/(a-b)**2:.0f} shots per mode for 80% power")


if __name__ == "__main__":
    main(int(sys.argv[1]) if len(sys.argv) > 1 else 200000)
