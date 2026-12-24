#include "core/Analysis.h"
#include <ctime>
#include <random>
#include <cstdio>

int main() {
    using namespace spectra;
    std::vector<float> data(2 * 48000);
    std::mt19937 gen(4938);
    for (auto& sample : data)
        sample = float(gen()) / gen.max() - .5f;
    for (int n : {4096, 16384}) {
        Analysis a;
        Options o;
        o.fft = n;
        a.configure(o);
        double check = 0;
        for (int rep = 0; rep < 6; ++rep) {
            auto start = std::clock();
            for (int j = 0; j < 8; ++j)
                for (int i = 0; i < 48000; ++i)
                    if (a.push(data[i * 2], data[i * 2 + 1]))
                        check += a.frame().spectrum[192];
            auto elapsed = 1000. * (std::clock() - start) / CLOCKS_PER_SEC;
            if (rep)
                std::printf("%d %.2f %.4f\n", n, elapsed, check);
        }
    }
}
