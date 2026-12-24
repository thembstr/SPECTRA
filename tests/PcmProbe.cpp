#include "core/Analysis.h"
#include <chrono>
#include <fstream>
#include <iomanip>
#include <iostream>
// Little-endian, interleaved stereo signed 16-bit PCM. Used by the FFmpeg reference test.
int main(int argc, char** argv) {
    if (argc != 3)
        return 2;
    spectra::Analysis analysis;
    auto rate = std::stod(argv[2]);
    analysis.reset(rate, 2);
    std::ifstream in(argv[1], std::ios::binary);
    if (!in)
        return 2;
    std::array<char, 4096> buffer;
    uint64_t frames = 0;
    auto start = std::chrono::steady_clock::now();
    while (in) {
        in.read(buffer.data(), buffer.size());
        auto n = in.gcount();
        if (n % 4)
            return 2;
        for (int i = 0; i < n; i += 4) {
            auto sample = [&](int offset) {
                uint16_t bits = uint8_t(buffer[i + offset]) | (uint16_t(uint8_t(buffer[i + offset + 1])) << 8);
                return float(int(bits ^ 0x8000) - 32768) / 32768.f;
            };
            analysis.push(sample(0), sample(2));
            ++frames;
        }
    }
    double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    auto& f = analysis.frame();
    std::cout << std::fixed << std::setprecision(6) << f.integrated << " " << f.maxTruePeak << " "
              << frames / rate / elapsed << "\n";
}
