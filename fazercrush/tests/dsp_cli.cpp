// Offline renderer for FazercrushDSP: raw float32 in -> out, parameters as key=value.
// usage: dsp_cli in.f32 out.f32 channels key=value ...   (raw little-endian float32, interleaved)
#include "../Source/FazercrushDSP.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
int main (int argc, char** argv)
{
    if (argc < 4) { std::fprintf (stderr, "usage\n"); return 1; }
    const int nch = std::atoi (argv[3]);
    fz::Params p; double pT=0.7115, pD=0.0256, pA=0.0478, pR=6.63, bpm=120.0, ppq0=0.0;
    for (int i = 4; i < argc; ++i)
    {
        std::string a = argv[i]; auto e = a.find ('='); std::string k = a.substr (0, e); double v = std::atof (a.c_str() + e + 1);
        if (k == "power") p.power = v > 0.5; else if (k == "distOn") p.distOn = v > 0.5; else if (k == "tube") p.tube = (float) v;
        else if (k == "mag") p.mag = (float) v; else if (k == "filterOn") p.filterOn = v > 0.5; else if (k == "cutoff") p.cutoff = (float) v; else if (k == "filterPre") p.filterPre = v > 0.5; else if (k == "spaceMod") p.spaceMod = v > 0.5;
        else if (k == "res") p.resonance = (float) v; else if (k == "compOn") p.compOn = v > 0.5; else if (k == "amount") p.amount = (float) v;
        else if (k == "punch" || k == "punchy") p.punch = v > 0.5; else if (k == "mix") p.mix = (float) v;
        else if (k == "inTrimDb") p.inTrimDb = (float) v; else if (k == "outTrimDb") p.outTrimDb = (float) v;
        else if (k == "autoGain") p.autoGain = v > 0.5;
        else if (k == "reverbOn") p.reverbOn = v > 0.5; else if (k == "reverbAmt") p.reverbAmount = (float) v; else if (k == "reverbDecay") p.reverbDecay = (float) v;
        else if (k == "delayOn") p.delayOn = v > 0.5; else if (k == "delaySlap") p.delaySlap = (float) v; else if (k == "delayAmt") p.delayAmount = (float) v;
        else if (k == "delayRate") p.delayRate = (int) v; else if (k == "dazeFirst") p.dazeFirst = v > 0.5;
        else if (k == "tone") p.reverbTone = (float) v; else if (k == "trimLink") p.trimLink = v > 0.5; else if (k == "width") p.width = (float) v;
        else if (k == "soften") p.autoGain = v > 0.5;
        else if (k == "pT") pT = v; else if (k == "pD") pD = v; else if (k == "pA") pA = v; else if (k == "pR") pR = v;
        else if (k == "pulseOn") p.pulseOn = v > 0.5; else if (k == "pulseAmt") p.pulseAmount = (float) v;
        else if (k == "pulseRate") p.pulseRate = (int) v; else if (k == "bpm") bpm = v; else if (k == "ppq") ppq0 = v;
    }
    FILE* f = std::fopen (argv[1], "rb"); std::fseek (f, 0, SEEK_END); long bytes = std::ftell (f); std::fseek (f, 0, SEEK_SET);
    const long frames = bytes / 4 / nch; std::vector<float> buf ((size_t) (frames * nch)); std::fread (buf.data(), 4, buf.size(), f); std::fclose (f);
    fz::Engine eng; const int block = 512; eng.prepare (48000.0, block); eng.snapTo (p); eng.setProtector (pT, pD, pA, pR);
    std::vector<float> L (block), R (block);
    double ppq = ppq0;
    for (long pos = 0; pos < frames; pos += block)
    {
        const int n = (int) std::min<long> (block, frames - pos);
        for (int i = 0; i < n; ++i) { L[i] = buf[(pos + i) * nch]; if (nch > 1) R[i] = buf[(pos + i) * nch + 1]; }
        float* chans[2] = { L.data(), R.data() };
        eng.setHostTransport (true, ppq, bpm);
        eng.process (chans, nch, n, p);
        ppq += bpm / 60.0 * (n / 48000.0);
        for (int i = 0; i < n; ++i) { buf[(pos + i) * nch] = L[i]; if (nch > 1) buf[(pos + i) * nch + 1] = R[i]; }
    }
    FILE* o = std::fopen (argv[2], "wb"); std::fwrite (buf.data(), 4, buf.size(), o); std::fclose (o);
    return 0;
}
