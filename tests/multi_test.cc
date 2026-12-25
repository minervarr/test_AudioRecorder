// The parts of multi-device recording that need no hardware: which format
// "best" picks from a device's real (rate, channels, bits) combinations, and how
// channels are labelled.
#undef NDEBUG
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "meter.hh"
#include "multi.hh"

using rec::CaptureFormat;
using rec::MultiSession;
using rec::bestOf;

static void eq(CaptureFormat f, int rate, int ch, int bits) {
    assert(f.rate == rate && f.channels == ch && f.bits == bits);
}

int main() {
    // Empty list: nothing offered.
    eq(bestOf({}), 0, 0, 0);

    // 384 kHz exists only at 16-bit: top rate wins, and its bit depth is
    // whatever that rate offers, not the device's overall maximum (the old
    // per-axis "Best" would have asked for 384 kHz / 32-bit, which does not exist).
    eq(bestOf({48000, 2, 24, 96000, 2, 32, 384000, 2, 16}), 384000, 2, 16);

    // Same rate: higher bit depth wins.
    eq(bestOf({96000, 2, 16, 96000, 2, 24, 96000, 2, 32}), 96000, 2, 32);

    // Stereo preferred over more channels at the chosen point.
    eq(bestOf({96000, 2, 24, 96000, 4, 24, 96000, 8, 24}), 96000, 2, 24);

    // No stereo: take the most channels, capped at FLAC's 8.
    eq(bestOf({48000, 4, 24, 48000, 8, 24, 48000, 18, 24}), 48000, 8, 24);

    // A device whose only mode has more than 8 channels still gets recorded.
    eq(bestOf({48000, 18, 24}), 48000, 18, 24);

    // Mono-only microphone.
    eq(bestOf({44100, 1, 16, 48000, 1, 16}), 48000, 1, 16);

    assert(MultiSession::channelLabel(1, 1) == "Mono");
    assert(MultiSession::channelLabel(1, 2) == "Left");
    assert(MultiSession::channelLabel(2, 2) == "Right");
    assert(MultiSession::channelLabel(3, 4) == "Input 3");
    assert(MultiSession::channelLabel(1, 8) == "Input 1");

    // Peak level: full scale, half scale, silence, 16-bit and 24-bit subslots.
    {
        const uint8_t full16[] = {0x00, 0x80, 0xff, 0x7f};          // -32768, +32767
        assert(rec::peakOf(full16, 4, 2) > 0.9999f);
        const uint8_t half16[] = {0x00, 0x40};                      // +16384
        assert(std::fabs(rec::peakOf(half16, 2, 2) - 0.5f) < 1e-4f);
        const uint8_t quiet24[] = {0, 0, 0, 0, 0, 0};
        assert(rec::peakOf(quiet24, 6, 3) == 0.f);
        const uint8_t neg24[] = {0x00, 0x00, 0xc0};                 // -0x400000 = -0.5
        assert(std::fabs(rec::peakOf(neg24, 3, 3) - 0.5f) < 1e-4f);
        const uint8_t pk32[] = {0, 0, 0, 0x80};                     // most negative: 1.0
        assert(rec::peakOf(pk32, 4, 4) == 1.f);
        assert(rec::toDb(1.f) > -0.01f && rec::toDb(0.f) == -90.f);
        rec::PeakMeter m;
        m.record(0.25f);
        m.record(0.75f);
        m.record(0.5f);
        assert(std::fabs(m.take() - 0.75f) < 1e-5f);
        assert(m.take() == 0.f);   // reading resets it
    }

    std::puts("multi_test passed");
    return 0;
}
