// Two synthetic recordings of the same ramp, started 10 ms apart on the shared
// clock, at different rates. After alignment the later file must carry exactly
// the right amount of leading silence in its own rate, and every original
// sample must follow it unchanged. A file with no start stamp is refused.
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <string>
#include <unistd.h>
#include <vector>

#include <FLAC/stream_decoder.h>

#include "align.hh"
#include "core/audio_format.h"
#include "flac_encoder.h"

static std::string tmpPath() {
    char t[] = "/tmp/align_XXXXXX";
    int fd = mkstemp(t);
    assert(fd >= 0);
    ::close(fd);
    return t;
}

static std::string makeFile(int rate, int frames, const char* startNs) {
    std::string path = tmpPath();
    int fd = ::open(path.c_str(), O_RDWR);
    ae::FlacEncoder enc;
    std::vector<std::pair<std::string, std::string>> tags = {{"DRIFT_PPM", "0.00"}, {"BIT_EXACT", "yes"}};
    if (startNs) tags.push_back({"START_TIME_NS", startNs});
    enc.setTags(tags);
    ae::AudioFormat fmt;
    fmt.sampleRate = rate;
    fmt.channels = 1;
    fmt.bitDepth = 24;
    fmt.subslotBytes = 3;
    assert(enc.open(fd, fmt));
    ::close(fd);
    std::vector<uint8_t> pcm((size_t)frames * 3);
    for (int i = 0; i < frames; ++i) {
        uint32_t w = (uint32_t)((i + 1) * 37);   // never zero, so padding is distinguishable
        pcm[(size_t)i * 3] = (uint8_t)w;
        pcm[(size_t)i * 3 + 1] = (uint8_t)(w >> 8);
        pcm[(size_t)i * 3 + 2] = (uint8_t)(w >> 16);
    }
    assert(enc.encode(pcm.data(), (int)pcm.size()));
    enc.close();
    return path;
}

struct Dec { std::vector<int32_t> s; };
static FLAC__StreamDecoderWriteStatus wr(const FLAC__StreamDecoder*, const FLAC__Frame* f,
                                         const FLAC__int32* const b[], void* u) {
    for (unsigned i = 0; i < f->header.blocksize; ++i) static_cast<Dec*>(u)->s.push_back(b[0][i]);
    return FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
}
static void mt(const FLAC__StreamDecoder*, const FLAC__StreamMetadata*, void*) {}
static void er(const FLAC__StreamDecoder*, FLAC__StreamDecoderErrorStatus, void*) { assert(0); }

static std::vector<int32_t> decode(const std::string& p) {
    Dec d;
    FLAC__StreamDecoder* dec = FLAC__stream_decoder_new();
    assert(FLAC__stream_decoder_init_file(dec, p.c_str(), wr, mt, er, &d) ==
           FLAC__STREAM_DECODER_INIT_STATUS_OK);
    assert(FLAC__stream_decoder_process_until_end_of_stream(dec));
    FLAC__stream_decoder_delete(dec);
    return d.s;
}

int main() {
    std::string a = makeFile(48000, 4800, "5000000000");    // starts first
    std::string b = makeFile(96000, 9600, "5010000000");    // starts 10 ms later
    char dir[] = "/tmp/align_out_XXXXXX";
    assert(mkdtemp(dir));

    rec::AlignResult r = rec::alignFiles({a, b}, dir);
    assert(r.ok);
    assert(r.files.size() == 2);
    assert(r.files[0].padFrames == 0);
    assert(r.files[1].padFrames == 960);          // 10 ms at 96 kHz

    auto da = decode(r.files[0].out);
    assert(da.size() == 4800);
    for (int i = 0; i < 4800; ++i) assert(da[i] == (i + 1) * 37);

    auto db = decode(r.files[1].out);
    assert(db.size() == 960 + 9600);
    for (int i = 0; i < 960; ++i) assert(db[i] == 0);
    for (int i = 0; i < 9600; ++i) assert(db[960 + i] == (i + 1) * 37);

    // No start stamp: refuse, don't guess.
    rec::AlignResult bad = rec::alignFiles({makeFile(48000, 100, nullptr)}, dir);
    assert(!bad.ok && bad.error.find("START_TIME_NS") != std::string::npos);

    std::puts("align_test passed");
    return 0;
}
