#include "../Source/FazercrushDSP.h"
#include <cstdio>
#include <vector>
#include <complex>

std::vector<float> render (bool pre, bool filterOn = true, float cut = 0.306667f, bool toggle = false)
{
    fz::Engine engine; engine.prepare (48000, 64);
    fz::Params p; p.filterPre = pre; p.filterOn = filterOn; p.cutoff = cut;
    p.tube = 1; p.mag = 0; p.compOn = false; p.autoGain = false; p.resonance = 0;
    engine.snapTo (p);
    std::vector<float> out (96000);
    for (int i = 0; i < 96000; i += 64)
    {
        if (toggle && i > 48000) p.filterPre = ! pre;
        float* channels[] = { out.data() + i };
        for (int n = 0; n < 64; ++n) out[i+n] = 0.25f * std::sin (2 * M_PI * 1000 * (i+n) / 48000);
        engine.process (channels, 1, 64, p);
    }
    return out;
}
double harmonic (const std::vector<float>& x, double hz)
{
    std::complex<double> sum;
    for (int i = 48000; i < 96000; ++i) sum += (double) x[i] * std::polar (1.0, -2 * M_PI * hz * i / 48000);
    return std::abs (sum) / 24000;
}
int main()
{
    int failures = 0, mode; double hz, fade;
    fz::filterSetting (0, mode, hz, fade); if (mode != -1 || std::abs (hz-20) > 1e-6) ++failures;
    fz::filterSetting (1, mode, hz, fade); if (mode != 1 || std::abs (hz-20000) > 1e-6) ++failures;
    fz::filterSetting (0.5, mode, hz, fade); if (mode != 0 || fade != 0) ++failures;
    std::printf ("Filter endpoints: LP 20 Hz, HP 20 kHz, midpoint bypass\n");
    auto before = render (true), after = render (false);
    double preH = harmonic (before, 3000), postH = harmonic (after, 3000);
    std::printf ("3 kHz distortion harmonic: pre-filter %.6f, post-filter %.6f\n", preH, postH);
    if (preH < postH * 1.5 || preH < 1e-4) ++failures;
    auto offPre = render (true, false), offPost = render (false, false), centre = render (false, true, 0.5f);
    auto offToggle = render (true, false, 0.306667f, true), centreToggle = render (false, true, 0.5f, true);
    for (size_t i = 0; i < before.size(); ++i)
        if (! std::isfinite (before[i]) || ! std::isfinite (after[i]) || std::abs (offPre[i]-offPost[i]) > 1e-6 || std::abs (offPost[i]-centre[i]) > 1e-6 || std::abs (offPre[i]-offToggle[i]) > 1e-6 || std::abs (centre[i]-centreToggle[i]) > 1e-6) { ++failures; break; }
    std::printf ("Disabled-filter/midpoint equivalence and no-op live routing toggles checked\n");
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        fz::Engine engine; engine.prepare (sr, 64); fz::Params p; p.filterOn = true; p.tube = 1; engine.snapTo (p);
        float block[64]; float* channels[] = { block }; float peak = 0;
        for (int b = 0; b < 10000; ++b)
        {
            p.filterPre = (b / 16) % 2; p.cutoff = (b / 16) % 3 == 0 ? 1.0f : (b / 16) % 3 == 1 ? 0.0f : 0.5f;
            for (int n = 0; n < 64; ++n) block[n] = 0.6f * std::sin (2 * M_PI * 1300 * (b*64+n) / sr);
            engine.process (channels, 1, 64, p);
            for (float x : block) { if (! std::isfinite (x)) ++failures; peak = std::max (peak, std::abs (x)); }
        }
        if (peak > 1.0001) ++failures;
        std::printf ("Routing/endpoint automation %.0f Hz: peak %.5f\n", sr, peak);
    }
    std::printf ("FILTER ROUTING %s (%d failures)\n", failures ? "FAIL" : "PASS", failures);
    return failures ? 1 : 0;
}
