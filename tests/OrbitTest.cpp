#include "ui/OrbitMotion.h"
#include "core/Analysis.h"
#include <iostream>
#include <stdexcept>
using namespace spectra;
using namespace spectra::orbit;
namespace {
void check(bool good, const char* why) {
    if (!good)
        throw std::runtime_error(why);
}
using Loop = std::array<Ray, sectors>;
Loop ring(const Motion& m, Settings s = {}) {
    Loop rays;
    m.render(rays, s);
    for (int i = 0; i < sectors; ++i) {
        auto a = rays[i], b = rays[(i + 1) % sectors];
        check(a.radius > .31f && a.radius < .9f && a.radius + a.fold <= .983f && a.radius + a.fringe <= .983f &&
                  a.heat >= 0 && a.heat <= 1,
              "outside canvas");
        check(std::abs(a.radius - b.radius) < .065f, "discontinuous rim or seam");
    }
    return rays;
}
float distance(const Loop& a, const Loop& b) {
    float total = 0;
    for (int i = 0; i < sectors; ++i)
        total += std::abs(a[i].radius - b[i].radius);
    return total / sectors;
}
Motion tone(double sr, float hz, float peak, float phase, float trim = 0) {
    Analysis a;
    a.reset(sr, 2);
    Motion m;
    for (int i = 0; i < sr * .6; ++i) {
        const double x = 2 * pi * hz * i / sr;
        if (a.push(float(peak * std::sin(x)), float(peak * std::sin(x + phase))))
            m.push(a.frame(), trim);
    }
    return m;
}
void test() {
    Motion empty;
    auto still = ring(empty);
    auto zero = tone(48000, 0, 0, 0, 30);
    check(distance(still, ring(zero)) == 0 && zero.travel == 0, "silence moved");
    for (double sr : {44100., 48000., 96000.}) {
        auto mono = tone(sr, 62, .45f, 0), wide = tone(sr, 62, .45f, float(pi)),
             treble = tone(sr, 9300, .45f, 0);
        check(mono.stereo < .01f && wide.stereo > .98f, "side response");
        check(mono.low > treble.low + .5f && treble.top > mono.top + .8f, "band separation");
        check(distance(ring(mono), ring(wide)) > .008f && distance(ring(mono), ring(treble)) > .025f,
              "music does not affect geometry");
        Settings s;
        s.depth = 0;
        auto circle = ring(wide, s);
        for (auto ray : circle)
            check(ray.radius == circle.front().radius && ray.fold == 0, "depth off");
        s.depth = 2;
        s.bass = s.detail = 1.5f;
        ring(wide, s);
        auto quiet = tone(sr, 62, .001f, 0);
        check(tone(sr, 62, .001f, 0, 18).drive > quiet.drive + .25f, "trim ineffective");
        std::cout << "PASS " << int(sr) << " Hz, bass " << mono.low << ", treble " << treble.top << ", width "
                  << wide.stereo << "\n";
    }
    Motion m;
    Frame f;
    f.position = 800;
    f.stream = 3;
    f.fieldL.fill(.15f);
    f.fieldR.fill(.12f);
    m.push(f, 0);
    const auto before = ring(m);
    double t = m.travel;
    m.push(f, 0);
    check(t == m.travel && distance(before, ring(m)) == 0, "repaint changed frozen frame");
    f.position += 800;
    f.onset = 1;
    m.push(f, 0);
    check(m.hit > .6f && distance(before, ring(m)) > .015f, "no attack pulse");
    f = Frame{};
    f.position = 1600;
    f.stream = 3;
    for (int i = 0; i < 90; ++i) {
        f.position += 800;
        m.push(f, 0);
    }
    check(distance(still, ring(m)) == 0, "lingering motion");
    f.stream = 4;
    f.position = 800;
    m.push(f, 0);
    check(m.travel == 0 && m.hit == 0, "new source retained motion");
    std::cout << "PASS seam, limits, sensitivity, attack, freeze, release, reset and silence\n";
}
} // namespace
int main() {
    try {
        test();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
