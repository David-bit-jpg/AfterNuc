# The real Mars, cut up so that the game can read any piece of it at any size.
# In:  D:/GameDev/MarsData/dem    Mars_HRSC_MOLA_BlendDEM_Global_200mp_v2.tif  (heights, metres over the areoid; MOLA CC0, HRSC CC BY-SA 3.0 IGO: name and share alike)
#      D:/GameDev/MarsData/color  Mars_Viking_MDIM21_ClrMosaic_global_232m.tif (colour)
# Out: D:/GameDev/MarsData/pyr/h_0..9.bin, c_0..9.bin : blocks of 256 x 256, row by row, each level half the one before; index.json
#      Data/mars_prov.bin (which land block a place belongs to, 8192 x 4096, u16) and Data/mars_prov.json
# Run: /d/SD/venv/Scripts/python.exe -I Tools/mars_data.py h|c|p
import json, os, struct, sys
import numpy as np
D = "D:/GameDev/MarsData"
PYR = "C:/MarsData"      # the blocks are read here and there all the time: they live on the fast disk
ROOT = "D:/GameDev/UE5Game"
B = 256
os.makedirs(PYR + "/pyr", exist_ok=True)


def tiff(p):
    f = open(p, "rb")
    h = f.read(16)
    e = "<" if h[:2] == b"II" else ">"
    v = struct.unpack(e + "H", h[2:4])[0]
    big = v == 43
    off = struct.unpack(e + "Q", h[8:16])[0] if big else struct.unpack(e + "I", h[4:8])[0]
    f.seek(off)
    n = struct.unpack(e + ("Q" if big else "H"), f.read(8 if big else 2))[0]
    T = {}
    size = {1: 1, 2: 1, 3: 2, 4: 4, 5: 8, 11: 4, 12: 8, 16: 8, 17: 8}
    fm = {1: "B", 3: "H", 4: "I", 12: "d", 16: "Q", 17: "q", 11: "f"}
    ents = [f.read(20 if big else 12) for _ in range(n)]
    for x in ents:
        t, ty = struct.unpack(e + "HH", x[:4])
        c = struct.unpack(e + ("Q" if big else "I"), x[4:12] if big else x[4:8])[0]
        raw = x[12:] if big else x[8:]
        if size.get(ty, 1) * c > len(raw):
            f.seek(struct.unpack(e + ("Q" if big else "I"), raw)[0]); raw = f.read(size.get(ty, 1) * c)
        T[t] = [raw[:c]] if ty not in fm else struct.unpack(e + "%d%s" % (c, fm[ty]), raw[:size[ty] * c])
    f.close()
    return e, T


class Apart:
    """Three whole pictures one after the other; read in long runs, for a slow disk."""
    def __init__(s, p, dt, off, ch, H, W):
        s.f, s.dt, s.off, s.ch, s.shape = open(p, "rb", buffering=0), dt, off, ch, (H, W, ch)

    def __getitem__(s, k):
        H, W, ch = s.shape
        out = np.empty((k.stop - k.start, W, ch), s.dt)
        for c in range(ch):
            s.f.seek(s.off + (c * H + k.start) * W * s.dt.itemsize)
            out[..., c] = np.frombuffer(s.f.read((k.stop - k.start) * W * s.dt.itemsize), s.dt).reshape(-1, W)
        return out


def source(p, ch):
    e, T = tiff(p)
    W, H = T[256][0], T[257][0]
    assert T.get(259, (1,))[0] == 1, ("compressed", T.get(259))
    print(p, W, H, "bits", T[258], "fmt", T.get(339), "rows per strip", T.get(278), "tile", T.get(322), "nodata", T.get(42113), "strips", len(T.get(273, ())))
    assert 322 not in T, "tiled"
    apart = ch > 1 and T.get(284, (1,))[0] == 2        # the three colours one after the other, each a whole picture
    bp = T[258][0] // 8 * (1 if apart else ch)
    rps = T.get(278, (H,))[0]
    so = np.array(T[273], np.int64)
    want = so[0] + np.arange(len(so)) * rps * W * bp
    assert (so == want).all(), "strips are not in one piece"
    dt = np.dtype(e + {1: "u1", 2: "i2"}[T[258][0] // 8])
    if apart:
        return Apart(p, dt, int(so[0]), ch, H, W)
    return np.memmap(p, dt, "r", int(so[0]), (H, W, ch) if ch > 1 else (H, W))


def pyramid(src, name, ch, dt, bad=None):
    H, W = src.shape[:2]
    L, info = 0, []
    cur = src
    while True:
        bw, bh = -(-W // B), -(-H // B)
        path = "%s/pyr/%s_%d.bin" % (PYR, name, L)
        out = np.memmap(path, dt, "w+", shape=(bh * bw, B, B) + ((ch,) if ch > 1 else ()))
        nh, nw = -(-H // 2), -(-W // 2)
        tmp = "%s/pyr/tmp_%s_%d.bin" % (PYR, name, L + 1)
        nxt = np.memmap(tmp, dt, "w+", shape=(nh, nw) + ((ch,) if ch > 1 else ()))
        for by in range(bh):
            a = np.asarray(cur[by * B:min(H, (by + 1) * B)]).astype(dt)
            if bad is not None and (a == bad).any():
                a = np.where(a == bad, np.median(a[a != bad]) if (a != bad).any() else 0, a).astype(dt)
            pad = [(0, B - a.shape[0]), (0, bw * B - W)] + ([(0, 0)] if ch > 1 else [])
            p = np.pad(a, pad, mode="edge")
            p = p.reshape((B, bw, B) + ((ch,) if ch > 1 else ()))
            out[by * bw:(by + 1) * bw] = np.moveaxis(p, 1, 0)
            q = np.pad(a, [(0, a.shape[0] % 2), (0, W % 2)] + ([(0, 0)] if ch > 1 else []), mode="edge").astype(np.int32)
            m = (q[0::2, 0::2] + q[1::2, 0::2] + q[0::2, 1::2] + q[1::2, 1::2] + 2) >> 2
            nxt[by * B // 2:by * B // 2 + m.shape[0]] = m.astype(dt)
        out.flush(); nxt.flush(); del out
        info.append([W, H, bw, bh])
        print(name, L, W, H, flush=True)
        if L and os.path.exists("%s/pyr/tmp_%s_%d.bin" % (PYR, name, L)):
            del cur
            os.remove("%s/pyr/tmp_%s_%d.bin" % (PYR, name, L))
        cur, W, H, L = nxt, nw, nh, L + 1
        if W <= 256:
            del cur, nxt
            os.remove(tmp)
            break
    json.dump(info, open("%s/pyr/%s.json" % (PYR, name), "w"))


def provinces():
    """Land blocks: every city and every big named feature has its country; borders wander as real ones do."""
    from scipy.spatial import cKDTree
    sys.path.insert(0, ROOT + "/design/gdd")
    P = json.load(open(ROOT + "/design/gdd/planet.json", encoding="utf-8"))
    GZ = {g[0]: g for g in json.load(open(ROOT + "/design/gdd/gazetteer.json", encoding="utf-8"))}
    S = [dict(name=c["name"], real=c["real"], lat=c["lat"], lon=c["lon"], city=c["id"], own=c["own"], type="") for c in P["cities"]]
    K = dict(AA="坑", VA="干河", MO="山", FO="裂沟", MN="桌山", DO="穹丘", PM="高原", CH="乱山", PE="缺口坑", TH="尖山", CB="坑群", RU="崖", CM="峡谷", CO="丘群", CA="坑链", SU="槽", SC="崖坡", TA="大地", PL="平原", LA="熔岩管", UN="沙丘海", LB="迷宫", PA="舌地", SE="蛇沟", FL="流", VS="荒原", LN="舌地", MA="斑")
    V = lambda la, lo: np.stack([np.cos(np.radians(la)) * np.cos(np.radians(lo)), np.cos(np.radians(la)) * np.sin(np.radians(lo)), np.sin(np.radians(la))], -1)
    for n in P["towns"]:
        g = GZ[n]
        v = V(g[1], g[2])
        if min(np.linalg.norm(v - V(s["lat"], s["lon"])) for s in S) * 3389.5 < 150:
            continue
        S.append(dict(name=n, real=n, lat=g[1], lon=g[2], city=-1, own="", type=K.get(g[4], "")))
    X = V(np.array([s["lat"] for s in S]), np.array([s["lon"] for s in S]))
    nc = len(P["cities"])
    for s, x in zip(S[nc:], X[nc:]):                    # a land block answers to the nearest city
        s["own"] = S[int(np.argmax(X[:nc] @ x))]["own"]; s["to"] = S[int(np.argmax(X[:nc] @ x))]["name"]
    H, W = 4096, 8192
    T3 = np.random.default_rng(5).random((64, 64, 64)).astype(np.float32)

    def n3(p):
        i = np.floor(p).astype(np.int32); f = p - i; f = f * f * (3 - 2 * f); r = 0
        for a in (0, 1):
            for b in (0, 1):
                for c in (0, 1):
                    r = r + T3[(i[..., 0] + a) & 63, (i[..., 1] + b) & 63, (i[..., 2] + c) & 63] * (f[..., 0] if a else 1 - f[..., 0]) * (f[..., 1] if b else 1 - f[..., 1]) * (f[..., 2] if c else 1 - f[..., 2])
        return r * 2 - 1
    tree = cKDTree(X)
    out = np.zeros((H, W), np.uint16)
    lo = (np.arange(W) + 0.5) / W * 360 - 180
    for y in range(0, H, 128):
        la = 90 - (np.arange(y, min(H, y + 128)) + 0.5) / H * 180
        LA, LO = np.meshgrid(la, lo, indexing="ij")
        v = V(LA, LO).astype(np.float32)
        w = v.copy()
        for fr, am in ((14, 0.020), (34, 0.010), (90, 0.0042), (230, 0.0016)):
            w += am * np.stack([n3(v * fr + 3.1), n3(v * fr + 17.7), n3(v * fr + 41.3)], -1)
        w /= np.linalg.norm(w, axis=-1, keepdims=True)
        out[y:y + 128] = tree.query(w.reshape(-1, 3), workers=8)[1].reshape(LA.shape)
    out.tofile(ROOT + "/Data/mars_prov_id.bin")
    flows = [[f["a"], f["b"]] for f in P["flows"]]
    json.dump(dict(prov=S, big=P["big"], gangs=P["gangs"], cities=P["cities"], flows=P["flows"], roads=P["roads"]), open(ROOT + "/Data/mars_prov.json", "w", encoding="utf-8"), ensure_ascii=False)
    print("provinces", len(S), "largest share", np.bincount(out.ravel()).max() / out.size)


def edges():
    """Into one picture: which block (two bytes), how far to its border, how far to the border of whoever owns it (steps of the map, 0..255)."""
    from scipy import ndimage as nd
    H, W, M = 4096, 8192, 300
    q = np.fromfile(ROOT + "/Data/mars_prov_id.bin", np.uint16).reshape(H, W)
    P = json.load(open(ROOT + "/Data/mars_prov.json", encoding="utf-8"))
    names = {b[0]: i for i, b in enumerate(P["big"])}
    own = np.array([names[p["own"]] for p in P["prov"]], np.uint16)[q]

    def dist(a):
        a = np.concatenate([a[:, -M:], a, a[:, :M]], 1)
        e = np.zeros(a.shape, bool)
        d = a[:, 1:] != a[:, :-1]; e[:, 1:] |= d; e[:, :-1] |= d
        d = a[1:] != a[:-1]; e[1:] |= d; e[:-1] |= d
        c = np.maximum(np.cos((0.5 - (np.arange(H) + 0.5) / H) * np.pi), 0.08)
        out = nd.distance_transform_edt(~e, sampling=(1.0, 0.62))
        return np.clip(out[:, M:-M], 0, 255).astype(np.uint8)
    im = np.stack([dist(q), (q >> 8).astype(np.uint8), (q & 255).astype(np.uint8), dist(own)], -1)
    im.tofile(ROOT + "/Data/mars_prov.bin")
    print("edges ok", im.shape)


if __name__ == "__main__":
    k = sys.argv[1]
    if k == "h":
        pyramid(source(D + "/dem/Mars_HRSC_MOLA_BlendDEM_Global_200mp_v2.tif", 1), "h", 1, np.int16, -32768)
    elif k == "c":
        pyramid(source(D + "/color/Mars_Viking_MDIM21_ClrMosaic_global_232m.tif", 3), "c", 3, np.uint8)
    else:
        if k == "p":
            provinces()
        edges()
