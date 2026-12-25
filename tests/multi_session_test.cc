// MultiSession lifecycle with no hardware: a session that cannot open any device
// must report that cleanly (not running, one error per requested device, no file
// left behind), and the session name must be sanitised so two short takes can
// never collide or escape the target directory.
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>
#include <dirent.h>
#include <unistd.h>

#include "multi.hh"

using rec::MultiDevice;
using rec::MultiSession;

static int countFiles(const std::string& dir) {
    int n = 0;
    if (DIR* d = ::opendir(dir.c_str())) {
        while (dirent* e = ::readdir(d))
            if (e->d_name[0] != '.') ++n;
        ::closedir(d);
    }
    return n;
}

int main() {
    char tmpl[] = "/tmp/multi_session_test_XXXXXX";
    const char* dir = ::mkdtemp(tmpl);
    assert(dir);

    {
        // Fresh session: idle, nothing to report, stopping is harmless.
        MultiSession s;
        assert(!s.running());
        assert(s.status().empty());
        assert(s.stop().empty());

        // No devices at all: nothing started.
        assert(!s.start(dir, {}, "take one"));
        assert(!s.running());
        assert(s.status().empty());
        assert(s.sessionId() == "take_one");                 // spaces become '_'
        assert(s.sidecarPath() == std::string(dir) + "/take_one.json");

        // A device that is not on the bus: start fails, the failure is attributed to
        // that device, and nothing is created on disk.
        MultiDevice ghost;
        ghost.bus = 250;
        ghost.address = 250;
        ghost.label = "Ghost interface";
        assert(!s.start(dir, {ghost}, "../../escape"));
        assert(!s.running());
        auto st = s.status();
        assert(st.size() == 1);
        assert(st[0].label == "Ghost interface");
        assert(!st[0].running && !st[0].error.empty());
        assert(st[0].frames == 0 && st[0].lostBytes == 0 && st[0].badPackets == 0);
        assert(s.sessionId().find('/') == std::string::npos);
        assert(s.sessionId() == "escape");
        assert(s.stop().empty());
    }
    assert(countFiles(dir) == 0);
    ::rmdir(dir);

    std::puts("multi_session_test passed");
    return 0;
}
