// FazercrushDSP.h — framework-independent DSP core for Fazercrush.
//
// Signal path:
//   power -> in trim
//         -> [daze first?] -> CRUSH: [PRE DIST filter] -> mag -> tube -> [post filter]
//                                    -> compress -> pulse -> soften
//         -> [daze after?]  (DAZE = space (plate reverb) + echo (slap + synced tape echo))
//         -> output clip (+/-0.9999) -> dry/wet mix -> stereo width -> out trim
//
// Sections: distort (mag -> tube waveshapers), DJM-style bipolar filter with an overload
// protector and PRE DIST routing, compressor (smooth = LA-2A style, punchy = 1176 style, a
// brickwall stage over the last 20% of Amount, built-in gain compensation and a soft safety
// clip), tempo-synced pulse, soften, space (plate reverb), echo (tape slap + synced delay),
// in/out trim with link, stereo width (0-400%) and crush/daze ordering.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace fz
{

struct Params
{
    bool  power        = true;
    bool  distOn       = true;
    float tube         = 0.25f;   // 0..1
    float mag         = 0.00f;   // 0..1
    bool  autoGain     = false;   // "soften" (the plugin's INIT turns it on)
    bool  filterOn     = false;
    bool  filterPre    = false;    // PRE DIST: before distortion; off: after distortion
    float cutoff       = 0.50f;   // DJM-style: 0 = LP fully down, 0.5 = off, 1 = HP fully up
    float resonance    = 0.15f;   // 0..1
    bool  compOn       = false;
    float amount       = 0.20f;   // 0..1
    bool  punch        = false;   // compress mode: false = smooth (LA-2A style), true = punchy (1176 style)
    bool  pulseOn      = false;
    float pulseAmount  = 0.50f;   // 0..1
    int   pulseRate    = 2;       // 0=1 bar, 1=1/2, 2=1/4, 3=1/8, 4=1/16, 5=1/32 (of a 4/4 bar)
    bool  reverbOn     = false;   // "space"
    float reverbAmount = 0.25f;   // 0..1
    float reverbDecay  = 0.50f;   // 0..1
    float reverbTone   = 0.50f;   // 0 = dark, 0.5 = neutral, 1 = light
    bool  spaceMod     = false;   // space mode: false = clean, true = mod (modulated + chorus)
    bool  delayOn      = false;   // "echo"
    float delaySlap    = 0.00f;   // 0..1 amount (time fixed)
    float delayAmount  = 0.25f;   // 0..1 amount (also raises feedback)
    int   delayRate    = 2;       // same encoding as pulseRate
    bool  dazeFirst    = false;   // false: crush -> daze, true: daze -> crush
    float inTrimDb     = 0.00f;   // -24..24
    float outTrimDb    = 0.00f;   // -24..24
    bool  trimLink     = false;   // in trim compensated on the wet path (plugin default is on)
    float width        = 1.00f;   // 0 = mono, 1 = as is, 4 = side x4
    float mix          = 1.00f;   // 0..1
};

// ---------------------------------------------------------------- mapping
inline double resonanceQ (double r)   { return 1.0 + 6.0 * r; }
inline double dbToGain (double db)    { return std::pow (10.0, db / 20.0); }
inline double compPreGain (double a)  { return std::min (1.0 / (1.0 - 0.99 * a), 16.0); }   // compressor drive, capped at +24 dB
// Space decay: the knob maps to reverb time (RT60) from 0.11 s to 15 s, evenly in log time.
inline double spaceDecaySeconds (double knob) { return 0.11 * std::pow (15.0 / 0.11, std::clamp (knob, 0.0, 1.0)); }
// Tank coefficient for a full-size plate to ring for `rt` seconds (measured RT60 table, any
// sample rate; a plate of size s rings s times as long for the same coefficient).
inline double plateCoefForSeconds (double rt)
{
    static const double G[]  = { 0.0, 0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.85, 0.9, 0.93, 0.95 };
    static const double RT[] = { 0.542, 0.679, 0.913, 1.173, 1.498, 1.916, 2.646, 3.783, 6.008, 8.301, 12.749, 18.521, 26.142 };
    if (rt <= RT[0]) return 0.0;
    for (int i = 1; i < 13; ++i)
        if (rt <= RT[i]) { const double f = std::log (rt / RT[i - 1]) / std::log (RT[i] / RT[i - 1]); return G[i - 1] + f * (G[i] - G[i - 1]); }
    return G[12];
}
inline double pulseRateInBars (int idx)
{
    static const double R[6] = { 1.0, 0.5, 0.25, 0.125, 0.0625, 0.03125 };
    return R[std::min (std::max (idx, 0), 5)];
}

// DJM-style filter knob. mode: -1 = low-pass, 0 = off, +1 = high-pass. fade = how much of
// the filtered signal is used (0 in the small dead zone at the centre, so the middle is a
// true bypass and crossing it never clicks). Both sides cover 20 Hz to 20 kHz
// logarithmically; filter coefficients are capped below Nyquist at low sample rates.
constexpr double kFilterDeadZone = 0.04;
inline void filterSetting (double k, int& mode, double& hz, double& fade)
{
    const double dz = kFilterDeadZone, edge = 0.5 - dz;
    if (k < edge)        { mode = -1; hz = 20.0 * std::pow (1000.0, std::clamp (k / edge, 0.0, 1.0)); fade = 1.0; }
    else if (k < 0.5)    { mode = -1; hz = 20000.0;      fade = (0.5 - k) / dz; }
    else if (std::abs (k - 0.5) < 1.0e-9) { mode = 0; hz = 0.0;  fade = 0.0; }
    else if (k <= 0.5 + dz) { mode = 1; hz = 20.0;              fade = (k - 0.5) / dz; }
    else                 { mode = 1;  hz = 20.0 * std::pow (1000.0, (k - 0.5 - dz) / edge); fade = 1.0; }
}

// ---------------------------------------------------------------- shapers
inline double tubeShape (double x, double t)
{
    if (t <= 0.0) return x;
    const double g = 1.0 + 4.0 * t, T = 0.6, x0 = T / g, ax = std::abs (x);
    double y;
    if (ax <= x0) y = g * ax;
    else { const double d = (1.0 - ax) / (1.0 - x0); y = 1.0 - (1.0 - T) * d * d; }
    return x < 0.0 ? -y : y;
}
inline double magShape (double x, double m)
{
    if (m <= 0.0) return x;
    const double g = 1.0 + 10.0 * m, T = 0.75, x0 = T / g, ax = std::abs (x);
    const double y = (ax <= x0) ? g * ax : 1.0 - (1.0 - T) * (1.0 - ax) / (1.0 - x0);
    return x < 0.0 ? -y : y;
}

// Tape-style saturation: unity gain for small x, bounded at +/-1/drive (never adds gain,
// so it's always safe inside a feedback loop).
inline double tapeSat (double x, double drive)
{
    const double d = std::max (drive, 1.0e-6);
    return std::tanh (x * d) / d;
}

// Soft-knee safety clip: untouched below `knee`, then rounds smoothly towards +/-1.
inline double softClip (double x, double knee = 0.7)
{
    const double ax = std::abs (x);
    if (ax <= knee) return x;
    const double y = knee + (1.0 - knee) * std::tanh ((ax - knee) / (1.0 - knee));
    return x < 0.0 ? -y : y;
}

// ---------------------------------------------------------------- Pulse envelope
inline double pulseCurve (double t)
{
    static const double X[5] = { 0.00, 0.24, 0.48, 0.72, 1.00 };
    static const double Y[5] = { 0.00, 0.343, 0.629, 0.886, 1.00 };
    t = std::min (std::max (t, 0.0), 1.0);
    int i = 0; while (i < 3 && t > X[i + 1]) ++i;
    const double x0 = X[i], x1 = X[i + 1], y0 = Y[i], y1 = Y[i + 1], h = x1 - x0;
    const double dk = (y1 - y0) / h;
    double m0 = (i == 0) ? dk : 0.5 * (dk + (Y[i] - Y[i - 1]) / (X[i] - X[i - 1]));
    double m1 = (i == 3) ? dk : 0.5 * (dk + (Y[i + 2] - Y[i + 1]) / (X[i + 2] - X[i + 1]));
    if (std::abs (dk) < 1.0e-12) { m0 = 0.0; m1 = 0.0; }
    else { const double a = m0 / dk, b = m1 / dk, s2 = a * a + b * b;
           if (s2 > 9.0) { const double sc = 3.0 / std::sqrt (s2); m0 = sc * a * dk; m1 = sc * b * dk; } }
    const double u = (t - x0) / h, u2 = u * u, u3 = u2 * u;
    return (2*u3-3*u2+1)*y0 + (u3-2*u2+u)*h*m0 + (-2*u3+3*u2)*y1 + (u3-u2)*h*m1;
}
inline double pulseGainAt (double phase, double amount, double rampFrac)
{
    const double floor = 1.0 - amount;
    rampFrac = std::min (std::max (rampFrac, 0.0), 0.25);
    if (rampFrac <= 0.0 || phase <= 1.0 - rampFrac)
    {
        const double u = rampFrac > 0.0 ? phase / (1.0 - rampFrac) : phase;
        return floor + (1.0 - floor) * pulseCurve (u);
    }
    const double f = (phase - (1.0 - rampFrac)) / rampFrac;
    return 1.0 + (floor - 1.0) * f;
}

// ---------------------------------------------------------------- helpers
struct Smoothed
{
    double v = 0.0, target = 0.0, c = 0.0;
    void reset (double sr, double timeSec, double value) { c = std::exp (-1.0 / (timeSec * sr)); v = target = value; }
    void set (double t) { target = t; }
    double next() { v = target + c * (v - target); return v; }
    bool settled() const { return std::abs (v - target) < 1.0e-7; }
    void snap (double t) { v = target = t; }
};

struct Biquad   // RBJ cookbook, direct form I, two channels of state
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double x1[2] {}, x2[2] {}, y1[2] {}, y2[2] {};
    void set (double nb0, double nb1, double nb2, double a0, double na1, double na2)
    { b0 = nb0 / a0; b1 = nb1 / a0; b2 = nb2 / a0; a1 = na1 / a0; a2 = na2 / a0; }
    void setLowpass (double f0, double Q, double sr)
    {
        const double w = 2.0 * M_PI * f0 / sr, cw = std::cos (w), al = std::sin (w) / (2.0 * Q), a0 = 1.0 + al;
        b0 = (1.0 - cw) * 0.5 / a0; b1 = (1.0 - cw) / a0; b2 = b0; a1 = -2.0 * cw / a0; a2 = (1.0 - al) / a0;
    }
    void setHighpass (double f0, double Q, double sr)
    {
        const double w = 2.0 * M_PI * f0 / sr, cw = std::cos (w), al = std::sin (w) / (2.0 * Q);
        set ((1.0 + cw) * 0.5, -(1.0 + cw), (1.0 + cw) * 0.5, 1.0 + al, -2.0 * cw, 1.0 - al);
    }
    void setPeak (double f0, double Q, double gainDb, double sr)
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * M_PI * f0 / sr, cw = std::cos (w), al = std::sin (w) / (2.0 * Q);
        set (1.0 + al * A, -2.0 * cw, 1.0 - al * A, 1.0 + al / A, -2.0 * cw, 1.0 - al / A);
    }
    void setShelf (bool high, double f0, double gainDb, double sr)   // shelf slope S = 1
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * M_PI * f0 / sr, cw = std::cos (w), sw = std::sin (w);
        const double al = sw / 2.0 * std::sqrt (2.0), sA = 2.0 * std::sqrt (A) * al;
        if (high) set (A * ((A + 1) + (A - 1) * cw + sA), -2 * A * ((A - 1) + (A + 1) * cw), A * ((A + 1) + (A - 1) * cw - sA),
                       (A + 1) - (A - 1) * cw + sA, 2 * ((A - 1) - (A + 1) * cw), (A + 1) - (A - 1) * cw - sA);
        else      set (A * ((A + 1) - (A - 1) * cw + sA), 2 * A * ((A - 1) - (A + 1) * cw), A * ((A + 1) - (A - 1) * cw - sA),
                       (A + 1) + (A - 1) * cw + sA, -2 * ((A - 1) + (A + 1) * cw), (A + 1) + (A - 1) * cw - sA);
    }
    inline double process (double x, int ch)
    {
        const double y = b0 * x + b1 * x1[ch] + b2 * x2[ch] - a1 * y1[ch] - a2 * y2[ch];
        x2[ch] = x1[ch]; x1[ch] = x; y2[ch] = y1[ch]; y1[ch] = y;
        return y;
    }
    void reset() { std::memset (x1, 0, sizeof x1); std::memset (x2, 0, sizeof x2); std::memset (y1, 0, sizeof y1); std::memset (y2, 0, sizeof y2); }
};

// Ring buffer: tap(d) = the sample written d samples ago (d >= 1).
struct Ring
{
    std::vector<float> buf; int size = 1, w = 0;
    void setSize (int n) { size = std::max (2, n); buf.assign ((size_t) size, 0.0f); w = 0; }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
    inline void write (float x) { buf[(size_t) w] = x; if (++w >= size) w = 0; }
    inline float tap (int d) const { int i = w - std::clamp (d, 1, size - 1); if (i < 0) i += size; return buf[(size_t) i]; }
    inline float tapFrac (double d) const
    {
        d = std::clamp (d, 1.0, (double) (size - 2));
        const int di = (int) d; const double fr = d - di;
        return (float) (tap (di) * (1.0 - fr) + tap (di + 1) * fr);
    }
};

// Lattice allpass on a ring: H(z) = (z^-N - g) / (1 - g z^-N)
struct AllpassRing
{
    Ring r; int len = 1;
    void setLen (int n, int margin = 64) { len = std::max (1, n); r.setSize (len + std::max (margin, 4)); }
    inline float process (float x, float g)
    {
        const float d = r.tap (len);
        const float w = x + g * d;
        r.write (w);
        return d - g * w;
    }
    inline float processMod (float x, float g, double offs)
    {
        const float d = r.tapFrac (len + offs);
        const float w = x + g * d;
        r.write (w);
        return d - g * w;
    }
};

// ---------------------------------------------------------------- space: plate reverb
// Jon Dattorro's plate topology (JAES 1997): predelay -> input band-limit -> four input
// diffusers -> a figure-of-eight tank of two halves, each with a modulated allpass,
// delays, damping and a second allpass; stereo out from fixed taps across the tank.
// Slow modulation on the tank allpasses (depth set per sample, 0 = clean) gives a lush,
// slightly chorused tail. Tone (dark/light) sets tank damping on the dark side plus a tilt EQ
// on the output. `size` scales every delay: the engine runs a full-size plate and a small one
// (size ~0.2) so the decay can go much shorter than one full-size tank pass allows.
class Plate
{
public:
    static constexpr double kMaxModScale = 2.5;   // headroom for the deepest modulation
    void prepare (double sampleRate, double size = 1.0, double predelaySec = 0.012)
    {
        sr = sampleRate; sc = sr / 29761.0 * size;
        auto L = [this] (int n) { return std::max (1, (int) std::lround (n * sc)); };
        preLen = std::max (1, (int) std::lround (predelaySec * sr));
        pre.setSize (std::max (L (450), preLen) + 8);
        const int din[4] = { 142, 107, 379, 277 };
        for (int i = 0; i < 4; ++i) diff[i].setLen (L (din[i]));
        exc = 18.0 * sr / 29761.0 * std::sqrt (size);   // base modulation depth in samples
        const int modRoom = (int) std::ceil (exc * kMaxModScale) + 16;
        mapL.setLen (L (672), modRoom); mapR.setLen (L (908), modRoom);
        d1L.setSize (L (4453) + 8); d1R.setSize (L (4217) + 8); len1L = L (4453); len1R = L (4217);
        apL.setLen (L (1800)); apR.setLen (L (2656));
        d2L.setSize (L (3720) + 8); d2R.setSize (L (3163) + 8); len2L = L (3720); len2R = L (3163);
        for (int i = 0; i < 7; ++i) { tL[i] = L (tapL[i]); tR[i] = L (tapR[i]); }
        setTone (0.5); reset();
    }
    void reset()
    {
        pre.clear(); for (auto& d : diff) d.r.clear();
        mapL.r.clear(); mapR.r.clear(); d1L.clear(); d1R.clear(); apL.r.clear(); apR.r.clear(); d2L.clear(); d2R.clear();
        bwState = dampL = dampR = 0.0f; lfo = 0.0; eqLo.reset(); eqHi.reset();
    }
    void setTone (double t)   // 0 dark .. 0.5 neutral .. 1 light
    {
        const double s = std::clamp ((t - 0.5) * 2.0, -1.0, 1.0);
        const double dark = std::max (0.0, -s), light = std::max (0.0, s);
        damping   = (float) (0.0005 + 0.55 * dark);
        bandwidth = (float) (0.9995 - 0.30 * dark);
        eqLo.setShelf (false, 300.0, 3.0 * dark - 7.0 * light, sr);
        eqHi.setShelf (true, 2800.0, -9.0 * dark + 6.0 * light, sr);
    }
    // decay: tank feedback coefficient (0 .. ~0.94); modScale: modulation depth (0 = none,
    // 1 = the classic depth). Output is level-normalised across the decay range.
    inline void process (float in, float decay, double modScale, float& outL, float& outR)
    {
        // predelay + input bandwidth + diffusion
        pre.write (in);
        float x = pre.tap (std::max (1, preLen));
        bwState += bandwidth * (x - bwState);
        x = bwState;
        x = diff[0].process (x, 0.75f); x = diff[1].process (x, 0.75f);
        x = diff[2].process (x, 0.625f); x = diff[3].process (x, 0.625f);

        lfo += 2.0 * M_PI * 0.6 / sr; if (lfo > 2.0 * M_PI) lfo -= 2.0 * M_PI;
        const double depth = exc * modScale;
        const double mL = depth * std::sin (lfo), mR = depth * std::sin (lfo * 1.38 + 1.9);

        const float fbL = d2R.tap (len2R), fbR = d2L.tap (len2L);
        // left half
        float a = mapL.processMod (x + decay * fbL, -0.70f, mL);
        float b = d1L.tap (len1L); d1L.write (a);
        dampL += (1.0f - damping) * (b - dampL);
        float c = apL.process (dampL * decay, 0.5f);
        d2L.write (c);
        // right half
        a = mapR.processMod (x + decay * fbR, -0.70f, mR);
        b = d1R.tap (len1R); d1R.write (a);
        dampR += (1.0f - damping) * (b - dampR);
        c = apR.process (dampR * decay, 0.5f);
        d2R.write (c);

        // output taps (Dattorro's table)
        float yl =  d1R.tap (tL[0]) + d1R.tap (tL[1]) - apR.r.tap (tL[2]) + d2R.tap (tL[3])
                  - d1L.tap (tL[4]) - apL.r.tap (tL[5]) - d2L.tap (tL[6]);
        float yr =  d1L.tap (tR[0]) + d1L.tap (tR[1]) - apL.r.tap (tR[2]) + d2L.tap (tR[3])
                  - d1R.tap (tR[4]) - apR.r.tap (tR[5]) - d2R.tap (tR[6]);
        // energy in the tank grows roughly as 1 / (1 - decay^2): normalise it out so decay
        // changes tail length, not loudness
        const float norm = 0.6f * std::sqrt (std::max (1.0f - decay * decay, 0.02f));
        outL = (float) eqHi.process (eqLo.process (yl * norm, 0), 0);
        outR = (float) eqHi.process (eqLo.process (yr * norm, 1), 1);
    }
private:
    static constexpr int tapL[7] = { 266, 2974, 1913, 1996, 1990, 187, 1066 };
    static constexpr int tapR[7] = { 353, 3627, 1228, 2673, 2111, 335, 121 };
    double sr = 48000.0, sc = 1.0, exc = 16.0, lfo = 0.0;
    Ring pre; int preLen = 1;
    AllpassRing diff[4], mapL, mapR, apL, apR;
    Ring d1L, d1R, d2L, d2R; int len1L = 1, len1R = 1, len2L = 1, len2R = 1;
    int tL[7] {}, tR[7] {};
    float bwState = 0, dampL = 0, dampR = 0, damping = 0.0005f, bandwidth = 0.9995f;
    Biquad eqLo, eqHi;
};

// ---------------------------------------------------------------- echo: tape delay line
// One "tape" path: a delay line read with wow and flutter, then a narrow band (high-pass,
// low-pass, a mid bump) and tape saturation on every pass - Space Echo-ish: mid-forward,
// rolled off at both ends, and grittier as the repeats build.
struct TapePath
{
    Ring line[2]; Biquad hp, lp, pk;
    // One shared wow/flutter LFO for both channels, so the wobble moves both sides together.
    // The stereo width comes from a fixed time offset on the right channel instead (static).
    double wow = 0.0, flut = 0.0, mod = 0.0, offsetSec[2] { 0.0, 0.0 };   // mod = current offset in samples
    double sr = 48000.0, wowHz = 0.22, wowDepth = 0.0035, flutHz = 5.3, flutDepth = 0.00012;
    void prepare (double sampleRate, double maxSeconds, double hpHz, double lpHz, double pkHz, double pkDb)
    {
        sr = sampleRate;
        for (auto& l : line) l.setSize ((int) std::lround (sr * maxSeconds) + 16);
        hp.setHighpass (hpHz, 0.707, sr); lp.setLowpass (lpHz, 0.707, sr); pk.setPeak (pkHz, 0.9, pkDb, sr);
        reset();
    }
    void reset() { for (auto& l : line) l.clear(); hp.reset(); lp.reset(); pk.reset(); }
};

// Reverb high-pass: a fixed 200 Hz, always in circuit, so the tail never builds low-end mud.
constexpr double kRevHighpassHz = 200.0;
// Reverb low-pass: a fixed 14 kHz, 24 dB/oct (4th-order Butterworth), always in circuit, so
// nothing fizzy reaches the tail even with Tone fully light.
constexpr double kRevLowpassHz = 14000.0;

// ---------------------------------------------------------------- compress: two characters
// One Amount knob drives the signal into a fixed threshold (like an LA-2A's Peak Reduction or
// an 1176's Input), with built-in makeup. Over the last 20% of the knob a brickwall stage ramps
// in on top (instant attack, ceiling closing down to 1.5 dB over the compressed level), so the
// top of the knob slams like a limiter in both modes.
//   smooth (LA-2A style, optical): RMS detector, wide soft knee, ~10 ms attack, two-stage
//          release (fast for short peaks, slow after sustained compression), gentle ratio.
//   punchy (1176 style, FET): peak detector, hard knee, attack at the slow end of an 1176
//          (0.8 ms, faster towards "all buttons in" at the top), fast release, steep ratio and
//          a little FET grit as it works harder.

// slope k(amount): above threshold the output moves (1 - k) dB per dB, so ratio ~ 1 / (1 - k)
inline double compRatioK (bool fet, double a)
{
    static const double A[]  = { 0.0, 0.30, 0.50, 0.80, 0.90, 1.00 };
    static const double KS[] = { 0.0, 0.20, 0.45, 0.67, 0.88, 0.98 };    // smooth: 1.25, 1.8, 3, 8, 50:1
    static const double KF[] = { 0.0, 0.30, 0.75, 0.92, 0.96, 0.995 };   // punchy: 1.4, 4, 12, 25, 200:1
    const double* K = fet ? KF : KS;
    if (a <= 0.0) return 0.0;
    for (int i = 1; i < 6; ++i)
        if (a <= A[i]) { const double f = (a - A[i - 1]) / (A[i] - A[i - 1]); return K[i - 1] + f * (K[i] - K[i - 1]); }
    return K[5];
}

class CompCharacter
{
public:
    void prepare (double sampleRate, bool isFet)
    {
        sr = sampleRate; fet = isFet;
        if (fet) { detA = co (0.0003); detR = co (0.008); }   // peak follower
        else     { detA = detR = co (0.010); }                 // 10 ms RMS window
        slowA = co (0.8); slowR = co (1.5);                    // opto "memory" cell
        limPkRel = co (fet ? 0.005 : 0.010); limSlowA = co (0.030);
        reset();
    }
    void reset() { env = grFast = grSlow = limEnv = limSlow = pkF = 0.0; gain = 1.0; lastGr = 0.0; }

    // everything that depends on the Amount knob (only called while it moves)
    void setAmount (double a, double threshold)
    {
        a = std::clamp (a, 0.0, 1.0);
        T = threshold; Tdb = 20.0 * std::log10 (T);
        g0 = compPreGain (a); k = compRatioK (fet, a);
        L = std::clamp ((a - 0.8) / 0.2, 0.0, 1.0);             // brickwall stage, 80 -> 100%
        knee = fet ? 2.0 : 12.0 - 9.0 * L;                      // opto knee narrows as it turns limiter
        kneeStart = dbToGain (Tdb - 0.5 * knee);
        const double a3 = a * a * a;
        if (fet) { att = co (0.0008 - 0.00065 * L); rel = co (0.060 + 0.080 * a3); limRel = co (0.050); }
        else     { att = co (0.010 - 0.0095 * L);   rel = co (0.060);              limRel = co (0.150); }
        ceiling = T * dbToGain (1.5 + 22.5 * (1.0 - L) * (1.0 - L));
        grit = fet ? 0.25 + 0.50 * L : 0.0;
        satDrive = 1.0 / (2.0 * T);
        // static makeup: bring a steady -12 dBFS sine back to its own level, plus a little extra
        // that grows towards the top (ramped in over the first 5% so zero is exactly unity)
        const double ref = 0.25, x = g0 * ref;
        const double lvl = fet ? x : x * 0.70710678;            // what each detector sees for a sine
        double out = x * dbToGain (-staticGr (lvl));
        out = std::min (out, ceiling);
        const double boostDb = std::clamp (a / 0.05, 0.0, 1.0) * (1.0 + 2.5 * a * a) + (fet ? 0.0 : smoothTrimDb (a));
        makeup = std::clamp (ref / std::max (out, 1.0e-9) * dbToGain (boostDb), 0.25, 4.0);
    }

    // in: the (crushed) signal; out: compressed + makeup, before the shared safety clip
    inline void process (const double* in, double* out, int numCh)
    {
        double pk = 0.0, pw = 0.0;
        for (int c = 0; c < numCh; ++c) { const double x = g0 * in[c]; pk = std::max (pk, std::abs (x)); pw = std::max (pw, x * x); }
        double level;
        if (fet) { env = pk + (pk > env ? detA : detR) * (env - pk); level = env; }
        else
        {
            env = pw + detA * (env - pw); level = std::sqrt (env);
            if (L > 0.0)   // limit mode: a fast peak sense joins the RMS detector (same level on a steady sine)
            {
                pkF = pk > pkF ? pk : pk + limPkRel * (pkF - pk);
                level = std::max (level, L * pkF * 0.70710678);
            }
        }

        const double target = level > kneeStart ? staticGr (level) : 0.0;   // dB of gain reduction
        grFast = target > grFast ? target + att * (grFast - target) : target + rel * (grFast - target);
        double gr = grFast;
        if (! fet)   // two-stage release: after sustained compression half of it lets go slowly
        {
            grSlow = target > grSlow ? target + slowA * (grSlow - target) : target + slowR * (grSlow - target);
            gr = std::max (gr, 0.5 * grSlow);
        }
        lastGr = gr;
        const double G = gr > 1.0e-9 ? std::exp (-gr * kNeperPerDb) : 1.0;

        // brickwall stage: instant attack on a short peak follower; a brief overshoot (the moment
        // before the compressor catches a new hit) lets go fast, while sustained over-level
        // charges a slower stage, so the limiter never leaves a hole after a transient
        double lim = 1.0;
        if (L > 0.0)
        {
            // follow where the compressor is heading (its static curve on the current peak), not
            // where it lags, so a late compressor can't trick the limiter into a deep clamp
            const double pp = pk * std::exp (-staticGr (fet ? pk : pk * 0.70710678) * kNeperPerDb);
            limEnv = pp > limEnv ? pp : pp + limPkRel * (limEnv - pp);
            const double over = limEnv > ceiling ? kDbPerNeper * std::log (limEnv / ceiling) : 0.0;
            limSlow = over > limSlow ? over + limSlowA * (limSlow - over) : over + limRel * (limSlow - over);
            const double lr = std::max (over, limSlow);
            if (lr > 1.0e-9) lim = std::exp (-lr * kNeperPerDb);
        }
        else limEnv = limSlow = 0.0;
        gain = G * lim;

        const double gg = fet ? grit * std::min (gr / 12.0, 1.0) : 0.0;
        for (int c = 0; c < numCh; ++c)
        {
            double y = g0 * in[c] * gain;
            if (gg > 0.0) y += gg * (std::tanh (y * satDrive) / satDrive - y);   // FET grit
            out[c] = y * makeup;
        }
    }

    double gain = 1.0, lastGr = 0.0;

private:
    static constexpr double kDbPerNeper = 8.685889638065037, kNeperPerDb = 0.11512925464970229;   // 20/ln10, ln10/20
    double co (double sec) const { return std::exp (-1.0 / (std::max (sec, 1.0e-6) * sr)); }
    double staticGr (double level) const   // soft-knee gain computer, dB of reduction
    {
        if (k <= 0.0 || level <= 0.0) return 0.0;
        const double over = kDbPerNeper * std::log (level) - Tdb;
        if (2.0 * over <= -knee) return 0.0;
        if (2.0 * over < knee) { const double q = over + 0.5 * knee; return k * q * q / (2.0 * knee); }
        return k * over;
    }
    // smooth's makeup correction so it level-matches punchy on music (measured on vocal and drums;
    // the opto release lets more level through in the 80-95% zone)
    static double smoothTrimDb (double a)
    {
        static const double A[] = { 0.0, 0.70, 0.80, 0.90, 1.00 };
        static const double D[] = { 0.0, 0.00, -0.8, -2.2, -1.0 };
        for (int i = 1; i < 5; ++i)
            if (a <= A[i]) { const double f = (a - A[i - 1]) / (A[i] - A[i - 1]); return D[i - 1] + f * (D[i] - D[i - 1]); }
        return D[4];
    }
    bool fet = false;
    double sr = 48000.0, detA = 0, detR = 0, slowA = 0, slowR = 0, att = 0, rel = 0, limRel = 0, limPkRel = 0, limSlowA = 0;
    double T = 0.12, Tdb = -18.4, g0 = 1.0, k = 0.0, L = 0.0, knee = 12.0, kneeStart = 0.0, ceiling = 1.0;
    double grit = 0.0, satDrive = 1.0, makeup = 1.0;
    double env = 0.0, grFast = 0.0, grSlow = 0.0, limEnv = 0.0, limSlow = 0.0, pkF = 0.0;
};

// ---------------------------------------------------------------- engine
class Engine
{
public:
    void prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate;
        (void) maxBlock;
        const Params p;
        sCut.reset (sr, 0.02, p.cutoff); sRes.reset (sr, 0.02, p.resonance);
        sTube.reset (sr, 0.01, p.tube); sMag.reset (sr, 0.01, p.mag);
        sAmt.reset (sr, 0.02, p.amount); sMix.reset (sr, 0.02, p.mix);
        sPulseAmt.reset (sr, 0.02, p.pulseAmount);
        sInTrim.reset (sr, 0.02, p.inTrimDb); sOutTrim.reset (sr, 0.02, p.outTrimDb);
        sRevAmt.reset (sr, 0.02, p.reverbAmount); sRevDecay.reset (sr, 0.05, p.reverbDecay); sRevTone.reset (sr, 0.03, p.reverbTone);
        sSlapAmt.reset (sr, 0.02, p.delaySlap); sDelAmt.reset (sr, 0.02, p.delayAmount);
        sWidth.reset (sr, 0.02, p.width);
        for (auto* s : { &xDist, &xFilt, &xComp, &xPower, &xRev, &xDel, &xAuto, &xLink, &xPulse }) s->reset (sr, 0.004, 1.0);
        xPunch.reset (sr, 0.01, 0.0);
        xOrder.reset (sr, 0.001, 1.0);
        xFilterOrder.reset (sr, 0.001, 1.0);
        pulseSlew = std::exp (-1.0 / (0.0003 * sr));

        setProtector (0.7115, 0.0256, 0.0478, 6.63);
        compS.prepare (sr, false); compP.prepare (sr, true); cAmt = -1.0;
        pulseRampSeconds = 0.001;
        distEnvCoef = std::exp (-1.0 / (0.15 * sr));

        plate.prepare (sr, 1.0, 0.012);
        plateS.prepare (sr, kSmallPlate, 0.004);
        for (auto& l : chorusLine) l.setSize ((int) std::lround (0.04 * sr) + 8);
        xSpaceMod.reset (sr, 0.15, 0.0);
        chPh1 = chPh2 = 0.0; plateIdle = plateSIdle = false; lastDecayKnob = -1.0;
        revHp.setHighpass (kRevHighpassHz, 0.707, sr);
        revLp.setLowpass  (std::min (kRevLowpassHz, 0.45 * sr), 0.5412, sr);   // Butterworth pair
        revLp2.setLowpass (std::min (kRevLowpassHz, 0.45 * sr), 1.3066, sr);
        slap.prepare (sr, 0.5, 300.0, 3800.0, 1200.0, 2.0);
        slap.wowHz = 0.18; slap.wowDepth = 0.0008; slap.flutHz = 6.1; slap.flutDepth = 0.00010;
        slap.offsetSec[1] = 0.0012;   // fixed 1.2 ms on the right: static stereo spread
        echo.prepare (sr, 6.5, 260.0, 4000.0, 1100.0, 1.0);
        echo.offsetSec[1] = 0.0030;   // fixed 3 ms on the right: static stereo spread
        syncTarget = syncCur = syncNext = syncSecondsFor (2, 120.0) * sr; syncX = 0.0; syncFading = false;
        syncXStep = 1.0 / (0.03 * sr); syncGlideK = 1.0 - std::exp (-1.0 / (0.1 * sr));
        reset();
    }

    void reset()
    {
        filt.reset(); protEnv = 0.0; protGain = 1.0; protSlope = 0.0; compGain = 1.0; pulseGain = 1.0; compS.reset(); compP.reset();
        cAmt = -1.0; cachedCut = 1.0e9;
        coefCounter = 0; filterMode = 0; updateFilter (true);
        hostPpq = 0.0; freeRunPpq = 0.0; hostBpm = 120.0; hostPlaying = false;
        distInEnv = distOutEnv = 1.0e-6;
        plate.reset(); plateS.reset(); for (auto& l : chorusLine) l.clear(); slap.reset(); echo.reset(); revHp.reset(); revLp.reset(); revLp2.reset();
        lastDecayKnob = -1.0;
        filtIdle = false; softenGain = 1.0; pulseGain = 1.0;
        cInDb = cOutDb = cLinkDb = 1.0e9; cAmt = -1.0; lastTone = -1.0;   // force the caches to refresh
    }

    void setHostTransport (bool isPlaying, double ppqPosition, double bpm)
    {
        if (bpm > 1.0) hostBpm = bpm;
        if (isPlaying && ppqPosition >= 0.0) { hostPpq = ppqPosition; freeRunPpq = ppqPosition; }
        hostPlaying = isPlaying;
    }

    void process (float* const* ch, int numCh, int n, const Params& p)
    {
        numCh = std::min (numCh, 2);
        if (numCh <= 0 || n <= 0) return;   // nothing to do (and avoids dividing by zero channels)
        setTargets (p);

        if (! p.power && xPower.settled() && xPower.v < 1.0e-9)
        {
            if (! bypassed) { plate.reset(); plateS.reset(); for (auto& l : chorusLine) l.clear(); slap.reset(); echo.reset(); revHp.reset(); revLp.reset(); revLp2.reset(); bypassed = true; }
            filt.reset(); protGain = 1.0; protSlope = 0.0; protEnv = 0.0; compGain = 1.0; compS.reset(); compP.reset(); pulseGain = 1.0;
            return;
        }
        bypassed = false;


        const double cycleQN = pulseRateInBars (p.pulseRate) * 4.0;
        const double qnPerSample = hostBpm / (60.0 * sr);
        const double cycleSeconds = qnPerSample > 1.0e-12 ? (cycleQN / qnPerSample) / sr : 1.0;
        const double rampFrac = cycleSeconds > 1.0e-9 ? pulseRampSeconds / cycleSeconds : 0.0;
        double ppq = hostPlaying ? hostPpq : freeRunPpq;

        for (int i = 0; i < n; ++i)
        {
            sCut.next(); sRes.next(); sRevTone.next();
            if (++coefCounter >= 16) { coefCounter = 0; updateFilter (false); updateTone (false); updateDecay (false); if (xAuto.v > 1.0e-12) updateSoften(); }
            const double tube = sTube.next(), mag = sMag.next(), amt = sAmt.next(), pulseAmt = sPulseAmt.next();
            const double mix = sMix.next(), width = sWidth.next();
            const double kPow = xPower.next(), kDist = xDist.next(), kFilt = xFilt.next(), kComp = xComp.next();
            const double kAuto = xAuto.next(), kLink = xLink.next(), kPulse = xPulse.next(), kPunch = xPunch.next();
            advanceSync();
            DazeIn dz { xRev.next(), xDel.next(), xSpaceMod.next(), sRevAmt.next(), sRevDecay.next(), sSlapAmt.next(), sDelAmt.next(),
                        syncCur, syncNext, syncFading ? syncX : 0.0 };

            // trims: dB -> gain only recomputed while a trim is actually moving
            const double inDb = sInTrim.next(), outDb = sOutTrim.next();
            if (std::abs (inDb - cInDb) > 1.0e-9)   { cInDb = inDb; cInGain = dbToGain (inDb); }
            if (std::abs (outDb - cOutDb) > 1.0e-9) { cOutDb = outDb; cOutGain = dbToGain (outDb); }
            const double linkDb = kLink * inDb;
            if (std::abs (linkDb - cLinkDb) > 1.0e-9) { cLinkDb = linkDb; cLinkGain = dbToGain (-linkDb); }

            // crush <-> daze order: a very short blend to the dry signal while the order swaps,
            // so automating the switch never clicks
            if (p.dazeFirst != dazeFirstNow)
            {
                xOrder.set (0.0);
                if (xOrder.v < 1.0e-3) { dazeFirstNow = p.dazeFirst; xOrder.set (1.0); }
            }
            else xOrder.set (1.0);
            // Blend briefly to dry, swap the filter position at the quiet point, then fade back.
            if (p.filterPre != filterPreNow)
            {
                int mode; double hz, fade; readFilterSetting (mode, hz, fade);
                if (kFilt * fade < 1.0e-9)
                { filterPreNow = p.filterPre; xFilterOrder.snap (1.0); }
                else xFilterOrder.set (0.0);
                if (xFilterOrder.v < 1.0e-3)
                {
                    filterPreNow = p.filterPre; xFilterOrder.set (1.0);
                    filt.reset(); protGain = 1.0; protSlope = protEnv = 0.0;
                }
            }
            else xFilterOrder.set (1.0);
            const double kOrd = xOrder.next() * xFilterOrder.next();

            double v[2] = { 0, 0 }, d[2] = { 0, 0 };
            for (int c = 0; c < numCh; ++c) { d[c] = ch[c][i]; v[c] = d[c] * cInGain; }
            if (numCh == 1) v[1] = v[0];

            if (dazeFirstNow) processDaze (v, numCh, dz);

            // ---------------- CRUSH
            if (filterPreNow) processFilter (v, numCh, kFilt);

            // 2. distortion: mag -> tube, with level envelopes either side for soften
            {
                double sqIn = 0.0;
                for (int c = 0; c < numCh; ++c) sqIn += v[c] * v[c];
                if (kDist > 1.0e-12)
                    for (int c = 0; c < numCh; ++c)
                        v[c] = kDist * tubeShape (magShape (v[c], mag), tube) + (1.0 - kDist) * v[c];
                double sqOut = 0.0;
                for (int c = 0; c < numCh; ++c) sqOut += v[c] * v[c];
                const double invCh = numCh == 2 ? 0.5 : 1.0;
                distInEnv  = sqIn * invCh  + distEnvCoef * (distInEnv - sqIn * invCh);
                distOutEnv = sqOut * invCh + distEnvCoef * (distOutEnv - sqOut * invCh);
            }

            if (! filterPreNow) processFilter (v, numCh, kFilt);

            // Treat bypass fade residues below -240 dB as fully off, so state resets
            // without adding a branch to every parameter smoother.
            // 3. compressor: smooth (LA-2A style) and punchy (1176 style) both run, so switching
            //    between them is a click-free 10 ms crossfade; then the shared soft safety clip
            if (kComp > 1.0e-12)
            {
                if (std::abs (amt - cAmt) > 1.0e-9) { cAmt = amt; compS.setAmount (amt, compThresh); compP.setAmount (amt, compThresh); }
                double ys[2] = { 0, 0 }, yp[2] = { 0, 0 };
                compS.process (v, ys, numCh);
                compP.process (v, yp, numCh);
                compGain = compS.gain + kPunch * (compP.gain - compS.gain);
                for (int c = 0; c < numCh; ++c)
                    v[c] = kComp * softClip (ys[c] + kPunch * (yp[c] - ys[c])) + (1.0 - kComp) * v[c];
            }
            else { compGain = 1.0; compS.reset(); compP.reset(); }

            // 4. pulse: on/off crossfade plus a 0.3 ms slew, so toggling it or changing the rate
            //    (which jumps the phase) never clicks
            {
                double pg = 1.0;
                if (kPulse > 0.0 && pulseAmt > 0.0)
                {
                    const double phase = std::fmod (std::max (ppq, 0.0), cycleQN) / cycleQN;
                    pg = 1.0 + kPulse * (pulseGainAt (phase, pulseAmt, rampFrac) - 1.0);
                }
                pulseGain = pg + pulseSlew * (pulseGain - pg);
                if (pulseGain < 0.999999 || pulseGain > 1.000001)
                    for (int c = 0; c < numCh; ++c) v[c] *= pulseGain;
            }
            ppq += qnPerSample;

            // 5. soften: makeup for the loudness tube/mag measurably added, minus 2.5 dB of punch
            //    (the gain itself is updated every 16 samples from the 150 ms envelopes)
            if (kAuto > 1.0e-12)
            {
                const double g = 1.0 - kAuto * (1.0 - softenGain);
                for (int c = 0; c < numCh; ++c) v[c] *= g;
            }

            if (! dazeFirstNow) processDaze (v, numCh, dz);

            // ---------------- MASTER: clip, link compensation (wet only), mix, width, out trim
            double o[2] = { 0, 0 };
            for (int c = 0; c < numCh; ++c)
            {
                const double wet = std::clamp (v[c], -0.9999, 0.9999) * cLinkGain;
                const double mixed = mix * wet + (1.0 - mix) * d[c];
                o[c] = kOrd * mixed + (1.0 - kOrd) * d[c];
            }
            if (numCh == 2 && std::abs (width - 1.0) > 1.0e-6)
            {
                // widths above 100% can push peaks past full scale; round those off softly
                const double m = 0.5 * (o[0] + o[1]), s = 0.5 * (o[0] - o[1]) * width;
                o[0] = softClip (m + s, 0.9); o[1] = softClip (m - s, 0.9);
            }
            for (int c = 0; c < numCh; ++c)
                ch[c][i] = (float) (kPow * cOutGain * o[c] + (1.0 - kPow) * d[c]);
        }
        if (hostPlaying) hostPpq = ppq; else freeRunPpq = ppq;
    }

    void snapTo (const Params& p)
    {
        setTargets (p);
        for (auto* s : { &sCut, &sRes, &sTube, &sMag, &sAmt, &sMix, &sPulseAmt, &sInTrim, &sOutTrim, &sRevAmt, &sRevDecay,
                         &sRevTone, &sSlapAmt, &sDelAmt, &sWidth, &xPower, &xDist, &xFilt, &xComp, &xRev, &xDel, &xAuto, &xLink,
                         &xPulse, &xPunch, &xSpaceMod })
            s->v = s->target;
        syncCur = syncNext = syncTarget; syncX = 0.0; syncFading = false;
        dazeFirstNow = p.dazeFirst; xOrder.snap (1.0);
        filterPreNow = p.filterPre; xFilterOrder.snap (1.0);
        pulseGain = 1.0;
        updateTone (true);
        updateDecay (true);
        updateFilter (true);
    }

    void setProtector (double thresh, double detTau, double attTau, double recoverySec)
    {
        protThresh = thresh;
        protDet = std::exp (-1.0 / (detTau * sr));
        protAtt = attTau > 0.0 ? std::exp (-1.0 / (attTau * sr)) : 0.0;
        protRecSamples = recoverySec * sr;
    }

    double getCompGain() const { return compGain; }
    double getProtectorGain() const { return protGain; }
    double getPulseGain() const { return pulseGain; }

private:
    struct DazeIn { double kRev, kDel, kMod, revAmt, revDecay, slapAmt, delAmt, syncA, syncB, syncX; };

    void readFilterSetting (int& mode, double& hz, double& fade)
    {
        if (sCut.v != cachedCut)
        {
            cachedCut = sCut.v;
            filterSetting (cachedCut, cachedMode, cachedHz, cachedFade);
        }
        mode = cachedMode; hz = cachedHz; fade = cachedFade;
    }

    void processFilter (double* v, int numCh, double kFilt)
    {
        if (kFilt <= 1.0e-12)
        {
            if (! filtIdle) { filt.reset(); protGain = 1.0; protSlope = protEnv = 0.0; filtIdle = true; }
            return;
        }
        int mode; double hz, fade;
        readFilterSetting (mode, hz, fade);
        const double fb = kFilt * fade;
        if (fb > 0.0 && mode != 0)
        {
            filtIdle = false;
            double o[2] = { 0, 0 }, sq = 0.0;
            for (int c = 0; c < numCh; ++c) { o[c] = filt.process (v[c], c) * protGain; sq = std::max (sq, o[c] * o[c]); }
            protEnv = sq + protDet * (protEnv - sq);
            const double lvl = std::sqrt (protEnv);
            if (lvl > protThresh)
            {
                const double gt = protGain * protThresh / lvl;
                protGain = gt + protAtt * (protGain - gt);
                protSlope = (1.0 - protGain) / protRecSamples;
            }
            else protGain = std::min (1.0, protGain + protSlope);
            for (int c = 0; c < numCh; ++c) v[c] = fb * o[c] + (1.0 - fb) * v[c];
        }
        else if (! filtIdle) { filt.reset(); protGain = 1.0; protSlope = 0.0; protEnv = 0.0; filtIdle = true; }
    }

    void setTargets (const Params& p)
    {
        sCut.set (p.cutoff); sRes.set (p.resonance); sTube.set (p.tube); sMag.set (p.mag);
        sAmt.set (p.amount); sMix.set (p.mix); sPulseAmt.set (p.pulseAmount);
        sInTrim.set (p.inTrimDb); sOutTrim.set (p.outTrimDb);
        sRevAmt.set (p.reverbAmount); sRevDecay.set (p.reverbDecay); sRevTone.set (p.reverbTone);
        xSpaceMod.set (p.spaceMod ? 1.0 : 0.0);
        sSlapAmt.set (p.delaySlap); sDelAmt.set (p.delayAmount); sWidth.set (std::clamp (p.width, 0.0f, 4.0f));
        xPower.set (p.power ? 1.0 : 0.0); xDist.set (p.distOn ? 1.0 : 0.0);
        xFilt.set (p.filterOn ? 1.0 : 0.0); xComp.set (p.compOn ? 1.0 : 0.0);
        xRev.set (p.reverbOn ? 1.0 : 0.0); xDel.set (p.delayOn ? 1.0 : 0.0);
        xAuto.set (p.autoGain ? 1.0 : 0.0); xLink.set (p.trimLink ? 1.0 : 0.0); xPulse.set (p.pulseOn ? 1.0 : 0.0);
        xPunch.set (p.punch ? 1.0 : 0.0);
        syncTarget = syncSecondsFor (p.delayRate, hostBpm) * sr;
    }

    // decay knob -> reverb time -> tank coefficients for both plates and their crossfade
    // (small plate alone below 0.6 s, full-size plate alone above 1.2 s, equal-power between)
    void updateDecay (bool force)
    {
        if (! force && std::abs (sRevDecay.v - lastDecayKnob) < 1.0e-7 && std::abs (xSpaceMod.v - lastModForDecay) < 1.0e-4) return;
        lastDecayKnob = sRevDecay.v; lastModForDecay = xSpaceMod.v;
        const double t = spaceDecaySeconds (lastDecayKnob);
        // mod's tank modulation shortens long tails (measured); ask the tank for a little more
        const double tTank = t * (1.0 + lastModForDecay * 0.075 * std::max (0.0, std::log2 (t)));
        gBig = plateCoefForSeconds (tTank); gSmall = plateCoefForSeconds (tTank / kSmallPlate);
        const double u = std::clamp (std::log (t / 0.6) / std::log (2.0), 0.0, 1.0), w = u * u * (3.0 - 2.0 * u);
        aBig = std::sqrt (w); aSmall = std::sqrt (1.0 - w);
    }

    void updateTone (bool force)
    {
        if (! force && std::abs (sRevTone.v - lastTone) < 1.0e-7) return;
        lastTone = sRevTone.v; plate.setTone (lastTone); plateS.setTone (lastTone);
    }

    // soften gain from the level envelopes either side of the distortion (power domain)
    void updateSoften()
    {
        const double addedDb = std::clamp (10.0 * std::log10 (std::max (distOutEnv, 1.0e-12) / std::max (distInEnv, 1.0e-12)), 0.0, 30.0);
        softenGain = dbToGain (-std::max (0.0, addedDb - autoGainPunchDb));
    }

    void updateFilter (bool force)
    {
        const double c = sCut.v, r = sRes.v;
        if (! force && std::abs (c - lastCut) < 1.0e-12 && std::abs (r - lastRes) < 1.0e-12) return;
        lastCut = c; lastRes = r;
        int mode; double hz, fade;
        filterSetting (c, mode, hz, fade);
        if (mode != filterMode) { filt.reset(); filterMode = mode; }
        if (mode == 0) return;
        const double f0 = std::min (hz, 0.45 * sr);
        if (mode < 0) filt.setLowpass (f0, resonanceQ (r), sr);
        else          filt.setHighpass (f0, resonanceQ (r), sr);
    }

    static double syncSecondsFor (int rateIdx, double bpm)
    {
        const double quarterSec = 60.0 / std::max (bpm, 20.0);
        return std::min (pulseRateInBars (rateIdx) * 4.0 * quarterSec, 6.0);
    }

    // Advance a tape's shared wow/flutter LFO once per sample (both channels read the same phase).
    inline void tickTape (TapePath& t)
    {
        t.wow += 2.0 * M_PI * t.wowHz / sr;   if (t.wow > 2.0 * M_PI) t.wow -= 2.0 * M_PI;
        t.flut += 2.0 * M_PI * t.flutHz / sr; if (t.flut > 2.0 * M_PI) t.flut -= 2.0 * M_PI;
        t.mod = (t.wowDepth * std::sin (t.wow) + t.flutDepth * std::sin (t.flut)) * sr;
    }

    // Echo time: a big change (a new Rate, or a jump in tempo) crossfades between the old and new
    // tape positions over 30 ms instead of sweeping the read head (which chirps); small tempo
    // drift just glides.
    void advanceSync()
    {
        if (syncFading)
        {
            syncX += syncXStep;
            if (syncX >= 1.0) { syncCur = syncNext; syncX = 0.0; syncFading = false; }
        }
        else
        {
            const double diff = syncTarget - syncCur;
            if (std::abs (diff) > 0.02 * syncCur) { syncNext = syncTarget; syncX = 0.0; syncFading = true; }
            else syncCur += diff * syncGlideK;
        }
    }

    // One pass of a tape path: returns the coloured repeat and writes input + feedback.
    // delay2 / x2: a second read position blended in by x2 (used while the echo time crossfades).
    inline float tapeStep (TapePath& t, int c, float in, double delaySamples, double feedback, double drive,
                           double delay2 = 0.0, double x2 = 0.0)
    {
        const double off = t.offsetSec[c] * sr + t.mod;
        float y = t.line[c].tapFrac (std::max (2.0, delaySamples + off));
        if (x2 > 0.0) y += (float) x2 * (t.line[c].tapFrac (std::max (2.0, delay2 + off)) - y);
        y = (float) t.pk.process (t.lp.process (t.hp.process (y, c), c), c);
        y = (float) tapeSat (y, drive);
        t.line[c].write (in + (float) feedback * y);
        return y;
    }

    // DAZE: space + echo, added on top of the signal (each fed through its own on/off fade,
    // so switching one off lets its tail ring out instead of cutting).
    void processDaze (double v[2], int numCh, const DazeIn& z)
    {
        // The plate and tape lines run every sample even when switched off (their input fades
        // to zero), so a tail rings out instead of cutting, and nothing replays stale audio when
        // they're switched back on.
        double rev[2] = { 0, 0 }, del[2] = { 0, 0 };
        {
            const float in = (float) (z.kRev * 0.5 * (v[0] + (numCh > 1 ? v[1] : v[0])));
            // full-size and small plates, each only running while it's part of the sound (an
            // unused plate is cleared, so it never replays old audio when it comes back in)
            const double modScale = kSpaceModTank * z.kMod;
            float l = 0.0f, r = 0.0f;
            if (aBig > 1.0e-6)
            { float bl, br; plate.process (in, (float) gBig, modScale, bl, br); l += (float) aBig * bl; r += (float) aBig * br; plateIdle = false; }
            else if (! plateIdle) { plate.reset(); plateIdle = true; }
            if (aSmall > 1.0e-6)
            { float sl, srr; plateS.process (in, (float) gSmall, modScale, sl, srr); l += (float) aSmall * sl; r += (float) aSmall * srr; plateSIdle = false; }
            else if (! plateSIdle) { plateS.reset(); plateSIdle = true; }
            // fixed 200 Hz high-pass and 14 kHz low-pass on the wet signal
            double hl = revLp2.process (revLp.process (revHp.process (l, 0), 0), 0);
            double hr = revLp2.process (revLp.process (revHp.process (r, 1), 1), 1);
            // mod: a slow two-voice stereo chorus on the reverb, on top of the tank modulation
            chorusLine[0].write ((float) hl); chorusLine[1].write ((float) hr);
            chPh1 += 2.0 * M_PI * 0.61 / sr; if (chPh1 > 2.0 * M_PI) chPh1 -= 2.0 * M_PI;
            chPh2 += 2.0 * M_PI * 0.93 / sr; if (chPh2 > 2.0 * M_PI) chPh2 -= 2.0 * M_PI;
            if (z.kMod > 1.0e-6)
            {
                double* h[2] = { &hl, &hr };
                for (int c = 0; c < 2; ++c)
                {
                    const double off = c == 0 ? 0.0 : 0.5 * M_PI;
                    const double d1 = (0.012 + 0.00246 * std::sin (chPh1 + off)) * sr;
                    const double d2 = (0.018 + 0.0018 * std::sin (chPh2 + 1.3 + off)) * sr;
                    const double ch = 0.5 * (chorusLine[c].tapFrac (d1) + chorusLine[c].tapFrac (d2));
                    *h[c] = (*h[c] + z.kMod * (0.90 * ch - 0.47 * *h[c])) * (1.0 + kSpaceModMakeup * z.kMod);
                }
            }
            rev[0] = softClip (z.revAmt * revMakeup * hl, 0.8);
            rev[1] = softClip (z.revAmt * revMakeup * hr, 0.8);
        }
        {
            const double fb = std::min (0.153 + 0.527 * z.delAmt * z.delAmt, 0.70);   // same repeat counts as 0.2.1 (filters add ~+1 dB in the mids)
            const double slapSamples = 0.110 * sr;
            tickTape (slap); tickTape (echo);
            for (int c = 0; c < numCh; ++c)
            {
                const float in = (float) (z.kDel * v[c]);
                del[c] += z.slapAmt * echoMakeup * tapeStep (slap, c, in, slapSamples, 0.12, 2.0);
                del[c] += z.delAmt * echoMakeup * tapeStep (echo, c, in, z.syncA, fb, 2.0, z.syncB, z.syncX);
            }
        }
        if (numCh == 1) { v[0] += 0.5 * (rev[0] + rev[1]) + del[0]; return; }
        v[0] += rev[0] + del[0]; v[1] += rev[1] + del[1];
    }

    double sr = 48000.0;
    Smoothed sCut, sRes, sTube, sMag, sAmt, sMix, sPulseAmt, sInTrim, sOutTrim;
    Smoothed sRevAmt, sRevDecay, sRevTone, sSlapAmt, sDelAmt, sWidth;
    double syncTarget = 24000.0, syncCur = 24000.0, syncNext = 24000.0, syncX = 0.0, syncXStep = 0.0, syncGlideK = 0.0;
    bool syncFading = false;
    Smoothed xDist, xFilt, xComp, xPower, xRev, xDel, xAuto, xLink, xPulse, xOrder, xFilterOrder, xPunch;
    bool dazeFirstNow = false, filterPreNow = false, filtIdle = false;
    double cInDb = 1.0e9, cOutDb = 1.0e9, cLinkDb = 1.0e9, cInGain = 1.0, cOutGain = 1.0, cLinkGain = 1.0;   // trim caches
    double cachedCut = 1.0e9, cachedHz = 0.0, cachedFade = 0.0; int cachedMode = 0;
    double cAmt = -1.0;   // compressor amount cache
    CompCharacter compS, compP;   // smooth (LA-2A style), punchy (1176 style)
    double softenGain = 1.0, lastTone = -1.0, pulseSlew = 0.0;
    Biquad filt; int filterMode = 0;
    int coefCounter = 0; double lastCut = -1, lastRes = -1;

    double protThresh = 0.658;
    double protAtt = 0, protDet = 0, protRecSamples = 1, protEnv = 0, protGain = 1, protSlope = 0;

    const double compThresh = 0.12;
    double compGain = 1;

    double hostBpm = 120.0, hostPpq = 0.0, freeRunPpq = 0.0; bool hostPlaying = false;
    double pulseRampSeconds = 0.001, pulseGain = 1.0;

    double distInEnv = 1.0e-6, distOutEnv = 1.0e-6, distEnvCoef = 0.0;
    static constexpr double autoGainPunchDb = 2.5;

    Plate plate;
    Biquad revHp, revLp, revLp2;
    Plate plateS;                       // small plate for short decays
    Ring chorusLine[2];                 // space "mod" chorus
    Smoothed xSpaceMod;
    double chPh1 = 0.0, chPh2 = 0.0, gBig = 0.5, gSmall = 0.5, aBig = 1.0, aSmall = 0.0, lastDecayKnob = -1.0, lastModForDecay = -1.0;
    bool plateIdle = false, plateSIdle = false;
    static constexpr double kSmallPlate = 0.2;      // small plate size (rings 1/5 as long)
    static constexpr double kSpaceModTank = 2.4;     // mod: tank modulation depth (1 = the classic depth)
    static constexpr double kSpaceModMakeup = 0.40;  // mod: +2.9 dB, level-matched to clean (measured)
    TapePath slap, echo;
    bool bypassed = false;
    double revMakeup = 1.3, echoMakeup = 1.3;   // wet levels, calibrated in tests
};

} // namespace fz
