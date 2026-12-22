"""
AS.AUDIO Same Diff — analysis engine
Measures a reference mix against one or two masters.

Loudness follows ITU-R BS.1770-4 / EBU R128 (K-weighting coefficients as in libebur128),
LRA per EBU Tech 3342, true peak via 4x polyphase oversampling.
"""

import os
import shutil
import subprocess
import tempfile

import numpy as np
import soundfile as sf
from scipy import signal

THIRD_OCT = [25, 31.5, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800,
             1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000, 20000]

BANDS = [("Sub", 20, 60), ("Low", 60, 200), ("Low-mid", 200, 800),
         ("Mid", 800, 3000), ("Presence", 3000, 8000), ("Air", 8000, 20000)]

# Regions used to summarise tonal moves (Hz ranges inclusive of third-octave centres)
TONAL_REGIONS = [("Sub (25–50 Hz)", 25, 50), ("Low (63–160 Hz)", 63, 160),
                 ("Low-mid (200–400 Hz)", 200, 400), ("Mids (500–1.25k)", 500, 1250),
                 ("Upper-mids (1.6–3.15k)", 1600, 3150), ("Presence (4–6.3k)", 4000, 6300),
                 ("Air (8–20k)", 8000, 20000)]

EPS = 1e-12


class Cancelled(Exception):
    """Raised when the user stops an analysis."""


def _noop():
    pass


def db(x):
    return 20 * np.log10(np.maximum(np.abs(x), EPS))


def pdb(x):
    return 10 * np.log10(np.maximum(x, EPS))


def r(x, n=2):
    if x is None:
        return None
    x = float(x)
    if not np.isfinite(x):
        return None
    return round(x, n)


# ─────────────────────────────────────────────────────────── loading

def load(path):
    info = sf.info(path)
    x, sr = sf.read(path, dtype="float32", always_2d=True)
    if x.shape[1] == 1:
        x = np.repeat(x, 2, axis=1)
    elif x.shape[1] > 2:
        x = x[:, :2]
    sub = info.subtype or ""
    bits = None
    for b in ("8", "16", "24", "32", "64"):
        if b in sub:
            bits = int(b)
    meta = {
        "name": os.path.basename(path),
        "sample_rate": sr,
        "channels": info.channels,
        "subtype": sub,
        "bit_depth": bits,
        "float": "FLOAT" in sub or "DOUBLE" in sub,
        "duration": r(len(x) / sr, 3),
        "format": info.format,
    }
    return x, sr, meta


# ─────────────────────────────────────────────────────────── loudness

def k_weight(x, sr):
    f0 = 1681.974450955533
    G = 3.999843853973347
    Q = 0.7071752369554196
    K = np.tan(np.pi * f0 / sr)
    Vh = 10 ** (G / 20)
    Vb = Vh ** 0.4996667741545416
    a0 = 1 + K / Q + K * K
    b1 = [(Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0]
    a1 = [1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0]
    f0 = 38.13547087602444
    Q = 0.5003270373238773
    K = np.tan(np.pi * f0 / sr)
    d = 1 + K / Q + K * K
    b2 = [1, -2, 1]
    a2 = [1, 2 * (K * K - 1) / d, (1 - K / Q + K * K) / d]
    sos = np.array([b1 + a1, b2 + a2], dtype=np.float64)
    return signal.sosfilt(sos, x.astype(np.float64), axis=0)


def loudness(x, sr):
    """Returns dict of BS.1770 / R128 measurements plus 100 ms-resolution series."""
    y = k_weight(x, sr)
    hop = int(round(sr * 0.1))
    n = len(y) // hop
    if n < 4:
        return None
    blk = (y[: n * hop] ** 2).reshape(n, hop, 2).mean(axis=1).sum(axis=1)  # 100 ms power
    cs = np.concatenate([[0], np.cumsum(blk)])

    def win(k):
        if n < k:
            return np.array([])
        return (cs[k:] - cs[:-k]) / k

    mom = win(4)   # 400 ms, 100 ms hop
    st = win(30)   # 3 s, 100 ms hop
    L = lambda z: -0.691 + pdb(z)

    # Integrated (gated)
    lm = L(mom)
    g = mom[lm > -70]
    integ = None
    if len(g):
        rel = L(g.mean()) - 10
        g2 = g[L(g) > rel]
        if len(g2):
            integ = L(g2.mean())

    # LRA
    lra = lra_lo = lra_hi = None
    if len(st):
        ls = L(st)
        s = st[ls > -70]
        if len(s):
            rel = L(s.mean()) - 20
            s2 = L(s[L(s) > rel])
            if len(s2):
                lra_lo, lra_hi = np.percentile(s2, 10), np.percentile(s2, 95)
                lra = lra_hi - lra_lo

    st_series = L(st) if len(st) else np.array([])
    return {
        "integrated": integ,
        "lra": lra, "lra_low": lra_lo, "lra_high": lra_hi,
        "momentary_max": float(lm.max()) if len(lm) else None,
        "short_term_max": float(st_series.max()) if len(st_series) else None,
        "st_series": st_series,  # value i covers [i*0.1, i*0.1+3] s
    }


def true_peak(x, sr, ceiling_db=-1.0, check=_noop):
    os_f = 4 if sr <= 48000 else (2 if sr <= 96000 else 1)
    chunk = sr * 10
    pad = 256
    peaks = np.zeros(2)
    over = 0
    thr = 10 ** (ceiling_db / 20)
    for s in range(0, len(x), chunk):
        check()
        a = max(0, s - pad)
        b = min(len(x), s + chunk + pad)
        seg = x[a:b].astype(np.float64)
        up = signal.resample_poly(seg, os_f, 1, axis=0) if os_f > 1 else seg
        lo = (s - a) * os_f
        hi = lo + (min(len(x), s + chunk) - s) * os_f
        up = np.abs(up[lo:hi])
        peaks = np.maximum(peaks, up.max(axis=0))
        over += int((up > thr).sum())
    return db(peaks), over


# ─────────────────────────────────────────────────────────── helpers

def flat_tops(x):
    """Count runs of >=3 consecutive samples at (within 0.01 dB of) the file's max level."""
    a = np.abs(x)
    mx = a.max()
    if mx <= 0:
        return 0, 0
    hit = (a >= mx * 10 ** (-0.01 / 20))
    near = int(hit.sum())
    runs = 0
    for ch in range(2):
        h = hit[:, ch].astype(np.int8)
        d = np.diff(np.concatenate([[0], h, [0]]))
        starts = np.where(d == 1)[0]
        ends = np.where(d == -1)[0]
        runs += int(((ends - starts) >= 3).sum())
    return near, runs


def silence_bounds(x, sr, thr_db=-60):
    m = np.abs(x).max(axis=1)
    idx = np.where(m > 10 ** (thr_db / 20))[0]
    if not len(idx):
        return 0.0, 0.0, 0.0
    return idx[0] / sr, idx[-1] / sr, (len(x) - 1 - idx[-1]) / sr


def band_filter(x, sr, lo, hi):
    hi = min(hi, sr / 2 * 0.95)
    sos = signal.butter(4, [lo, hi], "band", fs=sr, output="sos")
    return signal.sosfilt(sos, x.astype(np.float64), axis=0)


def ltas(x, sr, gain):
    nper = int(2 ** np.round(np.log2(sr * 0.34)))
    mid = (x[:, 0].astype(np.float64) + x[:, 1]) / 2 * gain
    side = (x[:, 0].astype(np.float64) - x[:, 1]) / 2 * gain
    f, P = signal.welch(mid, sr, nperseg=nper)
    _, Ps = signal.welch(side, sr, nperseg=nper)
    m_out, s_out = [], []
    for c in THIRD_OCT:
        lo, hi = c / 2 ** (1 / 6), c * 2 ** (1 / 6)
        sel = (f >= lo) & (f < hi)
        if not sel.any() or hi > sr / 2:
            m_out.append(None)
            s_out.append(None)
            continue
        m_out.append(r(pdb(P[sel].sum())))
        s_out.append(r(pdb(Ps[sel].sum())))
    return m_out, s_out


def micro_crest(x, sr):
    m = x.mean(axis=1).astype(np.float64)
    w = int(sr * 0.1)
    n = len(m) // w
    if n < 8:
        return None, None
    seg = m[: n * w].reshape(n, w)
    rms = db(np.sqrt((seg ** 2).mean(axis=1)))
    cr = db(np.abs(seg).max(axis=1)) - rms
    loud = rms > np.percentile(rms, 75)
    act = rms > -50
    return float(np.median(cr[loud])), float(np.median(cr[act])) if act.any() else None


def _xcorr_lag(a, b_full, centre, N, search):
    """Lag (samples) of b relative to a for the window a[centre:centre+N]."""
    seg = a[centre:centre + N]
    lo = max(0, centre - search)
    b = b_full[lo: centre + N + search]
    if len(b) < N or not np.any(seg):
        return None, 0.0
    c = signal.fftconvolve(b, seg[::-1], mode="valid")
    k = int(np.argmax(c))
    norm = np.sqrt((seg ** 2).sum() * (b[k:k + N] ** 2).sum()) + EPS
    # parabolic interpolation for sub-sample lag
    frac = 0.0
    if 0 < k < len(c) - 1:
        y0, y1, y2 = c[k - 1], c[k], c[k + 1]
        den = y0 - 2 * y1 + y2
        if den != 0:
            frac = 0.5 * (y0 - y2) / den
    return (lo + k + frac) - centre, float(c[k] / norm)


def find_alignment(ref, x, sr, max_lag_s=2.0):
    """
    Model x[n + offset + drift*n] ≈ ref[n].
    Uses 1–8 kHz band (transients, unaffected by low-end phase shifts) at points across the song,
    then fits offset + clock drift. Returns dict.
    """
    sos = signal.butter(4, [1000, min(8000, sr * 0.45)], "band", fs=sr, output="sos")
    a = signal.sosfilt(sos, ref.mean(axis=1).astype(np.float64))
    b = signal.sosfilt(sos, x.mean(axis=1).astype(np.float64))
    N = int(5 * sr)
    # coarse: most energetic 5 s window, wide search
    hop = sr * 5
    starts = list(range(int(max_lag_s * sr), max(int(max_lag_s * sr) + 1, len(a) - N - int(max_lag_s * sr)), hop))
    if not starts:
        return {"lag_samples": 0, "lag_ms": 0.0, "drift_ppm": 0.0, "confidence": 0.0, "points": 0}
    energy = [float((a[s:s + N] ** 2).sum()) for s in starts]
    s0 = starts[int(np.argmax(energy))]
    lag0, conf0 = _xcorr_lag(a, b, s0, N, int(max_lag_s * sr))
    if lag0 is None:
        return {"lag_samples": 0, "lag_ms": 0.0, "drift_ppm": 0.0, "confidence": 0.0, "points": 0}
    # fine: windows every ~15 s, narrow search around the coarse lag
    pts = []
    step = int(15 * sr)
    for s in range(int(2 * sr), len(a) - N - int(2 * sr), step):
        if (a[s:s + N] ** 2).mean() < (a ** 2).mean() * 0.05:
            continue
        guess = s + int(round(lag0))
        lg, cf = _xcorr_lag_narrow(a, b, s, N, guess, int(0.1 * sr))
        if lg is not None and cf > 0.4:
            pts.append((s + N / 2, lg, cf))
    if len(pts) >= 3:
        P = np.array(pts)
        w = P[:, 2]
        drift, offset = np.polyfit(P[:, 0], P[:, 1], 1, w=w)
        resid = P[:, 1] - (offset + drift * P[:, 0])
        keep = np.abs(resid) < max(2.0, 3 * np.std(resid))
        if keep.sum() >= 3:
            drift, offset = np.polyfit(P[keep, 0], P[keep, 1], 1, w=w[keep])
        conf = float(np.average(P[:, 2], weights=w))
    else:
        drift, offset, conf = 0.0, lag0, conf0
    if abs(drift) < 1e-6:  # <1 ppm: treat as locked clocks
        drift = 0.0
        if len(pts):
            offset = float(np.median([p[1] for p in pts]))
    return {"lag_samples": int(round(offset)), "lag_exact": float(offset), "lag_ms": r(offset / sr * 1000, 2),
            "drift_ppm": r(drift * 1e6, 1), "drift": float(drift), "confidence": r(conf, 3), "points": len(pts)}


def _xcorr_lag_narrow(a, b, s, N, guess, search):
    seg = a[s:s + N]
    lo = guess - search
    if lo < 0 or guess + N + search > len(b):
        return None, 0.0
    bb = b[lo: guess + N + search]
    c = signal.fftconvolve(bb, seg[::-1], mode="valid")
    k = int(np.argmax(c))
    norm = np.sqrt((seg ** 2).sum() * (bb[k:k + N] ** 2).sum()) + EPS
    frac = 0.0
    if 0 < k < len(c) - 1:
        y0, y1, y2 = c[k - 1], c[k], c[k + 1]
        den = y0 - 2 * y1 + y2
        if den != 0:
            frac = 0.5 * (y0 - y2) / den
    return (lo + k + frac) - s, float(c[k] / norm)


def warp_align(x, al, n_out):
    """Return y with y[n] ≈ x[n + offset + drift*n] (fractional, chunk-wise FFT delay)."""
    off, drift = al.get("lag_exact", al["lag_samples"]), al.get("drift", 0.0)
    if drift == 0.0 and abs(off - round(off)) < 0.05:
        L = int(round(off))
        y = np.zeros((n_out, 2), dtype=np.float32)
        src = x[max(0, L): max(0, L) + n_out]
        dst0 = max(0, -L)
        m = min(len(src), n_out - dst0)
        y[dst0:dst0 + m] = src[:m]
        return y
    C = 8192
    pad = 256
    y = np.zeros((n_out, 2), dtype=np.float32)
    for n0 in range(0, n_out, C):
        n1 = min(n_out, n0 + C)
        sh = off + drift * (n0 + n1) / 2
        ip = int(np.floor(sh))
        fr = sh - ip
        a = n0 + ip - pad
        b = n1 + ip + pad + 1
        seg = np.zeros((b - a, 2))
        sa, sb = max(0, a), min(len(x), b)
        if sb > sa:
            seg[sa - a: sb - a] = x[sa:sb]
        F = np.fft.rfft(seg, axis=0)
        f = np.fft.rfftfreq(len(seg))
        seg = np.fft.irfft(F * np.exp(2j * np.pi * f * fr)[:, None], n=len(seg), axis=0)
        y[n0:n1] = seg[pad: pad + (n1 - n0)]
    return y


# ─────────────────────────────────────────────────────────── codec check

def codec_check(path, tmpdir):
    out = []
    afc = shutil.which("afconvert")
    ff = shutil.which("ffmpeg") or next((p for p in ("/opt/homebrew/bin/ffmpeg", "/usr/local/bin/ffmpeg")
                                         if os.path.exists(p)), None)
    try:
        if afc:
            m4a = os.path.join(tmpdir, "c.m4a")
            wav = os.path.join(tmpdir, "c_dec.wav")
            subprocess.run([afc, "-f", "m4af", "-d", "aac", "-b", "256000", path, m4a],
                           check=True, capture_output=True, timeout=300)
            subprocess.run([afc, "-f", "WAVE", "-d", "LEF32", m4a, wav],
                           check=True, capture_output=True, timeout=300)
            y, ysr = sf.read(wav, dtype="float32", always_2d=True)
            if y.shape[1] == 1:
                y = np.repeat(y, 2, axis=1)
            tp, _ = true_peak(y[:, :2], ysr)
            out.append({"codec": "AAC 256k (Apple)", "true_peak": r(tp.max())})
        elif ff:
            m4a = os.path.join(tmpdir, "c.m4a")
            subprocess.run([ff, "-v", "error", "-y", "-i", path, "-c:a", "aac", "-b:a", "256k", m4a],
                           check=True, capture_output=True, timeout=300)
            y = _ff_decode(ff, m4a, tmpdir)
            tp, _ = true_peak(y[0], y[1])
            out.append({"codec": "AAC 256k (ffmpeg)", "true_peak": r(tp.max())})
        if ff:
            mp3 = os.path.join(tmpdir, "c.mp3")
            p = subprocess.run([ff, "-v", "error", "-y", "-i", path, "-c:a", "libmp3lame", "-b:a", "320k", mp3],
                               capture_output=True, timeout=300)
            if p.returncode == 0:
                y = _ff_decode(ff, mp3, tmpdir)
                tp, _ = true_peak(y[0], y[1])
                out.append({"codec": "MP3 320k", "true_peak": r(tp.max())})
    except Exception as e:  # codec check is best-effort
        out.append({"codec": "error", "error": str(e)[:200]})
    return out


def _ff_decode(ff, src, tmpdir):
    wav = os.path.join(tmpdir, "d.wav")
    subprocess.run([ff, "-v", "error", "-y", "-i", src, "-c:a", "pcm_f32le", wav],
                   check=True, capture_output=True, timeout=300)
    y, ysr = sf.read(wav, dtype="float32", always_2d=True)
    if y.shape[1] == 1:
        y = np.repeat(y, 2, axis=1)
    return y[:, :2], ysr


# ─────────────────────────────────────────────────────────── per-file

def analyse_file(x, sr, settings, check=_noop):
    ceiling = float(settings.get("tp_ceiling", -1.0))
    lo = loudness(x, sr)
    check()
    tp, overs = true_peak(x, sr, ceiling, check)
    xd = x.astype(np.float64)
    rms = db(np.sqrt((xd ** 2).mean()))
    spk = db(np.abs(xd).max())
    near, runs = flat_tops(x)
    mid = (xd[:, 0] + xd[:, 1]) / 2
    side = (xd[:, 0] - xd[:, 1]) / 2
    corr = float(np.corrcoef(xd[:, 0], xd[:, 1])[0, 1]) if xd[:, 0].std() > 0 and xd[:, 1].std() > 0 else 1.0
    lead, last, trail = silence_bounds(x, sr)
    mc_loud, mc_all = micro_crest(x, sr)
    dc = xd.mean(axis=0)

    bands = []
    for name, blo, bhi in BANDS:
        check()
        if blo >= sr / 2 * 0.95:
            continue
        y = band_filter(x, sr, blo, bhi)
        l, rr = y[:, 0].std(), y[:, 1].std()
        m, s = ((y[:, 0] + y[:, 1]) / 2).std(), ((y[:, 0] - y[:, 1]) / 2).std()
        c = float(np.corrcoef(y[:, 0], y[:, 1])[0, 1]) if l > 0 and rr > 0 else 1.0
        bands.append({"band": name, "lo": blo, "hi": bhi,
                      "lr_balance": r(db(l) - db(rr)), "side_mid": r(db(s) - db(m)), "correlation": r(c, 3)})

    check()
    integ = lo["integrated"] if lo else None
    gain = 10 ** ((-14 - integ) / 20) if integ is not None else 1.0
    spec_mid, spec_side = ltas(x, sr, gain)

    return {
        "integrated": r(integ),
        "lra": r(lo["lra"]) if lo else None,
        "lra_low": r(lo["lra_low"]) if lo else None,
        "lra_high": r(lo["lra_high"]) if lo else None,
        "short_term_max": r(lo["short_term_max"]) if lo else None,
        "momentary_max": r(lo["momentary_max"]) if lo else None,
        "true_peak": r(tp.max()),
        "true_peak_ch": [r(tp[0]), r(tp[1])],
        "tp_overs": overs,
        "sample_peak": r(spk),
        "rms": r(rms),
        "crest": r(spk - rms),
        "plr": r(tp.max() - integ) if integ is not None else None,
        "micro_crest_loud": r(mc_loud),
        "micro_crest_all": r(mc_all),
        "near_max_samples": near,
        "flat_top_runs": runs,
        "dc_offset_db": [r(db(dc[0])), r(db(dc[1]))],
        "lr_balance": r(db(xd[:, 0].std()) - db(xd[:, 1].std())),
        "side_mid": r(db(side.std()) - db(mid.std())),
        "correlation": r(corr, 3),
        "lead_silence": r(lead, 3),
        "last_audio": r(last, 3),
        "trail_silence": r(trail, 3),
        "bands": bands,
        "spectrum_mid": spec_mid,
        "spectrum_side": spec_side,
        "_st": lo["st_series"] if lo else np.array([]),
    }


# ─────────────────────────────────────────────────────────── main entry

def run(paths, settings=None, progress=None, names=None, cache=None, should_stop=None):
    """
    paths: dict with keys 'ref', 'a', optional 'b' -> file path
    progress: callable(stage_text, fraction)
    cache: dict reused across stop/resume — finished steps are skipped on resume
    should_stop: callable returning True to cancel (raises Cancelled at the next checkpoint)
    """
    settings = settings or {}
    p = progress or (lambda *_: None)
    cache = cache if cache is not None else {}
    stop = should_stop or (lambda: False)

    def check():
        if stop():
            raise Cancelled()

    keys = [k for k in ("ref", "a", "b") if paths.get(k)]
    raw = cache.setdefault("raw", {})
    meta = cache.setdefault("meta", {})
    res = cache.setdefault("res", {})
    codecs = cache.setdefault("codecs", {})
    do_codec = settings.get("codec_check", True)
    steps = len(keys) * 2 + 3 + (len(keys) - 1 if do_codec else 0)
    done = [0]

    def step(txt, cached=False):
        check()
        if not cached:
            p(txt, done[0] / steps)
        done[0] += 1

    for k in keys:
        step(f"Reading {label(k)}", k in raw)
        if k not in raw:
            raw[k], _, meta[k] = load(paths[k])
            if names and names.get(k):
                meta[k]["name"] = names[k]

    ref_sr = meta["ref"]["sample_rate"]
    for k in keys:
        step(f"Measuring {label(k)} — loudness, peaks, spectrum, stereo", k in res)
        if k not in res:
            res[k] = analyse_file(raw[k], meta[k]["sample_rate"], settings, check)

    # Bring masters onto ref sample rate for comparative work
    def comp_of(k):
        x = raw[k]
        if k != "ref" and meta[k]["sample_rate"] != ref_sr:
            from math import gcd
            g = gcd(ref_sr, meta[k]["sample_rate"])
            x = signal.resample_poly(x, ref_sr // g, meta[k]["sample_rate"] // g, axis=0).astype(np.float32)
        return x

    step("Aligning masters to reference", "align" in cache)
    if "align" not in cache:
        comp = {k: comp_of(k) for k in keys}
        align = {}
        for k in keys[1:]:
            check()
            align[k] = find_alignment(comp["ref"], comp[k], ref_sr)
        cache["align"] = align
    align = cache["align"]

    step("Comparing loudness contours and nulls", "contour" in cache)
    if "contour" not in cache:
        comp = {k: comp_of(k) for k in keys}
        aligned = {"ref": comp["ref"]}
        for k in keys[1:]:
            check()
            aligned[k] = warp_align(comp[k], align[k], len(comp["ref"]))
        check()
        contour = build_contour(aligned, keys, ref_sr, res)
        check()
        corr = build_correlation(aligned, keys, ref_sr, len(contour["t"]) or None)
        check()
        nulls = build_nulls(aligned, comp, keys, align, ref_sr, res)
        cache["contour"], cache["nulls"], cache["corr"] = contour, nulls, corr
    contour, nulls = cache["contour"], cache["nulls"]
    corr = cache.get("corr") or {"t": [], "full": {}, "lows": {}, "stats": {}}

    if do_codec:
        for k in keys[1:]:
            step(f"Encode check — {label(k)}", k in codecs)
            if k not in codecs:
                with tempfile.TemporaryDirectory() as td:
                    out = codec_check(paths[k], td)
                check()
                codecs[k] = out

    step("Compiling findings")
    metrics = {k: {kk: vv for kk, vv in res[k].items() if kk != "_st"} for k in keys}
    report = {
        "keys": keys,
        "labels": {k: settings.get(f"label_{k}") or label(k) for k in keys},
        "meta": meta,
        "metrics": metrics,
        "third_octave": THIRD_OCT,
        "alignment": align,
        "contour": contour,
        "correlation": corr,
        "nulls": nulls,
        "codecs": {k: codecs[k] for k in keys[1:] if k in codecs},
        "settings": {"tp_ceiling": float(settings.get("tp_ceiling", -1.0)),
                     "balance_tol": float(settings.get("balance_tol", 0.5)),
                     "streaming_target": float(settings.get("streaming_target", -14.0))},
    }
    report["tonal"] = build_tonal(report)
    report["findings"] = build_findings(report)
    p("Done", 1.0)
    return report


def label(k):
    return {"ref": "Ref mix", "a": "Master A", "b": "Master B"}[k]


def build_contour(aligned, keys, sr, res):
    """1 s resolution short-term loudness for each file, masters aligned to ref."""
    out = {"t": [], "series": {}, "gain": {}, "gain_stats": {}}
    st = {}
    for k in keys:
        lo = loudness(aligned[k], sr)
        st[k] = lo["st_series"][::10] if lo else np.array([])
    n = min(len(v) for v in st.values())
    if n == 0:
        return out
    out["t"] = list(range(n))
    for k in keys:
        out["series"][k] = [r(v, 1) if v > -70 else None for v in st[k][:n]]
    ref = st["ref"][:n]
    ref_int = res["ref"]["integrated"] or -20
    body = ref > ref_int - 10
    tail = (ref <= ref_int - 10) & (ref > -60)
    for k in keys[1:]:
        d = st[k][:n] - ref
        valid = ref > -60
        out["gain"][k] = [r(v, 2) if ok else None for v, ok in zip(d, valid)]
        if body.any():
            db_ = d[body]
            out["gain_stats"][k] = {
                "mean": r(db_.mean()), "min": r(db_.min()), "max": r(db_.max()), "std": r(db_.std()),
                "quiet_lift": r(d[tail].mean() - db_.mean()) if tail.sum() >= 3 else None,
                "level_corr": r(np.corrcoef(ref[body], db_)[0, 1], 2) if body.sum() > 5 and db_.std() > 0 else None,
            }
    return out


# Phase thresholds. A finding needs a real problem, not a momentary wobble:
#   a 1 s reading at or below the "sig" level for at least CORR_MIN_S seconds in total,
#   or any single second at or below CORR_HARD (clearly broken even if brief).
CORR_SIG = {"full": -0.3, "lows": -0.2}
CORR_HARD = -0.5
CORR_MIN_S = 2
CORR_NOTE = -0.1     # dips between this and the sig level get a Note, nothing stronger
CORR_LOW_HZ = 150    # the "Lows" view of the phase correlation chart


def _corr_seconds(x, sr, n, floor_db):
    """L/R correlation for each 1 s window (sum LR / sqrt(sum LL * sum RR)); None where either side is too quiet."""
    hop = sr
    n = min(n, len(x) // hop)
    if n <= 0:
        return []
    seg = x[:n * hop].astype(np.float64).reshape(n, hop, 2)
    l, rr = seg[:, :, 0], seg[:, :, 1]
    el, er, lr = (l * l).sum(1), (rr * rr).sum(1), (l * rr).sum(1)
    floor = hop * 10 ** (floor_db / 10)           # mean-square floor, per channel
    out = []
    for a, b, c in zip(el, er, lr):
        out.append(None if a < floor or b < floor else r(float(c / np.sqrt(a * b)), 3))
    return out


def _corr_stats(vals, view):
    pts = [(i, v) for i, v in enumerate(vals) if v is not None]
    if not pts:
        return None
    sig = CORR_SIG[view]
    i, v = min(pts, key=lambda p: p[1])
    n_sig = sum(1 for _, x in pts if x <= sig)
    level = ("issue" if n_sig >= CORR_MIN_S or v <= CORR_HARD
             else "note" if v <= CORR_NOTE else None)
    return {"min": v, "at": i, "level": level, "sig": sig,
            "n_sig": n_sig, "first_sig": next((j for j, x in pts if x <= sig), None),
            "n_note": sum(1 for _, x in pts if x <= CORR_NOTE)}


def build_correlation(aligned, keys, sr, n=None):
    """Phase correlation over time (1 s steps, ref timeline), full range and below CORR_LOW_HZ."""
    n = n or min(len(aligned[k]) // sr for k in keys)
    sos = signal.butter(4, CORR_LOW_HZ, "lowpass", fs=sr, output="sos")
    out = {"t": list(range(n)), "low_hz": CORR_LOW_HZ, "sig": CORR_SIG, "note": CORR_NOTE, "full": {}, "lows": {}, "stats": {}}
    for k in keys:
        x = aligned[k]
        out["full"][k] = _corr_seconds(x, sr, n, -60)
        out["lows"][k] = _corr_seconds(signal.sosfilt(sos, x, axis=0), sr, n, -55)
        out["stats"][k] = {"full": _corr_stats(out["full"][k], "full"), "lows": _corr_stats(out["lows"][k], "lows")}
    return out


def build_nulls(aligned, comp, keys, align, sr, res):
    """Loudness-matched, time-aligned (incl. clock drift) difference energy relative to the first signal (dB)."""
    out = {}

    def g(k):
        return 10 ** ((-14 - (res[k]["integrated"] or -14)) / 20)

    def null(xa, xb):
        n = min(len(xa), len(xb))
        xa = xa[:n].astype(np.float64)
        xb = xb[:n].astype(np.float64)
        d = xa - xb
        return r(db(np.sqrt((d ** 2).mean())) - db(np.sqrt((xa ** 2).mean())))

    for k in keys[1:]:
        out[f"ref_{k}"] = null(aligned["ref"] * g("ref"), aligned[k] * g(k))
    if "a" in keys and "b" in keys:
        # align B directly to A for the most accurate comparison
        al = find_alignment(comp["a"], comp["b"], sr)
        out["a_b_alignment"] = {kk: al[kk] for kk in ("lag_samples", "lag_ms", "drift_ppm", "confidence")}
        bb = warp_align(comp["b"], al, len(comp["a"]))
        out["a_b"] = null(comp["a"] * g("a"), bb * g("b"))
    return out


def build_tonal(rep):
    keys = rep["keys"]
    ref = rep["metrics"]["ref"]["spectrum_mid"]
    out = {"delta": {}, "regions": {}}
    pairs = [k for k in keys[1:]]
    for k in pairs:
        m = rep["metrics"][k]["spectrum_mid"]
        out["delta"][k] = [r(a - b) if a is not None and b is not None else None for a, b in zip(m, ref)]
    if "a" in keys and "b" in keys:
        a = rep["metrics"]["a"]["spectrum_mid"]
        b = rep["metrics"]["b"]["spectrum_mid"]
        out["delta"]["b_vs_a"] = [r(y - x) if x is not None and y is not None else None for x, y in zip(a, b)]
    for k, d in out["delta"].items():
        regs = []
        for name, lo, hi in TONAL_REGIONS:
            vals = [v for c, v in zip(THIRD_OCT, d) if lo <= c <= hi and v is not None]
            if vals:
                regs.append({"region": name, "mean": r(np.mean(vals)), "peak": r(max(vals, key=abs))})
        out["regions"][k] = regs
    return out


# ─────────────────────────────────────────────────────────── findings

def build_findings(rep):
    F = []
    keys = rep["keys"]
    M = rep["metrics"]
    L = rep["labels"]
    S = rep["settings"]
    ref = M["ref"]
    masters = keys[1:]

    def add(sev, cat, text, who=None):
        F.append({"severity": sev, "category": cat, "text": text, "who": who})

    # Loudness
    for k in masters:
        m = M[k]
        if m["integrated"] is None or ref["integrated"] is None:
            continue
        d = m["integrated"] - ref["integrated"]
        add("info", "Loudness",
            f"{L[k]} is {m['integrated']:.1f} LUFS — {d:+.1f} LU vs the ref; short-term max {m['short_term_max']:.1f} LUFS.", k)
        turn = m["integrated"] - S["streaming_target"]
        if turn > 0.5:
            add("info", "Streaming",
                f"{L[k]} will be turned down ≈{turn:.1f} dB on {S['streaming_target']:.0f} LUFS-normalised platforms.", k)
    if "a" in keys and "b" in keys and M["a"]["integrated"] is not None:
        d = M["b"]["integrated"] - M["a"]["integrated"]
        if abs(d) >= 0.3:
            hot, cool = ("b", "a") if d > 0 else ("a", "b")
            add("info", "Loudness",
                f"{L[hot]} is {abs(d):.1f} LU hotter than {L[cool]}; on normalised streaming that difference disappears "
                f"and only the extra limiting remains.", hot)
    if ref["flat_top_runs"] and ref["flat_top_runs"] > 20 and ref["sample_peak"] > -0.5:
        add("info", "Reference",
            f"Ref mix is already limited/clipped: peaks at {ref['sample_peak']:.1f} dBFS with "
            f"{ref['flat_top_runs']} flat-topped runs. Headroom for the master is limited.", "ref")

    # Peaks
    for k in masters:
        m = M[k]
        if m["true_peak"] > S["tp_ceiling"]:
            sev = "flag" if m["true_peak"] > -0.3 else "warn"
            add(sev, "True peak", f"{L[k]} true peak {m['true_peak']:.2f} dBTP is above the {S['tp_ceiling']:.1f} dBTP ceiling "
                                  f"({m['tp_overs']} oversampled samples over).", k)
        if m["flat_top_runs"] > 20:
            add("warn", "Clipping", f"{L[k]} has {m['flat_top_runs']} flat-topped runs at its peak level — check for clipping.", k)
        for c in rep["codecs"].get(k, []):
            tp = c.get("true_peak")
            if tp is None:
                continue
            if tp > 0:
                add("flag", "Encode", f"{L[k]} → {c['codec']} decodes at {tp:+.2f} dBTP (over 0). Consider a lower ceiling.", k)
            elif tp > -0.3:
                add("warn", "Encode", f"{L[k]} → {c['codec']} decodes at {tp:+.2f} dBTP — marginal.", k)
            else:
                add("ok", "Encode", f"{L[k]} → {c['codec']} decodes at {tp:+.2f} dBTP.", k)

    # Dynamics
    for k in masters:
        m = M[k]
        if m["crest"] is not None and ref["crest"] is not None:
            dc = m["crest"] - ref["crest"]
            dmc = (m["micro_crest_loud"] or 0) - (ref["micro_crest_loud"] or 0)
            dl = (m["integrated"] or 0) - (ref["integrated"] or 0)
            sev = "warn" if dc < -2.5 else "info"
            add(sev, "Dynamics",
                f"{L[k]} crest factor {dc:+.1f} dB vs ref (PLR {m['plr']:.1f} vs {ref['plr']:.1f}); "
                f"transient crest in loud sections {dmc:+.1f} dB — for {dl:+.1f} LU of loudness.", k)
        gs = rep["contour"]["gain_stats"].get(k)
        if gs:
            rng = gs["max"] - gs["min"]
            if rng > 2.0:
                add("warn", "Macro-dynamics",
                    f"{L[k]} gain vs ref swings {gs['min']:+.1f} to {gs['max']:+.1f} LU across the song — section balance has changed.", k)
            if gs.get("quiet_lift") is not None and gs["quiet_lift"] > 1.5:
                add("info", "Macro-dynamics",
                    f"{L[k]} lifts quiet passages/fades ≈{gs['quiet_lift']:.1f} dB more than the body of the song.", k)
        if ref["lra"] is not None and m["lra"] is not None and m["lra"] - ref["lra"] < -1.5:
            add("warn", "Macro-dynamics", f"{L[k]} LRA {m['lra']:.1f} LU vs ref {ref['lra']:.1f} LU.", k)

    # Tonal
    for k in masters:
        regs = rep["tonal"]["regions"].get(k, [])
        moves = [g for g in regs if abs(g["mean"]) >= 0.75]
        if moves:
            txt = "; ".join(f"{g['region']} {g['mean']:+.1f} dB" for g in moves)
            sev = "warn" if any(abs(g["mean"]) >= 2 for g in moves) else "info"
            add(sev, "Tone", f"{L[k]} vs ref (loudness-matched): {txt}.", k)
    if "b_vs_a" in rep["tonal"]["regions"]:
        moves = [g for g in rep["tonal"]["regions"]["b_vs_a"] if abs(g["mean"]) >= 0.2]
        if moves:
            txt = "; ".join(f"{g['region']} {g['mean']:+.1f}" for g in moves)
            add("info", "Tone", f"{L['b']} vs {L['a']}: {txt} dB.", "b")

    # Stereo
    tol = S["balance_tol"]
    for k in masters:
        m = M[k]
        rb = {b["band"]: b for b in ref["bands"]}
        shifts = []
        for b in m["bands"]:
            if b["band"] in rb:
                d = b["lr_balance"] - rb[b["band"]]["lr_balance"]
                if abs(d) >= tol:
                    shifts.append(f"{b['band']} {d:+.1f} dB ({'left' if d > 0 else 'right'})")
        if shifts:
            add("warn", "Balance", f"{L[k]} L/R balance shift vs ref: {', '.join(shifts)}. "
                                   f"Overall {m['lr_balance']:+.2f} dB (ref {ref['lr_balance']:+.2f}). "
                                   f"Often analog channel mismatch.", k)
        dw = m["side_mid"] - ref["side_mid"]
        if abs(dw) >= 1.0:
            add("info", "Width", f"{L[k]} is {abs(dw):.1f} dB {'wider' if dw > 0 else 'narrower'} overall (side/mid).", k)
        for b in m["bands"]:
            rbb = rb.get(b["band"])
            if rbb and abs(b["side_mid"] - rbb["side_mid"]) >= 1.5:
                add("info", "Width", f"{L[k]} {b['band']} band side/mid {b['side_mid'] - rbb['side_mid']:+.1f} dB vs ref.", k)
        if m["correlation"] < 0.3:
            add("warn", "Mono", f"{L[k]} L/R correlation is low ({m['correlation']:.2f}) — check mono compatibility.", k)

    # Phase: at most one finding per file per view, and only for a real problem (see CORR_* above)
    cst = rep.get("correlation", {}).get("stats", {})
    mm = lambda i: f"{i // 60}:{i % 60:02d}"
    for k in keys:
        st = cst.get(k) or {}
        rst = cst.get("ref") or {}
        for view in ("full", "lows"):
            x = st.get(view)
            if not x or not x["level"]:
                continue
            what = "the mix" if view == "full" else f"the low end (below {CORR_LOW_HZ} Hz)"
            if x["level"] == "issue":
                new_in_master = k != "ref" and (rst.get(view) or {}).get("level") != "issue"
                span = (f"{x['n_sig']} s at or below {x['sig']:+.1f}, first at {mm(x['first_sig'])}"
                        if x["n_sig"] else "a brief but deep dip")
                add("flag" if new_in_master else "warn", "Phase",
                    f"{L[k]}: {what} goes out of phase "
                    f"(down to {x['min']:+.2f} at {mm(x['at'])}; {span}). "
                    + ("The ref doesn't, so this came in at mastering. " if new_in_master else "")
                    + ("Parts of it will cancel in mono." if view == "full" else "Bass will lose weight in mono."), k)
            else:
                add("info", "Phase",
                    f"{L[k]}: {what} dips slightly out of phase "
                    f"({x['min']:+.2f} at {mm(x['at'])}). Usually wide effects; harmless unless it sounds hollow in mono.", k)

    # Technical
    for k in keys:
        m = M[k]
        if max(m["dc_offset_db"]) > -60:
            add("warn", "Technical", f"{L[k]} has DC offset ({max(m['dc_offset_db']):.0f} dBFS).", k)
    for k in masters:
        a = rep["alignment"][k]
        if a["confidence"] is not None and a["confidence"] < 0.5:
            add("warn", "Alignment", f"{L[k]} aligned to ref with low confidence ({a['confidence']:.2f}) — comparisons may be off "
                                     f"(different edit or arrangement?).", k)
        mm, rm = rep["meta"][k], rep["meta"]["ref"]
        if mm["sample_rate"] != rm["sample_rate"]:
            add("info", "Technical", f"{L[k]} is {mm['sample_rate']} Hz vs ref {rm['sample_rate']} Hz (resampled for comparison).", k)
        end_m = M[k]["last_audio"] - a["lag_ms"] / 1000
        if end_m < M["ref"]["last_audio"] - 0.25:
            add("warn", "Edit", f"{L[k]} audio ends {M['ref']['last_audio'] - end_m:.2f} s earlier than the ref — check the fade/tail.", k)
        add("info", "Alignment", f"{L[k]} starts {a['lag_ms']:+.1f} ms vs ref; lead silence {M[k]['lead_silence']*1000:.0f} ms, "
                                 f"trailing silence {M[k]['trail_silence']:.2f} s.", k)
        if a.get("drift_ppm") and abs(a["drift_ppm"]) >= 2:
            sr_ = rep["meta"]["ref"]["sample_rate"]
            tot = abs(a["drift"]) * M["ref"]["last_audio"] * sr_
            add("info", "Clock", f"{L[k]} runs {abs(a['drift_ppm']):.0f} ppm {'long' if a['drift_ppm'] > 0 else 'short'} vs the ref "
                                 f"(≈{tot:.0f} samples / {tot / sr_ * 1000:.1f} ms over the song) — a separate converter clock, "
                                 f"typical of an analog print. Inaudible as pitch, but it stops sample-accurate nulls/flips "
                                 f"against the mix. (Compensated here.)", k)
    if "a" in keys and "b" in keys:
        ab = rep["nulls"].get("a_b_alignment", {})
        d = ab.get("lag_samples", 0)
        if d:
            add("info", "Alignment", f"{L['b']} sits {d:+d} samples ({ab.get('lag_ms', 0):+.2f} ms) vs {L['a']} — "
                                     f"re-align before a polarity-flip null test.")
        n = rep["nulls"].get("a_b")
        if n is not None:
            desc = "near-identical" if n < -40 else ("very close" if n < -20 else ("related but distinct" if n < -10 else "substantially different"))
            add("info", "Similarity", f"{L['a']} vs {L['b']} loudness-matched null residual {n:.1f} dB — {desc}.")

    order = {"flag": 0, "warn": 1, "info": 2, "ok": 3}
    F.sort(key=lambda f: order[f["severity"]])
    return F
