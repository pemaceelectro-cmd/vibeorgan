#include "ConsoleControls.h"
#include "../ui/KeyboardLayout.h"
#include <sstream>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <cmath>
#ifndef CONSOLE_TEST_BANK
#include "OrganDocument.h"
#endif
void check(bool v, const char *s) {
    if (!v)
        throw std::runtime_error(s);
}
int main(int argc, char **argv) {
    try {
        using namespace organ;
        using namespace organ::ui;
        for (int lo = 0; lo < 128; ++lo)
            for (int hi = lo; hi <= 127; ++hi)
                for (bool pedal : {false, true}) {
                    auto keys = keyboard({0, 0, 320, 60}, 0, lo, hi, pedal);
                    check(keys.size() == size_t(hi - lo + 1), "compass");
                    for (auto &k : keys) {
                        auto r = k.rect;
                        check(r.l >= 0 && r.r <= 320.001 && r.r > r.l, "key bounds");
                        auto h = hit(keys, (r.l + r.r) / 2, k.black ? (r.t + r.b) / 2 : r.b - 1);
                        check(h && h->note == k.note, "hit mismatch");
                    }
                }
        std::cout << "Keyboard: 16512 compass/type combinations passed\n";
        if (argc != 2)
            return 2;
#ifdef CONSOLE_TEST_BANK
        std::ifstream in(argv[1]);
#else
        std::istringstream in(compileDocument(std::filesystem::u8path(argv[1]), 48000));
#endif
        auto e = Engine::load(in);
        ConsoleControls c(*e);
        int key = -1;
        for (size_t s = 0; s < c.stops.size(); ++s)
            c.enabled[s] = (s == 0);
        int d = c.stops[0].division, n = std::clamp(60, c.divisions[d].low, c.divisions[d].high);
        for (auto &r : c.routes)
            r = -1;
        c.key = d * 128 + n;
        c.apply(*e, key);
        int voices = e->activePipes();
        check(voices > 0, "direct note silent");
        c.routes[0] = d;
        c.apply(*e, key);
        e->noteOn(0, n);
        check(e->activePipes() == voices, "duplicate MIDI/UI pipe");
        c.publishKeys(*e);
        check(c.isHeld(d, n), "MIDI key highlight");
        auto rev = c.keyRevision.load();
        c.publishKeys(*e);
        check(c.keyRevision.load() == rev, "unchanged snapshot revision");
        c.release();
        c.apply(*e, key);
        check(key == -1, "release");
        std::vector<float> l(48000), r(48000);
        e->render(l.data(), r.data(), 48000);
        check(e->activePipes() == voices, "MIDI note lost");
        e->noteOff(0, n);
        c.publishKeys(*e);
        check(!c.isHeld(d, n), "MIDI release highlight");
        e->render(l.data(), r.data(), 48000);
        check(e->activePipes() == 0, "stuck note");
        e->noteOn(0, n);
        e->noteOn(0, n + 1);
        c.publishKeys(*e);
        check(c.isHeld(d, n) && c.isHeld(d, n + 1), "chord highlight");
        e->noteOff(0, n);
        c.publishKeys(*e);
        check(!c.isHeld(d, n) && c.isHeld(d, n + 1), "independent release");
        c.routes[0] = -1;
        c.apply(*e, key);
        c.publishKeys(*e);
        check(!c.isHeld(d, n + 1), "muted channel highlight");
        c.routes[0] = d;
        c.apply(*e, key);
        c.publishKeys(*e);
        check(c.isHeld(d, n + 1), "routing highlight");
        e->allOff(0);
        c.publishKeys(*e);
        check(!c.isHeld(d, n + 1), "all notes off highlight");
        // Reopen while the pipe is still in its release phase, and check every sample.
        for (int i = 0; i < 100; ++i) {
            c.key = d * 128 + n;
            c.apply(*e, key);
            e->render(l.data(), r.data(), 256);
            for (int j = 0; j < 256; ++j)
                check(std::isfinite(l[j]) && std::isfinite(r[j]), "nonfinite attack");
            c.release();
            c.apply(*e, key);
            e->render(l.data(), r.data(), 128);
            for (int j = 0; j < 128; ++j)
                check(std::isfinite(l[j]) && std::isfinite(r[j]), "nonfinite release");
        }
        e->render(l.data(), r.data(), 48000);
        check(e->activePipes() == 0, "stuck retrigger");
        c.requestPanic();
        c.apply(*e, key);
        c.publishKeys(*e);
        check(e->activePipes() == 0 && key == -1 && !c.isHeld(d, n), "panic");
        std::cout << "Console control, MIDI highlights, routing, repeated notes and panic passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
