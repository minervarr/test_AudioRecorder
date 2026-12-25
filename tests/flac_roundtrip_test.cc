// Records synthetic left-aligned PCM through ae::FlacEncoder, appends the end-of-
// session tags, decodes with libFLAC and requires every sample to come back
// unchanged. This is the "bit-exact" claim for 16/24/32-bit and for rates above
// 192 kHz, which are outside the FLAC streamable subset.
#undef NDEBUG
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <string>
#include <unistd.h>
#include <vector>

#include <FLAC/metadata.h>
#include <FLAC/stream_decoder.h>

#include "core/audio_format.h"
#include "flac_encoder.h"

namespace {

struct Decoded {
    std::vector<int32_t> samples;   // interleaved, right-justified
    unsigned channels = 0, bits = 0, rate = 0;
};

FLAC__StreamDecoderWriteStatus onWrite(const FLAC__StreamDecoder*, const FLAC__Frame* f,
                                       const FLAC__int32* const buf[], void* user) {
    auto* d = static_cast<Decoded*>(user);
    for (unsigned i = 0; i < f->header.blocksize; ++i)
        for (unsigned c = 0; c < f->header.channels; ++c) d->samples.push_back(buf[c][i]);
    return FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
}
void onMeta(const FLAC__StreamDecoder*, const FLAC__StreamMetadata* m, void* user) {
    auto* d = static_cast<Decoded*>(user);
    if (m->type == FLAC__METADATA_TYPE_STREAMINFO) {
        d->channels = m->data.stream_info.channels;
        d->bits = m->data.stream_info.bits_per_sample;
        d->rate = m->data.stream_info.sample_rate;
    }
}
void onErr(const FLAC__StreamDecoder*, FLAC__StreamDecoderErrorStatus, void*) { assert(!"decode"); }

Decoded decode(const std::string& path) {
    Decoded d;
    FLAC__StreamDecoder* dec = FLAC__stream_decoder_new();
    assert(FLAC__stream_decoder_init_file(dec, path.c_str(), onWrite, onMeta, onErr, &d) ==
           FLAC__STREAM_DECODER_INIT_STATUS_OK);
    assert(FLAC__stream_decoder_process_until_end_of_stream(dec));
    FLAC__stream_decoder_delete(dec);
    return d;
}

std::string tag(const std::string& path, const char* name) {
    FLAC__StreamMetadata* vc = nullptr;
    if (!FLAC__metadata_get_tags(path.c_str(), &vc) || !vc) return {};
    std::string out;
    int i = FLAC__metadata_object_vorbiscomment_find_entry_from(vc, 0, name);
    if (i >= 0) {
        std::string e((const char*)vc->data.vorbis_comment.comments[i].entry,
                      vc->data.vorbis_comment.comments[i].length);
        out = e.substr(e.find('=') + 1);
    }
    FLAC__metadata_object_delete(vc);
    return out;
}

void roundTrip(int bits, int sub, int rate, int channels) {
    const int frames = 20000;
    std::vector<uint8_t> pcm((size_t)frames * channels * sub);
    std::vector<int32_t> want;
    uint32_t x = 12345u + (uint32_t)bits;
    for (int f = 0; f < frames; ++f)
        for (int c = 0; c < channels; ++c) {
            x = x * 1664525u + 1013904223u;
            // Sample at full scale of `bits`, then left-align in the subslot.
            int64_t v = (int32_t)x;                      // random 32-bit
            v = v >> (32 - bits);                        // `bits` significant, signed
            want.push_back((int32_t)v);
            uint32_t wire = (uint32_t)((int32_t)v) << (sub * 8 - bits);
            uint8_t* p = &pcm[((size_t)f * channels + c) * sub];
            for (int b = 0; b < sub; ++b) p[b] = (uint8_t)(wire >> (8 * b));
        }

    char tmpl[] = "/tmp/flac_rt_XXXXXX";
    int fd = mkstemp(tmpl);
    assert(fd >= 0);
    std::string path = tmpl;

    ae::FlacEncoder enc;
    enc.setTags({{"DEVICE", "test"}, {"CHANNEL_1", "Left"}});
    ae::AudioFormat fmt;
    fmt.sampleRate = rate;
    fmt.channels = channels;
    fmt.bitDepth = bits;
    fmt.subslotBytes = sub;
    assert(enc.open(fd, fmt));
    ::close(fd);
    assert(enc.encode(pcm.data(), (int)pcm.size()));
    enc.close();
    assert(ae::FlacEncoder::appendTags(path, {{"DRIFT_PPM", "12.50"}, {"BIT_EXACT", "yes"}}));

    Decoded d = decode(path);
    assert((int)d.bits == bits && (int)d.rate == rate && (int)d.channels == channels);
    assert(d.samples.size() == want.size());
    for (size_t i = 0; i < want.size(); ++i) assert(d.samples[i] == want[i]);
    assert(tag(path, "DEVICE") == "test");
    assert(tag(path, "CHANNEL_1") == "Left");
    assert(tag(path, "DRIFT_PPM") == "12.50");
    assert(tag(path, "BIT_EXACT") == "yes");
    std::remove(path.c_str());
    std::printf("ok  %2d-bit in %d-byte subslot, %6d Hz, %d ch\n", bits, sub, rate, channels);
}

}  // namespace

int main() {
    roundTrip(16, 2, 48000, 2);
    roundTrip(24, 3, 96000, 2);
    roundTrip(24, 4, 192000, 2);
    roundTrip(32, 4, 192000, 2);
    roundTrip(32, 4, 384000, 2);     // outside the streamable subset
    roundTrip(24, 3, 768000, 1);
    roundTrip(24, 3, 48000, 8);
    std::puts("flac_roundtrip_test passed");
    return 0;
}
