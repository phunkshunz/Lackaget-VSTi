// Renderar LÄCKAGET 2-demos: ./render_demo utmapp
#include "Lackaget.h"
#include "Presets.h"
#include "TestLoop.h"
#include <cstdio>
#include <string>

using namespace lackaget;
using testloop::Stereo;

static constexpr double SR = 48000.0, BPM = 128.0;

static Stereo render (const Stereo& in, const Settings& s, double lasFran = -1, double lasTill = -1)
{
    Lackaget m; m.prepare (SR, 256); m.setSettings (s); m.reset();
    Stereo o = in;
    for (size_t p = 0; p < in.size(); p += 256)
    {
        const int n = (int) std::min<size_t> (256, in.size() - p);
        const double t = (double) p / SR;
        Settings st = s; st.las = t >= lasFran && t < lasTill; m.setSettings (st);
        m.setTransport (BPM, (double) p * BPM / 60.0 / SR, true);
        m.process (o.L.data() + p, o.R.data() + p, n);
    }
    return o;
}

int main (int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : ".";
    const Stereo loop = testloop::techno (SR, BPM, 16.0);
    testloop::writeWav (dir + "/LACKAGET-0-torr.wav", loop, (int) SR);
    testloop::writeWav (dir + "/LACKAGET-1-standard.wav", render (loop, Settings()), (int) SR);
    const char* val[][2] = { { "HALKA", "2-halka" }, { "DUBGATE", "3-dubgate" }, { "BLANKIS", "4-blankis" }, { "STÖKIGT", "5-stokigt" } };
    for (const auto& v : val)
        testloop::writeWav (dir + "/LACKAGET-" + v[1] + ".wav", render (loop, presets()[(size_t) findPreset (v[0], 0)].s), (int) SR);
    Settings l; l.ring[0].slir = 0.7f; l.ring[1].slir = -0.6f; l.ring[2].slir = 0.8f; l.grepp = 0.1f;
    testloop::writeWav (dir + "/LACKAGET-6-las-drop.wav", render (loop, l, 9.0, 13.0), (int) SR);
    std::printf ("rendered 7 files to %s\n", dir.c_str());
    return 0;
}
