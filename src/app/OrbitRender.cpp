// Offline WAV -> raw BGR24. Shares the live DSP, motion and software renderer.
// stdout is exclusively for video. Pipe into an encoder and mux the WAV separately.
#include "core/Analysis.h"
#include "ui/Orbit.h"
#include "ui/Workspace.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cstdio>
#if JUCE_WINDOWS
#include <windows.h>
#include <shellapi.h>
#include <io.h>
#include <fcntl.h>
#else
#include <unistd.h>
#endif

using namespace juce;
using namespace spectra;
namespace {
int fail(const char* s) {
    std::fprintf(stderr, "%s\n", s);
    return 1;
}
int render(const StringArray& args) {
    if (args.size() != 5 && args.size() != 6)
        return fail("Usage: spectra_orbit_render input.wav width height fps [workspace.spectra] > output.bgr");
    const int width = args[2].getIntValue(), height = args[3].getIntValue(), fps = args[4].getIntValue();
    if (width < 64 || height < 64 || width > 4096 || height > 4096 || fps < 1 || fps > 60)
        return fail("Choose 64 to 4096 pixels on each axis and 1 to 60 fps.");
    const auto cwd = File::getCurrentWorkingDirectory();
    Workspace ws;
    if (args.size() == 6) {
        auto xml = XmlDocument::parse(cwd.getChildFile(args[5]));
        if (!xml || !ws.load(*xml))
            return fail("Invalid SPECTRA workspace.");
    }
    WavAudioFormat wav;
    auto in = cwd.getChildFile(args[1]).createInputStream();
    if (!in)
        return fail("Cannot read the input file.");
    std::unique_ptr<AudioFormatReader> reader(wav.createReaderFor(in.release(), true));
    if (!reader || reader->numChannels < 1 || reader->numChannels > 2 || reader->lengthInSamples <= 0 ||
        !(reader->sampleRate >= 8000 && reader->sampleRate <= 384000))
        return fail("Use a mono or stereo WAV at 8 to 384 kHz.");
#if JUCE_WINDOWS
    if (_isatty(_fileno(stdout)) || _setmode(_fileno(stdout), _O_BINARY) < 0)
#else
    if (isatty(fileno(stdout)))
#endif
        return fail("Redirect stdout to a file or pipe it to an encoder.");
    const auto sr = reader->sampleRate;
    const int hop = std::max(1, int(std::round(sr / 60)));
    const int64 length = reader->lengthInSamples;
    AudioBuffer<float> buffer(2, int(std::ceil(sr / fps)) + 1);
    auto dsp = std::make_unique<Analysis>();
    dsp->reset(sr, int(reader->numChannels));
    dsp->configure(ws.dsp);
    Frame f;
    Component owner;
    orbit::Renderer renderer;
    Image img(Image::RGB, width, height, false, SoftwareImageType{});
    std::vector<unsigned char> row(width * 3);
    int64 position = 0;
    for (int64 index = 1; position < length; ++index) {
        const int64 end = std::min<int64>(length, std::llround(index * sr / fps));
        const int count = int(end - position);
        if (!reader->read(&buffer, 0, count, position, true, true))
            return fail("Read error in WAV.");
        auto push = [&](float l, float r) {
            if (dsp->push(l, r)) {
                f = dsp->frame();
                renderer.motion.push(f, ws.ring.sensitivity);
            }
        };
        const auto* left = buffer.getReadPointer(0);
        const auto* right = buffer.getReadPointer(reader->numChannels == 2 ? 1 : 0);
        for (int i = 0; i < count; ++i)
            push(left[i], right[i]);
        if (end == length && end % hop != 0)
            for (int i = int(end % hop); i < hop; ++i)
                push(0, 0);
        position = end;
        {
            Graphics g(img);
            renderer.draw(g, owner, img.getBounds().toFloat(), f, ws.ring, ws.glow, false, true);
        }
        Image::BitmapData bits(img, Image::BitmapData::readOnly);
        for (int y = 0; y < height; ++y) {
            auto* pixels = bits.getLinePointer(y);
            if constexpr (PixelRGB::indexR == 0) {
                for (int x = 0; x < width * 3; x += 3) {
                    row[x] = pixels[x + 2];
                    row[x + 1] = pixels[x + 1];
                    row[x + 2] = pixels[x];
                }
                pixels = row.data();
            }
            if (std::fwrite(pixels, 3, width, stdout) != size_t(width))
                return fail("Video output closed early.");
        }
    }
    return std::fflush(stdout) == 0 ? 0 : fail("Failed to finish writing video.");
}
} // namespace
int main(int argc, char** argv) {
    ScopedJuceInitialiser_GUI gui;
    StringArray args;
#if JUCE_WINDOWS
    if (auto command = CommandLineToArgvW(GetCommandLineW(), &argc)) {
        for (int i = 0; i < argc; ++i)
            args.add(String(command[i]));
        LocalFree(command);
    }
#else
    for (int i = 0; i < argc; ++i)
        args.add(String::fromUTF8(argv[i]));
#endif
    return render(args);
}
