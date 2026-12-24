// nbt_remote - iDrive in the browser: a small web server on the car that shows iDrive's screen and takes the controller's
// keys from the page (docs/REMOTE.md). Started by hand for now; later an option of the plugin.
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//
// The picture: WalHmiInterface::screenshot(path) of libwal_nvidia.so asks the window server (WalServer) for a PNG of the
// screen as it is put together (iDrive, map, video windows); the server reads it back and writes the file itself, between
// two frames, so the screen stands still meanwhile (shots.hpp: when). The path is one we serve ourselves: while the server
// waits in open(), the pixels are taken from its memory, and its PNG is left out (wal_grab.h). If that does not work, a
// file in RAM and its PNG (wal_fast.hpp: a faster one). The picture is compared with the last one, at a low priority, and only the part that changed goes to the pages, as QOI
// (frame.hpp), the next one when a page has shown the last. (WalServer's own web server, startWebserver(), is not used:
// its thread has no GL context and it keeps the server's lock while it sends.)
// The keys: the controller's MOST messages (ccs.hpp), as nbt_knob sends MENU and BACK; on the phone's page the ways
// nbt_knob has for the driver's keys there.
//
// The web side is built like the Apollo project's webui: wwwroot/default.html with [[tokens]] and [[texts]], one nav, tab
// and script file per feature (idrive_4C1B7E52A9D3: default_navs_*.html, default_tabs_*.html, static/*.js, put together
// here), lang/<language>/*.json with the texts, forms that come back as /?p=<tab>&msg=<text>, and a WebSocket with
// {"action": ..., "content" / "data": ...}.
//   GET /                     the page          POST /password, /language, /reboot   its forms
//   GET /static/default.js    index.js with the features' scripts
//   GET /stream/idrive        the whole picture (PNG): a new one when the last is older than 1 / fps
//   WebSocket /               from the page: idrive_onButtonEvent {id, status}, idrive_view {on, fps}, idrive_ack {seq};
//                             to it: idrive_error, and the pictures as binary messages (pictureMessage)
// Threads: main (sockets, pages, keys), one that takes the pictures, one that answers the window server's open(), and the
// MOST client's (only notes the controller's
// addresses and counters).
#ifdef NBT_VERSION_INFO
#include "version_info.h"   // made by every build (scripts/build_remote.py)
#else
#define NBT_COMMIT "-"
#define NBT_COMMIT_DATE "-"
#define NBT_COMPILED_ON "-"
#endif
#include "ccs.hpp"
#include "folder.hpp"
#include "menu.hpp"
#include "frame.hpp"
#include "remote_conf.hpp"
#include "shots.hpp"
#include "sound.hpp"
#include "wal_fast.hpp"
#include "volume.hpp"
#include "tls.hpp"
#include "ssh.hpp"
#include "mic_tap.h"
#include "web.hpp"
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <time.h>
#include <unistd.h>
#ifdef __QNX__
#include "most/client.hpp"
#include <devctl.h>
#include <dlfcn.h>
#include <sys/dispatch.h>
#include <sys/iofunc.h>
#include <sys/neutrino.h>
#include <sys/procfs.h>
#include "wal_grab.h"
#endif
#include "nv_screen.hpp"
#include "pipeline.hpp"
#include "stats.hpp"
#include "term.hpp"
#include "update.hpp"

// the page's features: default_navs_<f>.html, default_tabs_<f>.html, static/<f>.js, lang/<language>/<f>.json
const char* const kFeatures[] = { "idrive_4C1B7E52A9D3", "stats_8A2F51C07E64", "terminal_B37D90E4126F", "files_05E9C8A1D73B", "menu_7C2E90B5D416", "route_6D2A94F17C3B", "cluster_9E3B6A51C2D8", 0 };
#define WEBUI "webui_EEA35724E237"
#define RT_DIR "/var/opt/hmi/data/rw/NbtAndroidAutoRT"
#define APP_NAME "iDrive"
#define VENDOR_NAME "BMW"

namespace {

using web::Map;
using web::num;
typedef std::string Str;

volatile sig_atomic_t g_stop = 0;
int g_wake[2] = { -1, -1 };       // the picture thread wakes main's poll
Str g_certPath = RT_DIR "/remote.pem";
Str g_root, g_confPath = RT_DIR "/remote.conf", g_picture = "/fs/ram3/nbt-remote-screen.png";
conf::Conf g_conf;

long long nowMs() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000; }
void say(const char* f, ...) {
    char b[700];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof(b), f, a);
    va_end(a);
    printf("%9.3f %s\n", nowMs() / 1000.0, b);
}
void onSignal(int) { g_stop = 1; }

bool readFile(const Str& path, Str* out) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    char b[65536];
    size_t n;
    struct stat st;
    out->clear();
    if (fstat(fileno(f), &st) == 0 && st.st_size > 0) out->reserve((size_t)st.st_size + 1);
    while ((n = fread(b, 1, sizeof(b), f)) > 0) out->append(b, n);
    const bool ok = !ferror(f);
    fclose(f);
    return ok;
}
bool writeFile(const Str& path, const Str& data) {   // whole or not at all
    const Str tmp = path + ".new";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    ok = fflush(f) == 0 && fsync(fileno(f)) == 0 && ok;
    ok = fclose(f) == 0 && ok;
    if (!ok || rename(tmp.c_str(), path.c_str()) != 0) { unlink(tmp.c_str()); return false; }
    return true;
}
void addFile(const Str& path, Str* out) {
    Str s;
    if (readFile(path, &s)) *out += s;
    else say("web: %s is missing", path.c_str());
}

// ---- SSH and SFTP on the same port (ssh.hpp; owner 2026-12-23) ---------------------------------------------------------
// The two boxes of Developer Options say what the port serves when web-server.sh runs this program (--service, and the
// program it starts with --listening): "Enable web interface on port 8000" (web-server) the pages, "Enable SSH and SFTP on
// port 8000" (ssh-server) Dropbear. Started by hand (the emulator): the pages always, SSH with its box.
bool g_asService = false;
Str g_program;                    // this program's path: dropbear is next to it
bool webOn() { return !g_asService || settings::flagSet(settings::kFlagWebServer); }
bool sshOn() { return settings::flagSet(settings::kFlagSshServer); }
// an SSH client's connection to Dropbear, with the user and the password as they are now; the caller closes its fd
void sshGive(int fd, const char* peer) {
    conf::Conf now = g_conf;
    Str text;
    if (readFile(g_confPath, &text)) conf::parse(text, &now);
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) & ~O_NONBLOCK);
    const Str err = sshOn() ? ssh::give(fd, g_program, now.user, now.password) : Str("SSH and SFTP are not enabled");
    say("ssh: %s: %s", peer, err.empty() ? "a connection, given to dropbear" : err.c_str());
}

// ---- waiting (--service) ---------------------------------------------------------------------------------------------
// How the plugin's settings run it ("Enable web server", scripts/nbt-web-server.sh): this process only listens, in poll()
// without an end; it opens nothing of the car and uses no CPU. When somebody connects it starts the program itself, with the
// listening socket, as a child, which takes the connection and does all the work; the child ends when nobody has been
// connected for kLinger, and with it everything it had opened (MOST, the window server, the GPU), and this one waits again.
enum { kLinger = 20000, kMostStarts = 60 };   // kMostStarts: every start takes a new MOST device number until the next boot;
                                              // the server's limit is not known, so after so many the child stays
volatile sig_atomic_t g_child = 0;
void onServiceSignal(int) { g_stop = 1; if (g_child > 0) kill((pid_t)g_child, SIGTERM); }
// the log (a file in memory, opened to append): never more than this
void trimLog() {
    struct stat st;
    if (fstat(1, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 256 * 1024) { fflush(stdout); if (ftruncate(1, 0) != 0) {} }
}
int service(int ls, char** argv, int argc) {
    signal(SIGTERM, onServiceSignal); signal(SIGINT, onServiceSignal); signal(SIGHUP, onServiceSignal);
    fcntl(ls, F_SETFD, 0);   // the child's too
    for (int starts = 0; !g_stop;) {
        struct pollfd p = { ls, POLLIN, 0 };
        if (poll(&p, 1, -1) <= 0 || g_stop) continue;
        trimLog();
        // with SSH enabled the connection is looked at here, so that an SSH client does not start the program (and what
        // it opens of the car): Dropbear gets it, or the program does, as its first connection (--first)
        int first = -1;
        if (sshOn() || !webOn()) {
            struct sockaddr_in from;
            socklen_t len = sizeof(from);
            if ((first = accept(ls, (struct sockaddr*)&from, &len)) < 0) continue;
            char ip[32] = "";
            inet_ntop(AF_INET, &from.sin_addr, ip, sizeof(ip));
            int what = ssh::kNothingYet;
            for (const long long t0 = nowMs(); what == ssh::kNothingYet && !g_stop;) {
                const long long left = ssh::kSilentMs - (nowMs() - t0);
                struct pollfd q = { first, POLLIN, 0 };
                if (left <= 0 || poll(&q, 1, (int)left) == 0) what = ssh::kSsh;   // it waits for the server's line
                else if ((what = ssh::look(first)) == ssh::kNothingYet) usleep(20000);
            }
            if (what == ssh::kSsh) sshGive(first, ip);
            if (what != ssh::kOther || !webOn()) { close(first); continue; }
        }
        const Str fd = num(ls), firstFd = num(first);
        std::vector<char*> a;
        a.push_back(argv[0]);
        a.push_back((char*)"--listening");
        a.push_back((char*)fd.c_str());
        if (first >= 0) { a.push_back((char*)"--first"); a.push_back((char*)firstFd.c_str()); }
        if (++starts >= kMostStarts) a.push_back((char*)"--stay");
        for (int i = 1; i < argc; ++i) if (strcmp(argv[i], "--service")) a.push_back(argv[i]);
        a.push_back(0);
        const long long t0 = nowMs();
        const pid_t pid = fork();
        if (pid == 0) { execv(argv[0], &a[0]); _exit(127); }
        if (first >= 0) close(first);
        g_child = pid > 0 ? pid : 0;
        if (g_stop && pid > 0) kill(pid, SIGTERM);
        int status = 0;
        while (pid > 0 && waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
        g_child = 0;
        if (pid < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
            say("service: the program ended badly (%s %d) after %d s", WIFSIGNALED(status) ? "signal" : "exit", WIFSIGNALED(status) ? WTERMSIG(status) : WEXITSTATUS(status), (int)((nowMs() - t0) / 1000));
            for (int i = 0; i < 50 && !g_stop; ++i) usleep(100000);   // not again at once: a page tries on and on
        }
    }
    say("service: stopped");
    return 0;
}

// ---- the files behind the program (scripts/pack_remote.py puts them at its end) --------------------------------------
// The end of the file: the pack, its size (8 hex digits), "NBTPACK1". The pack: "<path>\n<size>\n<data>" for each file.
// Written into the root folder at the start, unless this very pack is there already (so the files can be edited).
bool unpack(const Str& exe) {
    Str all;
    if (!readFile(exe, &all) || all.size() < 16 || all.compare(all.size() - 8, 8, "NBTPACK1") != 0) return false;
    const size_t size = strtoul(all.substr(all.size() - 16, 8).c_str(), 0, 16);
    if (size > all.size() - 16) return false;
    const Str pack = all.substr(all.size() - 16 - size, size), id = web::base64(web::sha1(pack));
    Str have;
    if (readFile(g_root + "/pack.id", &have) && have == id) return true;
    mkdir(g_root.c_str(), 0755);
    unsigned files = 0;
    for (size_t i = 0; i < pack.size();) {
        const size_t a = pack.find('\n', i), b = a == Str::npos ? a : pack.find('\n', a + 1);
        if (b == Str::npos) return false;
        const Str name = pack.substr(i, a - i);
        const size_t n = strtoul(pack.substr(a + 1, b - a - 1).c_str(), 0, 10);
        if (name.empty() || name[0] == '/' || !web::safePath(name) || n > pack.size() - b - 1) return false;
        for (size_t s = name.find('/'); s != Str::npos; s = name.find('/', s + 1))
            mkdir((g_root + "/" + name.substr(0, s)).c_str(), 0755);
        if (!writeFile(g_root + "/" + name, pack.substr(b + 1, n))) {
            say("web: %s/%s could not be written: %s", g_root.c_str(), name.c_str(), strerror(errno));
            return false;
        }
        i = b + 1 + n;
        ++files;
    }
    writeFile(g_root + "/pack.id", id);
    say("web: %u files written to %s", files, g_root.c_str());
    return true;
}

// ---- languages (as Apollo's services/language) -----------------------------------------------------------------------
struct Language { Str stem, name, nativeName; };
Map g_texts;

void loadLanguage() {
    g_texts.clear();
    std::vector<Str> files(1, WEBUI);
    for (const char* const* f = kFeatures; *f; ++f) files.push_back(*f);
    for (size_t i = 0; i < files.size(); ++i) {
        Str s;
        Map m;
        const Str path = g_root + "/lang/" + g_conf.language + "/" + files[i] + ".json";
        if (!readFile(path, &s)) continue;   // English: the texts are their own keys
        if (!web::Json::parse(s, &m)) { say("language: %s is no valid JSON", path.c_str()); continue; }
        for (Map::const_iterator t = m.begin(); t != m.end(); ++t) g_texts[t->first] = t->second;
    }
}
Str tr(const Str& key, const char* dflt = 0) {
    Map::const_iterator i = g_texts.find(key);
    return i != g_texts.end() ? i->second : dflt ? Str(dflt) : key;
}
std::vector<Language> languages() {
    std::vector<Language> l;
    Str s;
    Map m;
    if (!readFile(g_root + "/lang/map.json", &s) || !web::Json::parse(s, &m)) return l;
    if (DIR* d = opendir((g_root + "/lang").c_str())) {
        while (struct dirent* e = readdir(d)) {
            const Str stem = e->d_name;
            if (!m.count(stem + "/name")) continue;
            const Language x = { stem, m[stem + "/name"], m[stem + "/nativeName"] };
            l.push_back(x);
        }
        closedir(d);
    }
    return l;
}
bool knownLanguage(const Str& stem) {
    const std::vector<Language> l = languages();
    for (size_t i = 0; i < l.size(); ++i) if (l[i].stem == stem) return true;
    return false;
}

// ---- the picture -----------------------------------------------------------------------------------------------------
pthread_mutex_t g_shotMx = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t g_shotCv = PTHREAD_COND_INITIALIZER;
struct Shot {
    bool ok;
    Str error;
    frame::Image image;
    frame::Rect changed;      // against the one before; empty: the same
    Str part;                 // that as QOI
    int readMs, stillMs;      // until the file appeared (the screen read back), until it was whole (the screen goes on)
    int workMs, packMs;       // all of it; of that: as QOI
    int waitMs, queueMs;      // before it: for the new frame (and the turn); between the GPU and the packing
    long long ended;          // when it was ready
    bool gpu, idle;           // from the GPU; nothing new was on the screen, so no picture
    unsigned frames;          // how many the screen has shown since the one before
    Shot() : ok(false), readMs(0), stillMs(0), workMs(0), packMs(0), waitMs(0), queueMs(0), ended(0), gpu(false), idle(false), frames(0) {}
};
Shot g_shot;
bool g_shotAsked = false, g_shotDone = false, g_shotRuns = false;   // under g_shotMx, as the next ones
long long g_eagerUntil = 0;           // until then one picture after the other, without being asked, as there are new frames
pthread_cond_t g_shotFree = PTHREAD_COND_INITIALIZER;   // g_shot has been taken
// any thread: a picture (or why not) for the main thread; waits until that has taken the one before: none may get lost, the
// next one is only what changed since
void publish(Shot* s) {
    s->ended = nowMs();
    pthread_mutex_lock(&g_shotMx);
    while (g_shotDone && !g_stop) pthread_cond_wait(&g_shotFree, &g_shotMx);
    g_shot.image.swap(s->image);
    g_shot.part.swap(s->part);
    g_shot.ok = s->ok;
    g_shot.error = s->error;
    g_shot.changed = s->changed;
    g_shot.readMs = s->readMs;
    g_shot.stillMs = s->stillMs;
    g_shot.workMs = s->workMs;
    g_shot.packMs = s->packMs;
    g_shot.waitMs = s->waitMs;
    g_shot.queueMs = s->queueMs;
    g_shot.ended = s->ended;
    g_shot.frames = s->frames;
    g_shot.gpu = s->gpu;
    g_shot.idle = s->idle;
    g_shotDone = true;
    pthread_mutex_unlock(&g_shotMx);
    if (write(g_wake[1], "s", 1) != 1) {}
}

bool wholePng(const char* path) {   // written to its end
    const int fd = open(path, O_RDONLY);
    if (fd < 0) return false;
    char b[12];
    const bool ok = lseek(fd, -12, SEEK_END) > 45 && read(fd, b, 12) == 12 && memcmp(b, "\0\0\0\0IEND", 8) == 0;
    close(fd);
    return ok;
}
void priority(int most) {   // this thread's: 8 is below iDrive's (nbt_decoder's screen reader)
#ifdef __QNX__
    int policy;
    struct sched_param sp;
    if (pthread_getschedparam(pthread_self(), &policy, &sp) != 0) return;
    sp.sched_priority = most;
    pthread_setschedparam(pthread_self(), policy, &sp);
#else
    (void)most;
#endif
}
#ifdef __QNX__
void* g_wal = 0;
typedef void* (*wal_create_fn)();
typedef void (*wal_screenshot_fn)(void*, const char*);
wal_screenshot_fn g_screenshot = 0;
Str screenOpen() {   // in the picture thread
    void* lib = dlopen("/opt/sys/lib/libwal_nvidia.so", RTLD_NOW | RTLD_GLOBAL);
    if (!lib) return Str("libwal_nvidia.so: ") + dlerror();
    const wal_create_fn create = (wal_create_fn)dlsym(lib, "_ZN3wal15WalHmiInterface9createPtrEv");
    g_screenshot = (wal_screenshot_fn)dlsym(lib, "_ZN3wal15WalHmiInterface10screenshotEPKc");
    if (!create || !g_screenshot) return "libwal_nvidia.so has no screenshot()";
    g_wal = create();
    return g_wal ? "" : "no connection to the window server";
}
void screenAsk(const char* path) { g_screenshot(g_wal, path); }
#else   // on a PC: the pictures given with --pictures, one after the other
std::vector<Str> g_fake;
size_t g_fakeAt = 0;
Str screenOpen() { return g_fake.empty() ? "no --pictures" : ""; }
void screenAsk(const char* path) {
    Str s;
    usleep(150000);
    readFile(g_fake[g_fakeAt++ % g_fake.size()], &s);
    writeFile(path, s);
}
#endif

// ---- the window server's memory (wal_grab.h, wal_fast.hpp) -------------------------------------------------------------
#ifdef __QNX__
class ServerMemory : public walfast::Memory {
public:
    ServerMemory() : fd_(-1), pid_(-1) {
        DIR* d = opendir("/proc");
        struct dirent* e;
        while (d && fd_ < 0 && (e = readdir(d)) != 0) {
            struct { procfs_debuginfo info; char buf[512]; } map;
            if (e->d_name[0] < '1' || e->d_name[0] > '9') continue;
            const Str as = Str("/proc/") + e->d_name + "/as";
            const int fd = ::open(as.c_str(), O_RDONLY);
            if (fd < 0) continue;
            memset(&map, 0, sizeof(map));
            const bool ok = devctl(fd, DCMD_PROC_MAPDEBUG_BASE, &map, sizeof(map), 0) == EOK;
            map.buf[sizeof(map.buf) - 1] = 0;
            const char* const name = strrchr(map.info.path, '/') ? strrchr(map.info.path, '/') + 1 : map.info.path;
            const bool found = ok && !strcmp(name, "WalServer");
            ::close(fd);
            if (found) { fd_ = ::open(as.c_str(), O_RDWR); pid_ = atoi(e->d_name); }
        }
        if (d) closedir(d);
    }
    ~ServerMemory() { if (fd_ >= 0) ::close(fd_); }
    bool found() const { return fd_ >= 0; }
    int pid() const { return pid_; }
    bool status(procfs_status* s) { return devctl(fd_, DCMD_PROC_TIDSTATUS, s, sizeof(*s), 0) == EOK; }
    bool read(uint32_t at, void* p, int n) {
        if (lseek(fd_, (off_t)at, SEEK_SET) != (off_t)at) return false;
        for (int got = 0; got < n;) { const int k = (int)::read(fd_, (char*)p + got, (size_t)(n - got)); if (k <= 0) return false; got += k; }
        return true;
    }
    bool write(uint32_t at, const void* p, int n) { return lseek(fd_, (off_t)at, SEEK_SET) == (off_t)at && ::write(fd_, p, (size_t)n) == n; }
private:
    int fd_, pid_;
};

ServerMemory* g_server = 0;   // the one for as long as we run, once the picture thread has it: a second one for writing cannot be opened (car 2026-12-16)

bool g_fastWanted = false;   // main thread: still to be done, after the first picture
int g_fastTries = 0;
void tuneServer(ServerMemory* m, bool fast) {
    uint32_t base = 0;
    g_fastWanted = false;
    if (!m->found()) { if (fast) say("screen: fast: the window server's memory cannot be opened: %s", strerror(errno)); return; }
    if (!fast && walfast::look(m, &base) != walfast::kFast) return;
    errno = 0;
    const Str err = walfast::set(m, fast);
    if (fast && err == "not yet" && ++g_fastTries < 5) g_fastWanted = true;   // zlib is found after the first picture: again then
    else if (err.empty()) say("screen: the window server %s", fast ? "packs its pictures fast now (a setting in its memory, until this ends)" : "is as it was again");
    else say("screen: fast: %s%s%s", err.c_str(), errno ? ": " : "", errno ? strerror(errno) : "");
}
void tuneServer(bool fast) {   // main thread, never while a picture is being taken
    ServerMemory* const own = g_server ? 0 : new ServerMemory();
    tuneServer(own ? own : g_server, fast);
    delete own;
}

// The window server's open() of our path (wal_grab.h): the pixels are taken while it waits for the answer, which is always
// an error. This thread runs at the priority of who asks, and does nothing else.
#define GRAB_PATH "/dev/nbt-remote-screen"
struct Grab { bool done; Str error; std::vector<uint32_t> gl; unsigned w, h, server; long long asked, answered; Grab() : done(false), w(0), h(0), server(0), asked(0), answered(0) {} };
pthread_mutex_t g_grabMx = PTHREAD_MUTEX_INITIALIZER;
Grab g_grab;                 // under g_grabMx
bool g_grabbing = false;     // the path is served
int readServer(void* m, unsigned at, void* to, unsigned n) { return ((ServerMemory*)m)->read(at, to, (int)n); }
Str grab(ServerMemory* m, int pid, int tid, Grab* g) {
    if (!m->found() || m->pid() != pid) return "it was not the window server that asked";
    procfs_status st;
    memset(&st, 0, sizeof(st));
    st.tid = tid;
    if (!m->status(&st) || (int)st.tid != tid) return Str("its thread cannot be looked at: ") + strerror(errno);
    unsigned stack[WAL_STACK / 4], n = WAL_STACK;
    if (st.stkbase && st.sp < st.stkbase + st.stksize && st.stkbase + st.stksize - st.sp < n) n = (unsigned)(st.stkbase + st.stksize - st.sp) & ~3u;
    if (!m->read((uint32_t)st.sp, stack, (int)n)) return Str("its stack cannot be read: ") + strerror(errno);
    struct wal_picture p;
    if (const char* err = wal_find(readServer, m, stack, n, 0, &p)) return err;
    g->w = p.width;
    g->h = p.height;
    g->server = p.server;
    g->gl.resize(p.width * p.height);
    if (!m->read(p.pixels, &g->gl[0], (int)(p.width * p.height * 4))) return Str("its pixels cannot be read: ") + strerror(errno);
    const uint32_t one = 1;
    m->write(p.height_at, &one, 4);   // if not: its PNG goes nowhere, only slowly
    return "";
}
int onOpen(resmgr_context_t* ctp, io_open_t* msg, RESMGR_HANDLE_T*, void*) {
    if (!(msg->connect.ioflag & (_IO_FLAG_RD | _IO_FLAG_WR))) return ENOENT;   // a stat, ls
    static Grab g;   // its memory stays for the next
    g.asked = nowMs();
    g.error = grab(g_server, ctp->info.pid, ctp->info.tid, &g);
    g.answered = nowMs();
    pthread_mutex_lock(&g_grabMx);
    g_grab.gl.swap(g.gl);
    g_grab.error = g.error;
    g_grab.w = g.w;
    g_grab.h = g.h;
    g_grab.server = g.server;
    g_grab.asked = g.asked;
    g_grab.answered = g.answered;
    g_grab.done = true;
    pthread_mutex_unlock(&g_grabMx);
    return EACCES;
}
void* grabThread(void* a) {
    dispatch_context_t* ctp = (dispatch_context_t*)a;
    for (;;) {
        dispatch_context_t* const got = dispatch_block(ctp);
        if (got) { ctp = got; dispatch_handler(ctp); }
    }
    return 0;
}
Str grabOpen() {   // "" or why not
    static resmgr_connect_funcs_t connect;
    static resmgr_io_funcs_t io;
    static iofunc_attr_t attr;
    resmgr_attr_t r;
    g_server = new ServerMemory();
    if (!g_server->found()) return Str("its memory cannot be opened: ") + strerror(errno);
    dispatch_t* const d = dispatch_create();
    if (!d) return Str("dispatch_create: ") + strerror(errno);
    memset(&r, 0, sizeof(r));
    r.nparts_max = 1;
    r.msg_max_size = 2048;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect, _RESMGR_IO_NFUNCS, &io);
    connect.open = onOpen;
    iofunc_attr_init(&attr, S_IFCHR | 0666, 0, 0);
    if (resmgr_attach(d, &r, GRAB_PATH, _FTYPE_ANY, _RESMGR_FLAG_BEFORE, &connect, &io, &attr) < 0) return Str(GRAB_PATH ": ") + strerror(errno);
    dispatch_context_t* const c = dispatch_context_alloc(d);
    pthread_t t;
    if (!c || pthread_create(&t, NULL, grabThread, c) != 0) return "no thread";
    return "";
}

// The screen from the GPU (nv_screen.hpp), after the first pictures of the window server's have shown that it is the same.
// In the picture thread. A GPU that never ends a copy would keep that thread: then the main thread starts another one, which
// does without (gpuWatch).
bool g_gpuWanted = true;                  // not --no-gpu
volatile bool g_gpuGivenUp = false;
long long g_gpuSince = 0;                 // under g_shotMx: a call into the GPU's libraries runs since then; 0: none
pthread_t g_shotThread;
struct OwnMemory { static int read(void*, unsigned at, void* to, unsigned n) { memcpy(to, (const void*)at, n); return 1; } };
void lowPriority() { priority(8); }
class GpuScreen {
public:
    GpuScreen() : pictures_(this, this, lowPriority), half_(0), way_(-1), tries_(0), opened_(false), told_(false) {}
    bool ready() const { return way_ >= 0 && !g_gpuGivenUp; }
    // own: the window server's picture of just now
    void learn(unsigned server, const frame::Image& own) {
        if (!g_gpuWanted || g_gpuGivenUp || way_ >= 0) return;
        const char* err = 0;
        if (!opened_) {
            const long long t0 = nowMs();
            err = surface_.open(readServer, g_server, server);
            if (!err) { begin(); err = copier_.open(OwnMemory::read, 0); end(); }
            if (!err) say("screen: the GPU is open after %d ms", (int)(nowMs() - t0));
            opened_ = true;
        }
        int w = 0, h = 0, best = 0;
        const uint32_t* px = 0;
        if (!err) err = copy(&px, &w, &h);
        if (err) { giveUp(err); return; }
        if (!tries_) say("screen: the GPU's copy: %s", copier_.note().c_str());
        if (w != own.w || h != own.h) { giveUp("its surface has another size"); return; }
        way_ = nv::match(px, own, &best);
        if (way_ >= 0) {
            pictures_.order(way_);
            say("screen: from the GPU from now on, without stopping the screen (%d %% the same as the window server's, order %d)", best, way_);
        }
        else if (++tries_ >= 40) giveUp(("its picture is not the window server's: only " + num(best) + " % the same").c_str());
    }
    // the next picture; false: not from the GPU any more
    bool next(bool asked, bool eager) {
        const char* const err = pictures_.next(asked, eager ? shots::kFrameMs : 0);
        if (err) giveUp(err);
        return !err;
    }
    void idle() { pictures_.idle(); }
    void show(const frame::Rect& r, frame::Image* out) { pictures_.show(r, out); }
    // for the pipeline: where the pictures come from
    bool frames(uint32_t* n) { return surface_.frames(readServer, g_server, n); }
    const char* copy(const uint32_t** px, int* w, int* h) {
        uint32_t image = 0;
        nv::Desc d;
        const char* err = surface_.front(readServer, g_server, &image);
        if (!err) err = nv::exportImage(readServer, g_server, image, &d);
        if (err) return err;
        if (!told_) { told_ = true; say("screen: the window server's: %s, %d x %d, format %08x, layout %04x", surface_.text().c_str(), d.w, d.h, d.format, d.layout); }
        begin();
        half_ ^= 1;
        err = copier_.take(d, half_, &raw_[half_], px);
        end();
        *w = d.w;
        *h = d.h;
        return err;
    }
    // and where they go
    void picture(Picture* p) {
        Shot s;
        s.ok = s.gpu = true;
        s.image.w = p->w;
        s.image.h = p->h;
        s.part.swap(p->part);
        s.changed = p->changed;
        s.waitMs = p->waited;
        s.readMs = p->copied;
        s.queueMs = p->queued;
        s.packMs = p->packed;
        s.workMs = p->all;
        s.frames = p->frames;
        publish(&s);
    }
    void nothing() { Shot s; s.ok = s.gpu = s.idle = true; publish(&s); }
private:
    static void begin() { pthread_mutex_lock(&g_shotMx); g_gpuSince = nowMs(); pthread_mutex_unlock(&g_shotMx); }
    static void end() {
        pthread_mutex_lock(&g_shotMx);
        g_gpuSince = 0;
        pthread_mutex_unlock(&g_shotMx);
        if (g_gpuGivenUp) for (;;) pause();
    }
    void giveUp(const char* why) { g_gpuGivenUp = true; say("screen: not from the GPU: %s%s; the window server's pictures go on", why, copier_.code() ? (" (" + num(copier_.code()) + ")").c_str() : ""); }
    nv::Surface surface_;
    nv::Copier copier_;
    Pipeline<GpuScreen, GpuScreen> pictures_;
    std::vector<uint32_t> raw_[2];
    int half_, way_, tries_;
    bool opened_, told_;
};
GpuScreen g_gpu;
#else
bool g_fastWanted = false;
void tuneServer(bool fast) { if (fast) say("screen: fast only in the car"); }
#endif

void* shotThread(void*) {
    const Str open = screenOpen();
    const char* const path = g_picture.c_str();
    frame::Image last, spare;         // spare: the memory of an older one, for the next
    if (!open.empty()) say("screen: %s", open.c_str());
#ifdef __QNX__
    else {
        const Str err = g_server ? Str() : grabOpen();
        g_grabbing = err.empty();
        if (g_grabbing) say("screen: pictures straight from the window server's memory");
        else say("screen: not straight from the window server: %s; with its PNG instead", err.c_str());
    }
#endif
    long long lastStart = 0;
    for (;;) {
        pthread_mutex_lock(&g_shotMx);
        g_shotRuns = false;
        while (!g_shotAsked && !(nowMs() < g_eagerUntil && !g_stop)) pthread_cond_wait(&g_shotCv, &g_shotMx);
        const bool asked = g_shotAsked, eager = nowMs() < g_eagerUntil;
        g_shotAsked = false;
        g_shotRuns = true;
        pthread_mutex_unlock(&g_shotMx);
#ifdef __QNX__
        if (g_gpu.ready()) {
            const long long gap = (long long)(1000 / g_conf.maxFps) - (nowMs() - lastStart);
            if (eager && gap > 0 && gap <= 1000) usleep((useconds_t)gap * 1000);
            lastStart = nowMs();
            last = frame::Image();
            if (g_gpu.next(asked, eager)) continue;
        }
        g_gpu.idle();
#else
        (void)asked; (void)lastStart;
#endif
        if (eager) { pthread_mutex_lock(&g_shotMx); g_eagerUntil = 0; pthread_mutex_unlock(&g_shotMx); }   // only from the GPU
        const long long began = nowMs();
        Shot s;
        Str data;
        s.image.swap(spare);
        s.error = open;
        if (open.empty()) {
            struct stat st;
            bool file = true;
#ifdef __QNX__
            if (g_grabbing) {
                const long long t0 = nowMs();
                static Grab g;   // its pixels' memory goes round: here, g_grab, onOpen (no new one while the screen waits)
                g.done = false;
                pthread_mutex_lock(&g_grabMx);
                g_grab.done = false;
                pthread_mutex_unlock(&g_grabMx);
                screenAsk(GRAB_PATH);
                while (!g.done && nowMs() - t0 < 10000) {
                    usleep(1000);
                    pthread_mutex_lock(&g_grabMx);
                    if (g_grab.done) {
                        g.gl.swap(g_grab.gl);
                        g.error = g_grab.error;
                        g.w = g_grab.w;
                        g.h = g_grab.h;
                        g.server = g_grab.server;
                        g.asked = g_grab.asked;
                        g.answered = g_grab.answered;
                        g.done = true;
                        g_grab.done = false;
                    }
                    pthread_mutex_unlock(&g_grabMx);
                }
                if (!g.done) g.error = "it did not ask within 10 s";
                if (g.error.empty()) {
                    file = false;
                    s.readMs = (int)(g.asked - t0);
                    s.stillMs = (int)(g.answered - t0);
                    s.image.w = (int)g.w;
                    s.image.h = (int)g.h;
                    frame::fromGl(&g.gl[0], &s.image);
                    g_gpu.learn(g.server, s.image);
                    priority(8);
                } else {
                    g_grabbing = false;
                    say("screen: not straight from the window server: %s; with its PNG instead", g.error.c_str());
                }
            }
#endif
            if (file) {
                unlink(path);   // the window server does not cut an older, longer file
                const long long t1 = nowMs();
                screenAsk(path);
                while (stat(path, &st) != 0 && nowMs() - t1 < 10000) usleep(2000);
                s.readMs = (int)(nowMs() - t1);
                while (!wholePng(path) && nowMs() - t1 < 10000) usleep(2000);
                s.stillMs = (int)(nowMs() - t1);
                priority(8);
                if (!readFile(path, &data)) s.error = "the window server wrote no picture within 10 s";
                else if (!frame::readPng(data, &s.image)) s.error = "the window server's picture is broken or not complete after 10 s";
            }
            unlink(path);
        }
        if (s.error.empty()) {
            s.ok = true;
            s.changed = frame::changed(last, s.image);
            if (!s.changed.empty()) {
                last = s.image;
                const long long t0 = nowMs();
                s.part = frame::writeQoi(s.image, s.changed);
                s.packMs = (int)(nowMs() - t0);
            }
        }
        priority(10);
        s.workMs = (int)(nowMs() - began);
        publish(&s);
        spare.swap(s.image);
    }
    return 0;
}


// ---- the controller --------------------------------------------------------------------------------------------------
ccs::Controller g_controller;
volume::Volume g_volume;
#ifdef __QNX__
nbt::most::Client* g_most = 0;
pthread_mutex_t g_ctrlMx = PTHREAD_MUTEX_INITIALIZER;
uint16_t g_src = 0, g_dst = 0;        // under g_ctrlMx: the controller's and iDrive's addresses, from its messages
struct Seen { bool key, turn, config; uint8_t k[7], t[7]; };
Seen g_seen = { false, false, false, { 0 }, { 0 } };   // its last key, turn and confirmation of a configuration, not looked at yet
bool g_awake = false;                 // iDrive has had a message of the controller (it drops the first one)
void onE5(const nbt::most::View& m, void*) {   // MOST thread: the real controller's messages, not ours
    if (m.op != 0xC || !m.data || !g_most || m.src == g_most->deviceId() || m.dst == g_most->deviceId()) return;
    if (m.src >= 0x2000 && m.src <= 0x2FFF) {   // a program of the head unit: nbt_knob's own keys (car 2026-12-16: 2067)
        // ... except the controller's periodic status (E5/0F C06, every 2 s), which only the controller sends (none of
        // our programs does) and which goes to iDrive: iDrive's address. In the car it comes from 3002 (below); in the
        // emulator the controller is a program's device (2002), and without this the keys went to the car's 2021
        // instead of the emulator's iDrive (2003; owner 2026-12-21)
        if (m.fkt == 0xC06) {
            pthread_mutex_lock(&g_ctrlMx);
            if (!g_dst) g_dst = m.dst;
            pthread_mutex_unlock(&g_ctrlMx);
        }
        return;
    }
    if (m.fkt == 0xC30 && m.inst == 1) {
        pthread_mutex_lock(&g_ctrlMx);
        g_seen.config = true;
        g_seen.turn = false;   // one before it counts no more
        pthread_mutex_unlock(&g_ctrlMx);
        if (write(g_wake[1], "c", 1) != 1) {}
        return;
    }
    if (m.fkt != 0xC20 && m.fkt != 0xC10 && m.fkt != 0xC06) return;
    pthread_mutex_lock(&g_ctrlMx);
    if (m.fkt == 0xC06 ? !g_src : m.inst == 1) { g_src = m.src; g_dst = m.dst; }
    if (m.fkt != 0xC06 && m.inst == 1 && m.len >= 7 && m.data[2] != 0xFF) {
        (m.fkt == 0xC20 ? g_seen.key : g_seen.turn) = true;
        memcpy(m.fkt == 0xC20 ? g_seen.k : g_seen.t, m.data, 7);
        g_awake = true;
    }
    pthread_mutex_unlock(&g_ctrlMx);
}
struct Panel { uint8_t fb, op; uint16_t fkt, src, dst; uint8_t d[64]; size_t n; };
std::vector<Panel> g_panel;           // under g_ctrlMx: volume knob, audio master, connection master messages
bool g_carPdc = false;                // under g_ctrlMx: ZGW 3002 says real car PDC is active (C0/03 fkt C22)
bool g_connSub = false;               // subscribed to 100E 03/00 fkt C03 notifications (main thread)
void onMostLink(nbt::most::LinkState s, void*) {
    if (s == nbt::most::kUp) { if (write(g_wake[1], "m", 1) != 1) {} }
}
void onPanel(const nbt::most::View& m, void*) {   // MOST thread
    if (!m.data || !m.len || !g_most) return;
    if (m.fblock == 0x15 && ((m.fkt != volume::kKnob && m.fkt != volume::kMute) || m.src == g_most->deviceId() ||
                             (m.src >= 0x2000 && m.src <= 0x2FFF))) return;
    Panel q = { m.fblock, m.op, m.fkt, m.src, m.dst, { 0 }, m.len < sizeof(q.d) ? m.len : sizeof(q.d) };
    memcpy(q.d, m.data, q.n);
    pthread_mutex_lock(&g_ctrlMx);
    if (g_panel.size() < 64) g_panel.push_back(q);
    pthread_mutex_unlock(&g_ctrlMx);
    if (write(g_wake[1], "v", 1) != 1) {}
}
void onPdc(const nbt::most::View& m, void*) {     // MOST thread
    if (m.src != 0x3002 || !m.data || m.len < 2) return;
    pthread_mutex_lock(&g_ctrlMx);
    if (!g_dst && m.dst >= 0x2000 && m.dst <= 0x2FFF) g_dst = m.dst;
    g_carPdc = (m.data[1] == 1);
    pthread_mutex_unlock(&g_ctrlMx);
}
void connNotify(bool set) {
    if (!g_most || g_most->state() != nbt::most::kUp) return;
    const uint16_t me = (uint16_t)g_most->deviceId();
    nbt::most::Msg m;
    m.txType = 0; m.varTag = 1; m.varVal = 0;
    m.dst = volume::kConnMaster; m.src = me;
    m.fblock = 0x03; m.inst = 0x00; m.fkt = 0x001; m.opType = 0x0; m.hdrTag = 0xFFFFu;
    const uint8_t d[5] = { (uint8_t)(set ? 0x01 : 0x02), (uint8_t)(me >> 8), (uint8_t)me, 0x0C, 0x03 };
    m.data.assign(d, d + 5);
    if (g_most->send(m)) {
        g_connSub = set;
        if (set) {
            m.fkt = 0xC03; m.opType = 0x1; m.data.clear();
            g_most->send(m);
        }
    }
}
bool carPdc() {
    pthread_mutex_lock(&g_ctrlMx);
    const bool on = g_carPdc;
    pthread_mutex_unlock(&g_ctrlMx);
    return on;
}
// Opening/closing PDC from the browser: ZGW 3002 broadcasts C0/03 fkt C22 Status to HmiMain3D (2021/2023) every 2 s
// ({00 00} off, {01 01} on). Sending C22 {01 01} to iDrive runs CMacroKeysController::onParkingActivationMode on
// tHMI_Main, which calls activateMacroApplication(parkApp, true) through our plugin hook (aa_entry_plugin.cpp).
// After 250 ms we send {00 00} so CMacroKeysController resets its cached mode to 0 (the hook keeps PDC open while
// g_pdcManual is set) so a second click toggles PDC back off cleanly.
bool pdcC22(bool active) {
    if (!g_most || g_most->state() != nbt::most::kUp) return false;
    nbt::most::Msg m;
    pthread_mutex_lock(&g_ctrlMx);
    const uint16_t dst = g_dst ? g_dst : 0x2021;
    pthread_mutex_unlock(&g_ctrlMx);
    m.txType = 0; m.varTag = 1; m.varVal = 0;
    m.src = 0x3002; m.dst = dst;
    m.fblock = 0xC0; m.inst = 0x03; m.fkt = 0xC22; m.opType = 0xC; m.hdrTag = 0xFFFFu;
    const uint8_t d[2] = { (uint8_t)(active ? 0x01 : 0x00), (uint8_t)(active ? 0x01 : 0x00) };
    m.data.assign(d, d + 2);
    return g_most->send(m);
}
bool pdcCloseReal() {
    if (!g_most || g_most->state() != nbt::most::kUp) return false;
    nbt::most::Msg m;
    m.txType = 0; m.varTag = 1; m.varVal = 0;
    m.src = (uint16_t)g_most->deviceId(); m.dst = 0x3002;
    m.fblock = 0xC0; m.inst = 0x03; m.fkt = 0xC05; m.opType = 0x0; m.hdrTag = 0xFFFFu;
    const uint8_t d[2] = { 0x01, 0x10 };   // CIDPK_Init_Menueaus
    m.data.assign(d, d + 2);
    return g_most->send(m);
}
void volumeSync() {
    if (!g_connSub && g_most && g_most->state() == nbt::most::kUp) connNotify(true);
    std::vector<Panel> got;
    pthread_mutex_lock(&g_ctrlMx);
    got.swap(g_panel);
    g_volume.idriveAt(g_dst);
    pthread_mutex_unlock(&g_ctrlMx);
    const long long now = nowMs();
    for (size_t i = 0; i < got.size(); ++i) {
        if (got[i].fb == 0x20) g_volume.level(got[i].d, got[i].n, now);
        else if (got[i].fb == 0x03 && got[i].fkt == 0xC03) g_volume.connections(got[i].d, got[i].n);
        else if (got[i].fb == 0x03) g_volume.muteAck(got[i].fkt, got[i].op);
        else if (!g_volume.busy()) g_volume.seen(got[i].fkt, got[i].src, got[i].dst, got[i].d[0], now);   // busy: it may be our own
    }
}
bool volumeSend(const volume::Out& o) {
    if (!g_most || g_most->state() != nbt::most::kUp) return false;
    nbt::most::Msg m;
    m.txType = 0; m.varTag = 1; m.varVal = 0;
    m.src = (o.fb == 0x20 || o.fb == 0x03) ? (uint16_t)g_most->deviceId() : o.src;
    m.dst = o.dst;
    m.fblock = o.fb; m.inst = o.inst; m.fkt = o.fkt; m.opType = o.op; m.hdrTag = 0xFFFFu;
    m.data.assign(o.d, o.d + o.n);
    return g_most->send(m);
}
Str controllerOpen() {
    g_most = new nbt::most::Client();
    g_most->addLinkListener(&onMostLink, NULL);
    if (!g_most->addRoute(0xE5, nbt::most::kAny, nbt::most::kAny, 0xC, &onE5, NULL)) return "no MOST route";
    if (!g_most->addRoute(0x15, 0x0C, nbt::most::kAny, 0xC, &onPanel, NULL) ||
        !g_most->addRoute(0x20, 0x00, 0xC08, 0xC, &onPanel, NULL) ||
        !g_most->addRoute(0x03, 0x00, 0xC03, 0xC, &onPanel, NULL) ||
        !g_most->addRoute(0x03, 0x00, 0x053, 0xD, &onPanel, NULL) ||
        !g_most->addRoute(0x03, 0x00, 0x054, 0xD, &onPanel, NULL)) return "no MOST route for the volume";
    if (!g_most->addRoute(0xC0, 0x03, 0xC22, 0xC, &onPdc, NULL)) return "no MOST route for PDC";
    return g_most->start("nbt_remote") ? "" : "no connection to the MOST server";
}
bool sendAll(const std::vector<ccs::Out>& out);
void controllerSync() {   // ours go on from the real controller's counters and position
    pthread_mutex_lock(&g_ctrlMx);
    const Seen s = g_seen;
    g_seen.key = g_seen.turn = g_seen.config = false;
    pthread_mutex_unlock(&g_ctrlMx);
    std::vector<ccs::Out> out;
    if (s.key) g_controller.seen(0xC20, s.k);
    if (s.config) g_controller.configured(nowMs(), &out);
    if (s.turn) g_controller.seen(0xC10, s.t);
    sendAll(out);
}
bool controllerSend(const ccs::Out& o) {
    if (!g_most || g_most->state() != nbt::most::kUp) return false;
    nbt::most::Msg m;
    pthread_mutex_lock(&g_ctrlMx);
    m.src = g_src ? g_src : 0x3002;   // as nbt_knob without a message of the controller yet
    m.dst = g_dst ? g_dst : 0x2021;
    const bool awake = g_awake;
    g_awake = true;
    pthread_mutex_unlock(&g_ctrlMx);
    m.txType = 0; m.varTag = 1; m.varVal = 0;
    m.fblock = 0xE5; m.inst = 0x01; m.opType = 0xC; m.hdrTag = 0xFFFFu;
    if (!awake) {
        const ccs::Out w = ccs::Controller::wake();
        m.fkt = w.fkt;
        m.data.assign(w.d, w.d + 7);
        g_most->send(m);
        usleep(100000);
    }
    m.fkt = o.fkt;
    m.data.assign(o.d, o.d + 7);
    return g_most->send(m);
}
#else
bool g_connSub = false;
void connNotify(bool) {}
void volumeSync() {}
bool carPdc() { return false; }
bool pdcC22(bool active) { say("MOST C0/03 C22 C to 2021: %s", active ? "01 01" : "00 00"); return true; }
bool pdcCloseReal() { say("MOST C0/03 C05 0 to 3002: 01 10"); return true; }
bool volumeSend(const volume::Out& o) {   // the tests: simulate AudioMaster & ConnectionMaster answers
    say("MOST %02X/%02X %03X %X to %04X: %02x %02x", o.fb, o.inst, o.fkt, o.op, o.dst, o.d[0], o.n > 1 ? o.d[1] : 0);
    static int level = 40;
    static bool muted = false;
    if (o.fb == 0x20 && o.fkt == volume::kVolActual) {
        level += o.op == 0x03 ? 2 : -2;
        if (level < 0) level = 0;
        if (level > 100) level = 100;
        const uint8_t d[5] = { 1, 0, (uint8_t)level, 0, 100 };
        g_volume.level(d, 5, nowMs());
    } else if (o.fb == 0x03 && (o.fkt == volume::kBuildConn || o.fkt == volume::kRemoveConn)) {
        muted = (o.fkt == volume::kBuildConn);
        g_volume.muteAck(o.fkt, 0xD);
        const uint8_t cOn[5] = { 0, 0, 0, 8, 0 }, cOff[2] = { 0, 0 };
        g_volume.connections(muted ? cOn : cOff, muted ? 5 : 2);
    }
    return true;
}
Str controllerOpen() { return ""; }
void controllerSync() {}
bool controllerSend(const ccs::Out& o) {
    say("MOST E5/01 %03X C: %02x %02x %02x %02x %02x %02x %02x", o.fkt, o.d[0], o.d[1], o.d[2], o.d[3], o.d[4], o.d[5], o.d[6]);
    return true;
}
#endif
bool sendAll(const std::vector<ccs::Out>& out) {
    bool ok = true;
    for (size_t i = 0; i < out.size(); ++i) ok = controllerSend(out[i]) && ok;
    return ok;
}

// ---- the phone's page -----------------------------------------------------------------------------------------------
#ifdef __QNX__
#define RAM3 "/fs/ram3/"
#else
#define RAM3 "/tmp/nbt-ram3/"   // the tests
#endif
#define HIDDEN_FILE RAM3 "nbt-aa-hidden"   // the HMI plugin's, there from its start on while its page is not in front
bool pageInstalled() { return access(RAM3 "nbt-aa-state", F_OK) == 0; }
bool pageInFront() { return pageInstalled() && access(HIDDEN_FILE, F_OK) != 0; }
bool phoneRuns() {   // native_service writes the state every 2 s
    struct stat st;
    Str state;
    return stat(RAM3 "nbt-aa-state", &st) == 0 && time(NULL) - st.st_mtime < 15 && readFile(RAM3 "nbt-aa-state", &state) &&
           state.find("state=running") != Str::npos;
}
bool holdShows() { return pageInstalled() && access("/var/opt/hmi/data/rw/NbtAndroidAutoRT/hold-back-off", F_OK) != 0; }
void touch(const char* path) { const int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644); if (fd >= 0) close(fd); }
bool phoneLine(const Str& line) {   // into native_service's input FIFO, as nbt_knob's keys
    const int fd = open(RAM3 "nbt-aa-native/input.fifo", O_WRONLY | O_NONBLOCK);
    if (fd < 0) return false;
    const bool ok = write(fd, line.data(), line.size()) == (ssize_t)line.size();
    close(fd);
    return ok;
}
bool toPhone(int key, bool down) {
    const int fd = open(RAM3 "nbt-aa-native/input.fifo", O_WRONLY | O_NONBLOCK);
    if (fd < 0) return false;
    const Str line = "K " + num(ccs::phoneKey(key)) + (down ? " 1\n" : " 0\n");
    const bool ok = write(fd, line.data(), line.size()) == (ssize_t)line.size();
    close(fd);
    return ok;
}
int g_way[ccs::kKeys];              // where the key that is down went, its release goes there too
long long g_backAt = 0;            // BACK went down then and waits to be a short or a long one; 0: none does

// ---- connections -----------------------------------------------------------------------------------------------------
enum { kOnTheirWay = 2 };   // pictures: the next one goes out before the page has shown the one before, no more: never a queue of old ones
enum { kMaxConns = 32, kIdleMs = 60000, kHoldMs = 20000 };
// Something that may take long, for one request: in a thread of its own; the answer is sent when it is there, or after kJobMs
// that there is none.
struct Job {
    enum Kind { kFolder, kReboot } kind;
    Str arg, answer;
    long long since;
    bool done, left;              // under g_jobMx; left: nobody waits for it any more
};
struct Upload {                  // a file on its way in: straight to the disk
    Str to, tmp, error;           // error: the rest is read all the same, then said so: closed before that, the browser would not see why
    int refused;                  // the same for 401 and 403: it sends a file without the login first, and again after the 401
    bool update, program, look;   // program: make it executable; look: when it begins like one
    bool srm;                     // an update: install the global SRM support too
    Str start;                    // its first bytes
    char slot;                    // an update: into this one, 0: the one that does not run
    int fd;
    long long left;
    Upload() : refused(0), update(false), program(false), look(false), srm(false), slot(0), fd(-1), left(0) {}
    ~Upload() { if (fd >= 0) { close(fd); unlink(tmp.c_str()); } }
};
struct Conn {
    int fd;
    Str in, out, peer;
    size_t sent;
    bool ws, closing;
    bool view;                // ws: its page shows the picture
    double fps;               // ws: pictures a second its page wants
    long long have;           // ws: the picture its page shows or is being sent (-1: none)
    int sending;              // ws: how many are on their way, their page has not said yet that it shows them
    bool waits;               // http: GET /stream waits for the next picture
    bool keep;
    long long last;
    std::map<int, long long> held;   // ws: its keys that are down, since when
    term::Terminal* shell;    // ws /terminal: its shell
    bool sound;               // ws /sound: it only listens
    bool mic;                 // ws /mic: its page sends its microphone
    bool sniffed;             // its first byte has been looked at: 0x16 is TLS
    tls::Session* tls;        // https: its TLS
    unsigned statsMs;         // ws: how often it wants the statistics; 0: not
    Upload* upload;           // http: POST /upload, /update
    Job* job;                 // http: waits for it
    int file;                 // http: GET /download: the rest of it is still to be sent
    long long fileLeft;
    Str drive;                // ws: the Route Simulation's drive as its parts come (routeDrive)
    unsigned clusterSeen[2];  // ws: the simulated cluster's scene and list versions its page has (clusterWork)
    Conn() : fd(-1), sent(0), ws(false), closing(false), view(false), fps(0), have(-1), sending(0), waits(false), keep(false), last(0), shell(0), sound(false), mic(false), sniffed(false), tls(0), statsMs(0), upload(0), job(0), file(-1), fileLeft(0) { clusterSeen[0] = clusterSeen[1] = 0; }
    ~Conn() { delete shell; delete upload; delete tls; if (file >= 0) close(file); }
};
std::vector<Conn*> g_conns;
shots::Plan g_plan;
frame::Image g_image;                 // the picture; from the GPU: only the parts asked for with image()
bool g_imageGpu = false;
const frame::Image& image(const frame::Rect& r) {
#ifdef __QNX__
    if (g_imageGpu) g_gpu.show(r, &g_image);
#else
    (void)r;
#endif
    return g_image;
}
frame::History g_history;
Str g_part, g_whole, g_screenError;   // its change against the one before as QOI, all of it (made when asked for) as a PNG
long long g_seq = 0, g_imageAt = 0;
int g_readMs = 0, g_stillMs = 0;

void respond(Conn* c, int code, const char* what, const Str& type, const Str& body, const Str& extra = "") {
    c->out += "HTTP/1.1 " + num(code) + " " + what + "\r\nContent-Type: " + type + "\r\nContent-Length: " +
              num((long long)body.size()) + "\r\nConnection: " + (c->keep ? "keep-alive" : "close") + "\r\n" + extra + "\r\n";
    c->out += body;
    if (!c->keep) c->closing = true;
}
void respondError(Conn* c, int code, const char* what) { respond(c, code, what, "text/plain; charset=utf-8", Str(what) + "\n"); }
void redirect(Conn* c, const Str& to) { respond(c, 303, "See Other", "text/plain", "", "Location: " + to + "\r\n"); }
Str back(const char* tab, const Str& msg) { return Str("/?p=") + tab + (msg.empty() ? Str() : "&msg=" + web::urlEncode(tr(msg))); }
void wsSend(Conn* c, const Str& action, const Str& data) {
    if (c->ws && !c->sound && !c->closing) c->out += web::wsFrame(web::kWsText, "{\"action\":" + web::Json::quote(action) + ",\"data\":" + data + "}");
}
const Str& wholePicture() {
    if (g_whole.empty()) g_whole = frame::writePng(image(g_image.all()), g_image.all());
    return g_whole;
}
void respondPicture(Conn* c) {
    respond(c, 200, "OK", "image/png", wholePicture(), "Cache-Control: no-store\r\nX-Seq: " + num(g_seq) + "\r\nX-Still-Ms: " + num(g_stillMs) + "\r\n");
}
// seq (4 bytes), then 2 bytes each: x, y, width, height of the part, width, height of the screen, ms until it was read back,
// ms the screen stood still, 1 when the QOI is all of the screen, with pixels that stay as they are, and the part only where the
// others are; all little endian; then the part as QOI
Str pictureMessage(const frame::Rect& r, const Str& part, bool whole) {
    const int v[] = { (int)(g_seq & 0xFFFF), (int)(g_seq >> 16 & 0xFFFF), r.x, r.y, r.w, r.h, g_image.w, g_image.h, g_readMs, g_stillMs, whole };
    Str m;
    for (size_t i = 0; i < sizeof(v) / sizeof(v[0]); ++i) { const int x = v[i] > 0xFFFF ? 0xFFFF : v[i]; m += (char)(x & 0xFF); m += (char)(x >> 8 & 0xFF); }
    return m + part;
}
void offer(Conn* c) {   // the newest picture, when the page has shown the last one: never a queue of old ones
    if (!c->ws || !c->view || c->closing || c->sending >= kOnTheirWay || !g_seq || c->have == g_seq) return;
    const frame::Rect r = g_history.since(c->have, g_image);
    c->out += web::wsFrame(web::kWsBinary, c->have == g_seq - 1 && !g_part.empty() ? pictureMessage(r, g_part, g_imageGpu)
                           : pictureMessage(r, frame::writeQoi(image(r), r), false));
    c->have = g_seq;
    ++c->sending;
}

// what the last pictures took, step by step, for the Statistics page
class Steps {
public:
    Steps() : n_(0) {}
    void add(long long now, const Shot& s) {
        const int v[kSteps] = { (int)(now % 1000000000), s.waitMs, s.readMs, s.queueMs, s.packMs, (int)(now - s.ended), (int)s.frames, (int)(s.part.size() / 1024), s.gpu, !s.changed.empty() };
        memcpy(v_[n_++ % kKept], v, sizeof(v));
    }
    Str json() const {
        Str o = "[";
        for (unsigned i = n_ > kKept ? n_ - kKept : 0; i < n_; ++i) {
            o += o.size() > 1 ? ",[" : "[";
            for (int k = 0; k < kSteps; ++k) o += (k ? "," : "") + num(v_[i % kKept][k]);
            o += "]";
        }
        return o + "]";
    }
private:
    enum { kSteps = 10, kKept = 40 };
    int v_[kKept][kSteps];
    unsigned n_;
};
Steps g_steps;
// ---- the statistics ---------------------------------------------------------------------------------------------------
// A thread of its own, only while a page shows them; otherwise it waits without a timer.
pthread_mutex_t g_statsMx = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t g_statsCv = PTHREAD_COND_INITIALIZER;
unsigned g_statsMs = 0;           // under g_statsMx, as the next one
Str g_statsText;
bool g_statsThread = false;
void* statsThread(void*) {
    stats::Reader reader;
    for (;;) {
        pthread_mutex_lock(&g_statsMx);
        while (!g_statsMs) pthread_cond_wait(&g_statsCv, &g_statsMx);
        pthread_mutex_unlock(&g_statsMx);
        const long long t0 = nowMs();
        const Str text = stats::Reader::json(reader.read());
        pthread_mutex_lock(&g_statsMx);
        g_statsText = text;
        pthread_mutex_unlock(&g_statsMx);
        if (write(g_wake[1], "t", 1) != 1) {}
        for (;;) {                // in short steps: another interval counts at once
            pthread_mutex_lock(&g_statsMx);
            const unsigned ms = g_statsMs;
            pthread_mutex_unlock(&g_statsMx);
            const long long left = t0 + ms - nowMs();
            if (!ms || left <= 0) break;
            usleep((useconds_t)(left > 200 ? 200 : left) * 1000);
        }
    }
    return 0;
}
void statsWanted() {              // the shortest interval any page wants
    unsigned ms = 0;
    for (size_t i = 0; i < g_conns.size(); ++i) if (g_conns[i]->statsMs && (!ms || g_conns[i]->statsMs < ms)) ms = g_conns[i]->statsMs;
    pthread_mutex_lock(&g_statsMx);
    if (ms != g_statsMs) { g_statsMs = ms; pthread_cond_signal(&g_statsCv); }
    pthread_mutex_unlock(&g_statsMx);
    pthread_t t;
    if (ms && !g_statsThread) g_statsThread = pthread_create(&t, NULL, statsThread, NULL) == 0;
}
void statsSend() {
    Str text;
    pthread_mutex_lock(&g_statsMx);
    text.swap(g_statsText);
    pthread_mutex_unlock(&g_statsMx);
    if (text.empty()) return;
    text.insert(1, "\"own\":" + num((long long)getpid()) + ",\"pictures\":" + g_steps.json() + ",");
    for (size_t i = 0; i < g_conns.size(); ++i) if (g_conns[i]->statsMs && g_conns[i]->out.size() < 256 * 1024) wsSend(g_conns[i], "stats", text);
}

#define UPDATE_FILE RAM3 "nbt-update.pkg"
#define SLOT_INFO "/fs/ram3/nbt-aa-slot-info"

// ---- what may take long -------------------------------------------------------------------------------------------------
enum { kJobs = 8, kJobMs = 25000 };
pthread_mutex_t g_jobMx = PTHREAD_MUTEX_INITIALIZER;
int g_jobs = 0;                   // under g_jobMx
char slotInUse() {                // the loader's word; without it the one it would take
    const char s = update::runningSlot(Str(settings::g_top) + SLOT_INFO);
    return s ? s : settings::slotSelected();
}
Str rebootNow() {                 // as the plugin's Reboot: nbt_reset of the version in use; {"ok":, "message":}
    Str log;
    const Str slot(1, slotInUse()), prog = settings::g_top + Str(RT_DIR "/slot-") + slot + "/nbt_reset";
    int rc = -1;
    if (access(prog.c_str(), X_OK) == 0) {
        const Str file = settings::g_top + Str("/fs/ram3/nbt-reboot.log");
        rc = system((prog + " > " + file + " 2>&1").c_str());
        readFile(file, &log);
    } else log = "no nbt_reset in slot-" + slot;
    log = web::trim(log);
    say("web: reboot: %s", log.c_str());
    return Str("{\"ok\":") + (rc == 0 ? "true" : "false") + ",\"message\":" + web::Json::quote(log.substr(log.rfind('\n') == Str::npos ? 0 : log.rfind('\n') + 1)) + "}";
}
void* jobThread(void* a) {
    Job* const j = (Job*)a;
    const Str answer = j->kind == Job::kFolder ? folder::json(j->arg) : rebootNow();
    pthread_mutex_lock(&g_jobMx);
    --g_jobs;
    j->answer = answer;
    j->done = true;
    const bool mine = j->left;
    pthread_mutex_unlock(&g_jobMx);
    if (mine) delete j;
    else if (write(g_wake[1], "j", 1) != 1) {}
    return 0;
}
void jobStart(Conn* c, Job::Kind kind, const Str& arg) {
    pthread_mutex_lock(&g_jobMx);
    const bool room = g_jobs < kJobs;
    g_jobs += room;
    pthread_mutex_unlock(&g_jobMx);
    Job* const j = new Job();
    j->kind = kind;
    j->arg = arg;
    j->since = nowMs();
    j->done = j->left = false;
    pthread_t t;
    if (room && pthread_create(&t, NULL, jobThread, j) == 0) { pthread_detach(t); c->job = j; return; }
    if (room) { pthread_mutex_lock(&g_jobMx); --g_jobs; pthread_mutex_unlock(&g_jobMx); }
    delete j;
    respondError(c, 503, "Service Unavailable");
}
void jobLeave(Conn* c) {          // its connection is gone, or it has waited long enough
    pthread_mutex_lock(&g_jobMx);
    const bool done = c->job->done;
    c->job->left = true;
    pthread_mutex_unlock(&g_jobMx);
    if (done) delete c->job;
    c->job = 0;
}
bool jobAnswer(Conn* c) {         // true: answered
    pthread_mutex_lock(&g_jobMx);
    const bool done = c->job->done;
    pthread_mutex_unlock(&g_jobMx);
    if (!done && nowMs() - c->job->since < kJobMs) return false;
    const Str answer = done ? c->job->answer : "{\"path\":" + web::Json::quote(c->job->arg) + ",\"ok\":false,\"message\":" + web::Json::quote(tr("No answer.")) + ",\"error\":" + web::Json::quote(tr("No answer.")) + "}";
    jobLeave(c);
    respond(c, 200, "OK", "application/json", answer, "Cache-Control: no-store\r\n");
    return true;
}

// GET /download?path=: any file that is one, in pieces (flushOut)
void download(Conn* c, const Str& path) {
    struct stat st;
    const int fd = path.empty() || folder::special(path) ? -1 : open(path.c_str(), O_RDONLY | O_NONBLOCK);
    if (fd < 0 || fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        if (fd >= 0) close(fd);
        respondError(c, 404, "Not Found");
        return;
    }
    const Str name = path.substr(path.rfind('/') + 1);
    c->out += "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: " + num((long long)st.st_size) + "\r\nConnection: close\r\nCache-Control: no-store\r\n"
              "Content-Disposition: attachment; filename*=UTF-8''" + web::urlEncode(name) + "\r\n\r\n";
    c->closing = true;
    c->file = fd;
    c->fileLeft = (long long)st.st_size;
    say("web: %s reads %s", c->peer.c_str(), path.c_str());
}

// ---- files and new versions --------------------------------------------------------------------------------------------
struct Update {                   // under g_updateMx
    enum State { kNone, kRuns, kDone, kFailed };
    State state;
    Str lines, message;           // lines: JSON strings with commas
    bool changed;
    Update() : state(kNone), changed(false) {}
};
pthread_mutex_t g_updateMx = PTHREAD_MUTEX_INITIALIZER;
Update g_update;
bool updateRuns() { pthread_mutex_lock(&g_updateMx); const bool r = g_update.state == Update::kRuns; pthread_mutex_unlock(&g_updateMx); return r; }
struct UpdateLog : update::Log {
    void line(const Str& text) {
        say("update: %s", text.c_str());
        pthread_mutex_lock(&g_updateMx);
        g_update.lines += (g_update.lines.empty() ? "" : ",") + web::Json::quote(text);
        g_update.changed = true;
        pthread_mutex_unlock(&g_updateMx);
        if (write(g_wake[1], "u", 1) != 1) {}
    }
};
void* updateThread(void* wanted) {
    UpdateLog log;
    update::Package* const p = new update::Package();
    log.line("Checking the file");
    char slot = 0;
    const size_t flags = (size_t)wanted;
    const char wantedSlot = (char)(flags & 0xff);
    const bool srm = (flags & 0x100) != 0;
    Str err = update::readPackage(UPDATE_FILE, p);
    unlink(UPDATE_FILE);
    if (err.empty()) {
        const char* const root = getenv("NBT_UPDATE_ROOT");   // the tests
        err = update::install(*p, root ? root : "", root ? Str(root) + SLOT_INFO : Str(SLOT_INFO), wantedSlot, srm, &log, &slot);
    }
    const Str version = p->version;
    delete p;
    say("update: %s", err.empty() ? "installed, from the next start of the head unit on" : err.c_str());
    pthread_mutex_lock(&g_updateMx);
    g_update.state = err.empty() ? Update::kDone : Update::kFailed;
    g_update.message = err.empty() ? version + (slot ? Str(" (slot ") + (char)(slot - 'a' + 'A') + ")" : Str(" (slot not in use)")) : err;
    g_update.changed = true;
    pthread_mutex_unlock(&g_updateMx);
    if (write(g_wake[1], "u", 1) != 1) {}
    return 0;
}
void updateTell(Conn* only) {     // all pages when something has changed; or one that has just come
    pthread_mutex_lock(&g_updateMx);
    static const char* const names[] = { "none", "runs", "done", "failed" };
    const bool tell = only ? g_update.state != Update::kNone : g_update.changed;
    const Str text = Str("{\"state\":\"") + names[g_update.state] + "\",\"message\":" + web::Json::quote(tr(g_update.message)) + ",\"lines\":[" + g_update.lines + "]}";
    if (!only) g_update.changed = false;
    pthread_mutex_unlock(&g_updateMx);
    if (!tell) return;
    if (only) wsSend(only, "update", text);
    else for (size_t i = 0; i < g_conns.size(); ++i) if (!g_conns[i]->shell) wsSend(g_conns[i], "update", text);
}

// ---- the terminal ------------------------------------------------------------------------------------------------------
// WebSocket /terminal?cols=&rows=: to the shell text messages, "0" and what is typed, "1<cols>,<rows>" the size; from it
// binary ones, its output as it is.
enum { kShells = 8, kShellAhead = 256 * 1024 };   // no more output is read while the page has so much to come
Str g_exe;
void terminalBegins(Conn* c, const web::Request& r) {
    Map f = web::fields(r.query);
    int n = 0;
    for (size_t i = 0; i < g_conns.size(); ++i) n += g_conns[i]->shell != 0;
    c->shell = new term::Terminal();
    const Str err = n >= kShells ? Str("too many terminals") : c->shell->start(g_exe, atoi(f["cols"].c_str()), atoi(f["rows"].c_str()));
    say("web: %s opened a terminal%s%s", c->peer.c_str(), err.empty() ? "" : ": ", err.c_str());
    if (!err.empty()) { c->out += web::wsFrame(web::kWsBinary, err + "\r\n") + web::wsFrame(web::kWsClose, Str()); c->closing = true; }
}
void terminalTyped(Conn* c, const Str& d) {
    int cols, rows;
    if (d[0] == '0') c->shell->type(d.substr(1));
    else if (d[0] == '1' && sscanf(d.c_str() + 1, "%d,%d", &cols, &rows) == 2) c->shell->size(cols, rows);
}
void terminalWrote(Conn* c) {
    Str d;
    if (c->closing) return;
    if (!c->shell->read(&d)) { say("web: the terminal of %s ended", c->peer.c_str()); c->out += web::wsFrame(web::kWsClose, Str()); c->closing = true; }
    else if (!d.empty()) c->out += web::wsFrame(web::kWsBinary, d);
}

// ---- the sound of CarPlay / Android Auto (sound.hpp) ------------------------------------------------------------------------
void volumeTell(Conn* c);
enum { kSoundMs = 20, kSoundAhead = 96 * 1024 };   // how often it is looked at; what may wait for a slow page (half a second)
sound::Reader g_sound;
bool g_listened = false;
bool soundPump() {                // true: somebody listens
    bool any = false;
    for (size_t i = 0; i < g_conns.size(); ++i) any = any || (g_conns[i]->sound && !g_conns[i]->mic && !g_conns[i]->closing);
    if (!any) {
        if (g_listened) { g_sound.stop(); say("web: nobody listens any more"); }
        return g_listened = false;
    }
    if (!g_sound.listen()) { if (!g_listened) say("web: no memory for the sound: %s", strerror(errno)); return g_listened = true; }
    g_listened = true;
    std::vector<Str> got;
    g_sound.read(&got);
    for (size_t k = 0; k < got.size(); ++k) {
        const Str m = web::wsFrame(web::kWsBinary, got[k]);
        for (size_t i = 0; i < g_conns.size(); ++i) {
            Conn* const c = g_conns[i];
            if (c->sound && !c->mic && !c->closing && c->out.size() - c->sent < kSoundAhead) c->out += m;
        }
    }
    return true;
}

// ---- the web page's microphone (mic_tap.h): pieces of 16 kHz mono, 16 bit, as they come --------------------------------
struct nbt_mic* g_mic = 0;
void micWrite(const Str& d) {
    if (!g_mic) {
        const int fd = shm_open(NBT_MIC_NAME, O_RDWR | O_CREAT, 0644);
        struct stat st;
        void* p = MAP_FAILED;
        if (fd >= 0 && fstat(fd, &st) == 0 && (st.st_size >= (off_t)sizeof(*g_mic) || ftruncate(fd, sizeof(*g_mic)) == 0))
            p = mmap(0, sizeof(*g_mic), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (fd >= 0) close(fd);
        if (p == MAP_FAILED) { say("web: no memory for the microphone: %s", strerror(errno)); return; }
        g_mic = (struct nbt_mic*)p;
        g_mic->rate = NBT_MIC_RATE;
        __sync_synchronize();
        g_mic->magic = NBT_MIC_MAGIC;
    }
    const size_t n = d.size() / 2;
    const uint32_t w = g_mic->wpos;
    for (size_t i = 0; i < n && i < NBT_MIC_FRAMES / 2; ++i) {
        int16_t v;
        memcpy(&v, d.data() + 2 * i, 2);
        g_mic->ring[(w + i) & (NBT_MIC_FRAMES - 1)] = v;
    }
    __sync_synchronize();
    g_mic->wpos = w + (uint32_t)(n < NBT_MIC_FRAMES / 2 ? n : NBT_MIC_FRAMES / 2);
    g_mic->stamp_ms = nbt_mic_now();
}

// POST /upload?path=/fs/ram3/x[&program=1|auto], POST /update[?slot=a|b]: the body is the file itself
Str uploadOpen(Upload* u, long long size) {
    if (u->to.size() < 2 || u->to[0] != '/' || u->to.size() > 500 || u->to[u->to.size() - 1] == '/' || u->to.find('\0') != Str::npos) return "The place to write to must be a full path with a file name.";
    const Str folder = u->to.substr(0, u->to.rfind('/') + 1);
    struct stat st;
    if (stat(folder.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) return "There is no such folder.";
    if (stat(u->to.c_str(), &st) == 0 && !S_ISREG(st.st_mode)) return "There is something there that is not a file.";
    struct statvfs v;
    if (statvfs(folder.c_str(), &v) == 0 && (double)v.f_bavail * v.f_frsize < (double)size + 1024 * 1024) return "There is not enough space.";
    u->tmp = u->to + ".upload";
    u->fd = open(u->tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, u->program ? 0755 : 0644);
    return u->fd < 0 ? Str(strerror(errno)) : Str();
}
bool allowed(const Conn* c, const web::Request& r) {
    return web::authorized(r.header("authorization"), g_conf.user + ":" + g_conf.password);
}
void refuse(Conn* c) { respond(c, 401, "Unauthorized", "text/plain", "Unauthorized\n", "WWW-Authenticate: Basic realm=\"" APP_NAME "\"\r\n"); }
void uploadEnd(Conn* c) {
    Upload* const u = c->upload;
    if (u->refused) {
        if (u->refused == 401) refuse(c);
        else respondError(c, u->refused, "Forbidden");
        delete u;
        c->upload = 0;
        return;
    }
    if (u->look && folder::program(u->start.data(), u->start.size())) u->program = true;
    if (u->fd >= 0) {
        bool ok = fsync(u->fd) == 0;
        ok = close(u->fd) == 0 && ok;
        u->fd = -1;
        if (ok && chmod(u->tmp.c_str(), u->program ? 0755 : 0644) == 0 && rename(u->tmp.c_str(), u->to.c_str()) == 0) say("web: %s wrote %s", c->peer.c_str(), u->to.c_str());
        else { u->error = strerror(errno); unlink(u->tmp.c_str()); }
    }
    if (u->error.empty() && u->update) {
        pthread_mutex_lock(&g_updateMx);
        g_update = Update();
        g_update.state = Update::kRuns;
        pthread_mutex_unlock(&g_updateMx);
        pthread_t t;
        if (pthread_create(&t, NULL, updateThread, (void*)((size_t)u->slot | (u->srm ? 0x100 : 0))) == 0) pthread_detach(t);
        else { u->error = strerror(errno); pthread_mutex_lock(&g_updateMx); g_update.state = Update::kNone; pthread_mutex_unlock(&g_updateMx); }
    }
    const bool ok = u->error.empty();
    respond(c, 200, "OK", "application/json", "{\"ok\":" + Str(ok ? "true" : "false") + ",\"message\":" + web::Json::quote(!ok ? tr(u->error) : u->update ? Str() : u->to) + "}", "Cache-Control: no-store\r\n");
    delete u;
    c->upload = 0;
}
void uploadData(Conn* c) {
    Upload* const u = c->upload;
    const size_t n = (long long)c->in.size() > u->left ? (size_t)u->left : c->in.size();
    if (u->start.size() < 4) u->start.append(c->in, 0, n < 4 ? n : 4);
    for (size_t at = 0; at < n && u->fd >= 0;) {
        const ssize_t w = write(u->fd, c->in.data() + at, n - at);
        if (w > 0) { at += (size_t)w; continue; }
        if (w < 0 && errno == EINTR) continue;
        u->error = strerror(errno);
        close(u->fd);
        u->fd = -1;
        unlink(u->tmp.c_str());
    }
    c->in.erase(0, n);
    u->left -= (long long)n;
    if (!u->left) uploadEnd(c);
}
bool uploadBegins(Conn* c) {      // false: something else
    if (c->in.compare(0, 8, "POST /up") != 0) return false;
    web::Request r;
    const long n = web::parseRequest(c->in, &r, true);
    if (n <= 0 || (r.path != "/upload" && r.path != "/update")) return false;
    c->keep = false;
    c->in.erase(0, (size_t)n);
    const Str length = r.header("content-length");
    char* e = 0;
    const long long size = strtoll(length.c_str(), &e, 10);
    if (length.empty() || *e || size <= 0) { respondError(c, 411, "Length Required"); return true; }
    Map f = web::fields(r.query);
    Upload* const u = c->upload = new Upload();
    u->left = size;
    u->refused = !allowed(c, r) ? 401 : !web::sameOrigin(r) ? 403 : 0;
    u->update = r.path == "/update";
    u->program = f["program"] == "1";
    u->look = f["program"] == "auto";
    u->srm = u->update && f["srm"] == "1";
    u->slot = u->update && (f["slot"] == "a" || f["slot"] == "b") ? f["slot"][0] : (char)0;
    u->to = u->update ? Str(UPDATE_FILE) : f["path"];
    if (u->refused) { if (size > update::kMaxPacked) u->left = 0; }
    else if (u->update && updateRuns()) u->error = "An update is being installed already.";
    else if (u->update && size > update::kMaxPacked) u->error = "This is not an installer of NBT Android Auto / CarPlay.";
    else u->error = uploadOpen(u, size);
    if (web::lower(r.header("expect")).find("100-continue") != Str::npos) c->out += "HTTP/1.1 100 Continue\r\n\r\n";
    return true;
}

// ---- pages -----------------------------------------------------------------------------------------------------------
void addTexts(Map* t) { t->insert(g_texts.begin(), g_texts.end()); }
void addKeys(Map* t) { for (const ccs::Name* n = ccs::names(); n->token; ++n) (*t)[n->token] = num(n->key); }
Str packageVersion() {   // the installed NBT Android Auto / CarPlay
    Str slot, v;
    if (!readFile(RT_DIR "/slot", &slot)) return "-";
    slot = "slot-" + web::trim(slot).substr(0, 1);
    return readFile(Str(RT_DIR "/") + slot + "/version", &v) ? web::trim(v).substr(0, 80) + " (" + slot + ")" : Str("-");
}
Str uptime() {
    const char* const english = "Uptime: %02d day(s), %02d hour(s), %02d minute(s), %02d second(s).";
    Str mask = tr("_uptimeMask", english);
    int n = 0;   // a language file's mask: only with its four %02d
    for (size_t i = mask.find('%'); i != Str::npos; i = mask.find('%', i + 1)) n = mask.compare(i, 4, "%02d") == 0 ? n + 1 : 99;
    if (n != 4) mask = english;
    const long long up = nowMs() / 1000;
    char b[300];
    snprintf(b, sizeof(b), mask.c_str(), (int)(up / 86400), (int)(up / 3600 % 24), (int)(up / 60 % 60), (int)(up % 60));
    return b;
}
Str pageHtml() {
    const Str www = g_root + "/wwwroot/";
    Str html, navs, tabs, s;
    addFile(www + "default.html", &html);
    for (const char* const* f = kFeatures; *f; ++f) { addFile(www + "default_navs_" + *f + ".html", &navs); addFile(www + "default_tabs_" + *f + ".html", &tabs); }
    Map t;
    t["_proj_name"] = "nbt_remote";
    t["_proj_repo"] = "https://github.com/valinet/nbt-aacp";
    t["_proj_commit"] = NBT_COMMIT;
    t["_proj_commit_dt"] = NBT_COMMIT_DATE;
    t["_proj_compiledOn"] = NBT_COMPILED_ON;
    t["_systemUptime"] = uptime();
    t["_appName"] = APP_NAME;
    t["_vendorName"] = VENDOR_NAME;
    t["_packageVersion"] = packageVersion();
    const char running = update::runningSlot(SLOT_INFO);
    for (char x = 'a'; x <= 'b'; ++x) {
        Str v;
        t[Str("_slot") + x] = web::escape((readFile(Str(RT_DIR "/slot-") + x + "/version", &v) && !web::trim(v).empty() ? web::trim(v).substr(0, 80) : Str("-")) + (running == x ? " - " + tr("running now") : Str()));
    }
    t["_streamAddress"] = g_conf.stream;
    t["_additionalStylesheets"] = "<link rel=\"stylesheet\" href=\"/static/joystick.css\" />\n    <link rel=\"stylesheet\" href=\"/static/xterm.css\" />\n    <link rel=\"stylesheet\" href=\"/static/leaflet/leaflet.css\" />";
    t["_additionalScripts"] = "<script type=\"text/javascript\" src=\"/static/xterm.js\"></script>\n    <script type=\"text/javascript\" src=\"/static/addon-fit.js\"></script>\n    <script type=\"text/javascript\" src=\"/static/leaflet/leaflet.js\"></script>";
    Str options;
    const std::vector<Language> l = languages();
    for (int sel = 1; sel >= 0; --sel)   // the one in use first
        for (size_t i = 0; i < l.size(); ++i)
            if ((l[i].stem == g_conf.language) == (sel == 1))
                options += "<option value=\"" + l[i].stem + "\"" + (sel ? " selected" : "") + ">" + l[i].nativeName + " - " +
                           l[i].name + "</option>";
    t["_languageOptions"] = options;
    addKeys(&t);
    addTexts(&t);
    t["_additionalNavs"] = web::replaceTokens(navs, t);
    t["_additionalTabs"] = web::replaceTokens(tabs, t);
    return web::replaceTokens(html, t);
}
Str pageScript() {
    const Str www = g_root + "/wwwroot/static/";
    Str js, code;
    addFile(www + "index.js", &js);
    for (const char* const* f = kFeatures; *f; ++f) addFile(www + *f + ".js", &code);
    Map t;
    char f[32];
    snprintf(f, sizeof(f), "%g", g_conf.fps);
    t["_fps"] = f;
    snprintf(f, sizeof(f), "%g", g_conf.maxFps);
    t["_maxFps"] = f;
    t["_statsMs"] = num((long long)g_conf.statsMs);
    const char running = update::runningSlot(SLOT_INFO);
    t["_slotRunning"] = running ? Str(1, running) : Str("-");
    t["_streamAddress"] = g_conf.stream;
    t["_withSocket"] = "true";
    addKeys(&t);
    addTexts(&t);
    for (Map::iterator i = t.begin(); i != t.end(); ++i) {   // the texts stand in "..." there
        const Str q = web::Json::quote(i->second);
        i->second = q.substr(1, q.size() - 2);
    }
    t["_restOfCode"] = web::replaceTokens(code, t);
    return web::replaceTokens(js, t);
}
void respondFile(Conn* c, const web::Request& r) {
    const Str path = g_root + "/wwwroot" + r.path;
    struct stat st;
    if (!web::safePath(r.path) || stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) { respondError(c, 404, "Not Found"); return; }
    const Str tag = "\"" + num((long long)st.st_size) + "-" + num((long long)st.st_mtime) + "\"";
    const Str cache = "Cache-Control: no-cache\r\nETag: " + tag + "\r\n";   // asked for each time, sent only when changed
    if (r.header("if-none-match") == tag) {
        c->out += Str("HTTP/1.1 304 Not Modified\r\nConnection: ") + (c->keep ? "keep-alive" : "close") + "\r\n" + cache + "\r\n";
        if (!c->keep) c->closing = true;
        return;
    }
    Str s;
    if (!readFile(path, &s)) { respondError(c, 500, "Internal Server Error"); return; }
    respond(c, 200, "OK", web::mime(r.path), s, cache);
}
bool saveSetting(const char* key, const Str& value) {
    Str text;
    if (!readFile(g_confPath, &text)) text = "# nbt_remote (docs/REMOTE.md); restart it after a change by hand\n";
    return writeFile(g_confPath, conf::change(text, key, value));
}
void post(Conn* c, const web::Request& r) {
    Map f = web::fields(r.body);
    if (r.path == "/password") {
        const Str now = f["newPassword"];
        conf::Conf test;
        Str msg;
        if (f["currentPassword"] != g_conf.password)
            msg = "The supplied current password does not match the current password of the system. Double check your input and try again.";
        else if (now != f["confirmNewPassword"])
            msg = "The supplied new password and confirmation password do not match. Double check your input and try again.";
        else if (!conf::set(&test, "password", now).empty() || web::trim(now) != now)
            msg = "The new password needs 1 to 64 printable characters.";
        else if (!saveSetting("password", now)) msg = "Unable to change password. Please try again later.";
        else { g_conf.password = now; say("web: %s changed the password", c->peer.c_str()); }
        redirect(c, back("password", msg));
    } else if (r.path == "/language") {
        if (!knownLanguage(f["language"]) || !saveSetting("language", f["language"])) {
            redirect(c, back("language", "An error has occured while saving your changes. Please try again later."));
            return;
        }
        g_conf.language = f["language"];
        loadLanguage();
        redirect(c, back("language", ""));
    } else if (r.path == "/uninstall") {
        const char* const root = getenv("NBT_UPDATE_ROOT");
        const Str err = updateRuns() ? Str("An update is being installed already.")
                                     : update::queueUninstall(root ? root : "");
        if (!err.empty()) say("web: %s uninstall request failed: %s", c->peer.c_str(), err.c_str());
        else say("web: %s queued an uninstall", c->peer.c_str());
        respond(c, err.empty() ? 200 : 500, err.empty() ? "OK" : "Internal Server Error", "application/json",
                Str("{\"ok\":") + (err.empty() ? "true" : "false") + ",\"message\":" + web::Json::quote(err) + "}",
                "Cache-Control: no-store\r\n");
    } else if (r.path == "/reboot") {
        say("web: %s reboots the head unit", c->peer.c_str());
        jobStart(c, Job::kReboot, "");
    } else if (r.path == "/menu") {              // a control of the plugin's menu: its action, its value
        const menu::Did did = menu::act((unsigned)strtoul(f["action"].c_str(), 0, 10), atoi(f["value"].c_str()), f["live"] == "1", slotInUse());
        if (f["live"] != "1") say("web: %s: menu, action %s, value %s%s", c->peer.c_str(), f["action"].c_str(), f["value"].c_str(), did == menu::kUnknown ? ": unknown" : "");
        if (did == menu::kUnknown) respondError(c, 404, "Not Found");
        else if (did == menu::kReboot) jobStart(c, Job::kReboot, "");
        else if (did == menu::kUninstall) {
            const char* const root = getenv("NBT_UPDATE_ROOT");
            const Str err = updateRuns() ? Str("An update is being installed already.")
                                         : update::queueUninstall(root ? root : "");
            if (!err.empty()) {
                say("web: %s menu uninstall request failed: %s", c->peer.c_str(), err.c_str());
                respond(c, 500, "Internal Server Error", "application/json",
                        Str("{\"ok\":false,\"message\":") + web::Json::quote(err) + "}",
                        "Cache-Control: no-store\r\n");
            } else {
                say("web: %s queued an uninstall and reboots the head unit", c->peer.c_str());
                jobStart(c, Job::kReboot, "");
            }
        } else respond(c, 200, "OK", "application/json", "{\"ok\":true}", "Cache-Control: no-store\r\n");
        if (did == menu::kWebServer) {           // it may end this program: after the answer is out
            const Str script = settings::g_top + Str(RT_DIR "/slot-") + slotInUse() + "/web-server.sh";
            if (system(("(sleep 1; " + script + ") </dev/null >/dev/null 2>&1 &").c_str()) != 0) say("web: %s could not be started", script.c_str());
        }
    } else respondError(c, 404, "Not Found");
}

void request(Conn* c, const web::Request& r) {
    c->keep = web::lower(r.header("connection")).find("close") == Str::npos;
    if (!allowed(c, r)) { refuse(c); return; }
    if (r.method == "POST") {
        if (web::sameOrigin(r)) post(c, r);
        else respondError(c, 403, "Forbidden");
    } else if (r.method != "GET") respondError(c, 405, "Method Not Allowed");
    else if (web::lower(r.header("upgrade")) == "websocket") {
        const Str key = r.header("sec-websocket-key");
        if (key.empty() || !web::sameOrigin(r)) { respondError(c, 403, "Forbidden"); return; }
        c->out += "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " +
                  web::wsAccept(key) + "\r\n\r\n";
        c->ws = true;
        if (r.path == "/terminal") { terminalBegins(c, r); return; }
        if (r.path == "/sound") { c->sound = true; say("web: %s listens", c->peer.c_str()); return; }
        if (r.path == "/mic") { c->sound = c->mic = true; say("web: %s sends its microphone", c->peer.c_str()); return; }
        say("web: %s connected", c->peer.c_str());
        updateTell(c);
        volumeTell(c);
    } else if (r.path == "/" || r.path == "/index.html" || r.path == "/default.html")
        respond(c, 200, "OK", "text/html; charset=utf-8", pageHtml(), "Cache-Control: no-store\r\n");
    else if (r.path == "/static/default.js")
        respond(c, 200, "OK", "text/javascript; charset=utf-8", pageScript(), "Cache-Control: no-store\r\n");
    else if (r.path == "/menu") respond(c, 200, "OK", "application/json", menu::json(slotInUse()), "Cache-Control: no-store\r\n");
    else if (r.path == "/menu.xml") {        // what iDrive itself reads
        Str xml;
        if (readFile(settings::g_top + Str(RT_DIR "/slot-") + slotInUse() + "/NbtAndroidAuto.xml", &xml)) respond(c, 200, "OK", "text/xml; charset=utf-8", xml, "Cache-Control: no-store\r\n");
        else respondError(c, 404, "Not Found");
    } else if (r.path == "/folder" || r.path == "/download") {
        Map f = web::fields(r.query);
        const Str path = folder::clean(f["path"]);
        if (r.path == "/download") download(c, path);
        else if (path.empty()) respondError(c, 400, "Bad Request");
        else jobStart(c, Job::kFolder, path);
    } else if (r.path == "/stream/" + g_conf.stream) {
        if (g_seq && nowMs() - g_imageAt < (long long)(1000 / g_conf.fps)) respondPicture(c);
        else { c->waits = true; g_plan.soon(); }
    } else respondFile(c, r);
}

void keySent(Conn* c, const std::vector<ccs::Out>& out, int key, const char* what) {
    if (out.empty() && key != ccs::kTurnLeft && key != ccs::kTurnRight) return;   // a turn may wait for the knob
    const bool ok = sendAll(out);
    say("key: %s%s%s", ccs::keyName(key), what, ok ? "" : ": NOT sent, no MOST connection");
    if (!ok) wsSend(c, "idrive_error", web::Json::quote(tr("No connection to iDrive's controller bus.")));
    g_plan.key(nowMs());
}
void volumeTell(Conn* c) {        // 0: to all pages
    if (g_volume.level() < 0 && !g_volume.muted()) return;
    const int lv = g_volume.level() < 0 ? 0 : g_volume.level();
    const Str d = "{\"level\":" + num((long long)lv) + ",\"max\":" + num((long long)g_volume.max()) + ",\"muted\":" + (g_volume.muted() ? "true" : "false") +
                  ",\"phone\":" + (g_volume.kind() == 0x19 ? "true" : "false") + "}";
    for (size_t i = 0; i < g_conns.size(); ++i) if (!c || c == g_conns[i]) if (!g_conns[i]->shell) wsSend(g_conns[i], "volume", d);
}
void volumeWork(bool end) {
    std::vector<volume::Out> out;
    volumeSync();
    if (end) g_volume.letGo(&out); else g_volume.tick(nowMs(), &out);
    bool ok = true;
    for (size_t i = 0; i < out.size(); ++i) ok = volumeSend(out[i]) && ok;
    if (g_volume.changed()) volumeTell(0);
    if (g_volume.failed() || !ok) {
        say("volume: %s", ok ? "no answer of the audio master" : "NOT sent, no MOST connection");
        const Str why = web::Json::quote(ok ? tr("The car did not react. Turn its volume knob once, then try again.") : tr("No connection to iDrive's controller bus."));
        for (size_t i = 0; i < g_conns.size(); ++i) if (!g_conns[i]->shell) wsSend(g_conns[i], "volume_error", why);
    }
}
enum { kPdcResetMs = 250 };
long long g_pdcResetAt = 0;         // when to send C22 {00 00} to reset CMacroKeysController's cached mode; 0: idle
void pdcWork(long long now, bool end) {
    if (g_pdcResetAt && (end || now >= g_pdcResetAt)) { g_pdcResetAt = 0; pdcC22(false); }
}
void leavePhone() { touch(RAM3 "nbt-aa-oem"); }   // as CarPlay's BMW icon: nbt_knob and the plugin go to iDrive
void toIdrive(Conn* c, int key, bool down, const char* why) {
    std::vector<ccs::Out> out;
    controllerSync();
    g_controller.key(key, down, &out);
    keySent(c, out, key, why);
}
void keyChanged(Conn* c, int key, bool down, const char* why) {
    const bool page = pageInFront();
    if (down) g_way[key] = ccs::wayOf(key, page, phoneRuns(), holdShows());
    const int way = g_way[key];
    if (way == ccs::kToIdrive) {
        if (down && page && key <= ccs::kTel) { touch(RAM3 "nbt-aa-leave"); touch(HIDDEN_FILE); }   // RADIO, MEDIA, ...: the picture goes at once, as for the driver's
        toIdrive(c, key, down, why);
        return;
    }
    const char* to = "";
    bool ok = true;
    if (way == ccs::kToPhone) { to = " (to the phone)"; ok = toPhone(key, down); }
    else if (way == ccs::kLeave) { to = " (leaves the phone's page)"; if (down) leavePhone(); }
    else if (down) g_backAt = nowMs();
    else if (g_backAt) {   // a short one
        g_backAt = 0;
        if (way == ccs::kBackOnIdrive) {
            toIdrive(c, key, true, " down (short)");
            usleep(60000);
            toIdrive(c, key, false, why);
            return;
        }
        to = " (short: to the phone)";
        ok = toPhone(key, true) && toPhone(key, false);
    }
    say("key: %s%s%s%s", ccs::keyName(key), why, to, ok ? "" : ": NOT taken");
    g_plan.key(nowMs());
}
void backHeld(long long now) {   // a BACK that is a long one now, still down
    if (!g_backAt || now - g_backAt < ccs::kBackLongMs) return;
    g_backAt = 0;
    const bool show = g_way[ccs::kBack] == ccs::kBackOnIdrive;
    bool ok = true;
    if (!show) leavePhone();
    else if (FILE* f = fopen(RAM3 "nbt-aa-show", "w")) { fputs("back", f); ok = fclose(f) == 0; }   // nbt_knob's request for the driver's
    else ok = false;
    say("key: BACK is a long one: %s%s", show ? "opens CarPlay / Android Auto" : "leaves the phone's page", ok ? "" : ": NOT asked");
    g_plan.key(now);
}
void releaseKey(Conn* c, int key, const char* why) {
    c->held.erase(key);
    for (size_t i = 0; i < g_conns.size(); ++i) if (g_conns[i]->held.count(key)) return;   // another page holds it too
    keyChanged(c, key, false, why);
}
// ---- Route Simulation (default_tabs_route_*.html): a drive played back to the phone, parked -----------------------------
// The page makes the drive (OSRM's route in the browser, the car has no internet) and sends it here in parts; whole, it
// becomes the REPLAY_FILE of nbt_carplay (cp_loc_feed.c) and of the Android Auto session (aa_replay.hpp): whichever has
// the phone plays it to it instead of the car's position while the car stands. Its factor file sets how fast, live; its
// status file (once a second) is where it is, for the page's map.
#define ROUTE_FILE RAM3 "nbt-aa-location-replay"
#define ROUTE_FACTOR RAM3 "nbt-aa-location-replay-factor"
#define ROUTE_STATUS RAM3 "nbt-aa-location-replay-status"
enum { kRouteMax = 2 * 1024 * 1024 };   // about 9 hours at a point a second
void routeState(Conn* c) {
    Str gps, st, out = "{";
    long la = 0, lo = 0;
    char b[200];
    if (readFile(RAM3 "nbt-aa-gps", &gps) && sscanf(gps.c_str(), "%ld %ld", &la, &lo) == 2 && (la || lo))
        snprintf(b, sizeof(b), "\"car\":[%.7f,%.7f],", la / 1e7, lo / 1e7);
    else
        snprintf(b, sizeof(b), "\"car\":null,");
    out += b;
    out += Str("\"gpsOption\":") + (access((settings::g_top + Str(RT_DIR "/car-gps-on")).c_str(), F_OK) == 0 ? "true" : "false");
    out += Str(",\"loaded\":") + (access(ROUTE_FILE, F_OK) == 0 ? "true" : "false") + ",\"sim\":";
    struct stat s2;
    if (readFile(ROUTE_STATUS, &st) && stat(ROUTE_STATUS, &s2) == 0) {   // key=value lines: text for state and why, else numbers
        out += "{\"age\":" + web::num((long long)(time(NULL) - s2.st_mtime));
        for (size_t i = 0; i < st.size();) {
            size_t e = st.find('\n', i);
            if (e == Str::npos) e = st.size();
            const Str line = st.substr(i, e - i);
            i = e + 1;
            const size_t q = line.find('=');
            if (q == Str::npos || q == 0) continue;
            const Str key = line.substr(0, q), v = line.substr(q + 1);
            if (key == "state" || key == "why") out += ",\"" + key + "\":" + web::Json::quote(v);
            else if (!v.empty() && v.find_first_not_of("-.0123456789") == Str::npos) out += ",\"" + key + "\":" + v;
        }
        out += "}";
    } else
        out += "null";
    out += "}";
    wsSend(c, "route_state", out);
}

// ---- Cluster (default_tabs_cluster_*.html): nbt_cluster's demo and a plain 6WA's layout, tried from the page ----------
// The demo goes into RAM (gone after a restart): our scenes, or exactly what the page sets; none, the phone's guidance.
// The layout is kept in the package folder (cluster-6wa-tune), removed by "Revert to defaults"; nbt_cluster writes the
// values it uses into CLUSTER_LAYOUT, so the page shows those (its defaults are nbt_cluster's own). nbt_cluster reads
// both every 100 ms while the demo is on, else every 2 s.
#define CLUSTER_DEMO RAM3 "nbt-cluster-demo"
#define CLUSTER_LAYOUT RAM3 "nbt-cluster-layout"
#define CLUSTER_TUNE RT_DIR "/cluster-6wa-tune"
// a file of key=value lines as a JSON object of strings
Str keyValues(const Str& text) {
    Str out = "{";
    for (size_t i = 0; i < text.size();) {
        size_t e = text.find('\n', i);
        if (e == Str::npos) e = text.size();
        const Str line = text.substr(i, e - i);
        i = e + 1;
        const size_t q = line.find('=');
        if (q == Str::npos || q == 0) continue;
        if (out.size() > 1) out += ",";
        out += web::Json::quote(line.substr(0, q)) + ":" + web::Json::quote(line.substr(q + 1));
    }
    return out + "}";
}
void clusterState(Conn* c) {
    Str demo, layout;
    readFile(CLUSTER_DEMO, &demo);
    readFile(CLUSTER_LAYOUT, &layout);
    wsSend(c, "cluster_state", "{\"demo\":" + keyValues(demo) + ",\"layout\":" + keyValues(layout) + "}");
}
// a number from the page within its bounds, as text
Str clamped(const Str& v, double lo, double hi) {
    double x = atof(v.c_str());
    if (x < lo) x = lo;
    if (x > hi) x = hi;
    char b[32];
    snprintf(b, sizeof(b), "%ld", (long)(x < 0 ? x - 0.5 : x + 0.5));
    return b;
}
// one line of text from the page: no line breaks, at most n bytes (cut at a whole UTF-8 character)
Str oneLine(Str v, size_t n) {
    for (size_t i = 0; i < v.size(); ++i) if (v[i] == '\n' || v[i] == '\r') v[i] = ' ';
    if (v.size() > n) {
        v.resize(n);
        while (!v.empty() && ((unsigned char)v[v.size() - 1] & 0xC0) == 0x80) v.resize(v.size() - 1);
        if (!v.empty() && ((unsigned char)v[v.size() - 1] & 0x80)) v.resize(v.size() - 1);
    }
    return v;
}
void clusterDemo(const Map& a) {
    const Map::const_iterator mode = a.find("mode");
    const Str file = CLUSTER_DEMO;
    if (mode == a.end() || (mode->second != "demo" && mode->second != "manual" && mode->second != "colours")) {
        unlink(file.c_str());
        say("cluster: demo off");
        return;
    }
    Str out = "mode=" + mode->second + "\n";
    if (mode->second == "manual") {
        Str lanes;   // "1o,1h": per lane a shape 1..9 and h (to take) or o, at most 8; anything else left out
        const Str l = a.count("lanes") ? a.find("lanes")->second : Str();
        int k = 0;
        for (size_t i = 0; i + 1 < l.size() && k < 8; ++i)
            if (l[i] >= '1' && l[i] <= '9' && (l[i + 1] == 'h' || l[i + 1] == 'o')) {
                lanes += (k++ ? "," : "") + l.substr(i, 2);
                ++i;
            }
        const Str get[] = { "type", "exitno", "speed", "alert", "dist", "street", "angle" };
        Str v[7];
        for (int i = 0; i < 7; ++i) v[i] = a.count(get[i]) ? a.find(get[i])->second : Str();
        out += "type=" + clamped(v[0], 0, 46) + "\nexitno=" + clamped(v[1], 0, 19) + "\nspeed=" + clamped(v[2], 0, 300) +
               "\nalert=" + (v[3] == "1" ? "1" : "0") + "\ndist=" + oneLine(v[4], 16) + "\nstreet=" + oneLine(v[5], 120) +
               "\nlanes=" + lanes + "\nangle=" + (v[6].find_first_of("0123456789") == Str::npos ? Str() : clamped(v[6], 0, 360)) + "\n";
    }
    if (!writeFile(file, out)) say("cluster: the demo NOT written");
}
void clusterLayout(const Map& a) {
    Str v[9];
    const Str key[] = { "dx", "dy", "scale", "sx", "sy", "sr", "ax", "ay", "ar" };
    for (int i = 0; i < 9; ++i) v[i] = a.count(key[i]) ? a.find(key[i])->second : Str("0");
    const Str out = "dx=" + clamped(v[0], -150, 150) + " dy=" + clamped(v[1], -100, 100) + " scale=" + clamped(v[2], 30, 150) +
                    " sign=" + clamped(v[3], -50, 300) + "," + clamped(v[4], -50, 250) + "," + clamped(v[5], 0, 60) +
                    " alert=" + clamped(v[6], -50, 300) + "," + clamped(v[7], -50, 250) + "," + clamped(v[8], 0, 60) + "\n";
    if (!writeFile(settings::g_top + Str(CLUSTER_TUNE), out)) say("cluster: the layout NOT written");
    else say("cluster: layout %s", out.substr(0, out.size() - 1).c_str());
}

void message(Conn* c, const Str& text) {
    Map m, a;
    if (!web::Json::parse(text, &m) || !web::Json::parse(m["content"], &a)) return;
    if (m["action"] == "idrive_view") {
        const bool on = a["on"] == "1";
        double fps = g_conf.fps;
        conf::number(a["fps"], 0.1, g_conf.maxFps, &fps);
        c->fps = fps;
        if (on && !c->view) g_plan.soon();
        c->view = on;
        offer(c);
    } else if (m["action"] == "route_state") {
        routeState(c);
    } else if (m["action"] == "route_drive") {   // the drive in parts (a frame holds 16 KB), the file once it is whole
        if (a["part"] == "0") c->drive.clear();
        if (c->drive.size() + a["text"].size() > kRouteMax) {
            c->drive.clear();
            wsSend(c, "route_error", web::Json::quote(tr("The route is too long.")));
            return;
        }
        c->drive += a["text"];
        if (a["last"] != "1") return;
        const bool ok = writeFile(ROUTE_FILE, c->drive);
        say("route simulation: a drive of %u bytes %s", (unsigned)c->drive.size(), ok ? "written for the phone's session" : "NOT written");
        c->drive.clear();
        if (!ok) wsSend(c, "route_error", web::Json::quote(tr("The route could not be written.")));
        routeState(c);
    } else if (m["action"] == "route_factor") {   // how fast it plays, live
        double f = atof(a["factor"].c_str());
        if (f < 0.1) f = 0.1;
        if (f > 20) f = 20;
        char b[32];
        snprintf(b, sizeof(b), "%.2f\n", f);
        if (!writeFile(ROUTE_FACTOR, b)) say("route simulation: the factor NOT written");
    } else if (m["action"] == "cluster_state") {
        clusterState(c);
    } else if (m["action"] == "cluster_demo") {
        clusterDemo(a);
    } else if (m["action"] == "cluster_layout") {
        clusterLayout(a);
    } else if (m["action"] == "cluster_revert") {   // the built-in layout again: nbt_cluster's own values
        unlink((settings::g_top + Str(CLUSTER_TUNE)).c_str());
        say("cluster: layout back to the built-in values");
    } else if (m["action"] == "route_stop") {
        unlink(ROUTE_FILE);
        say("route simulation: stopped from the page");
        routeState(c);
    } else if (m["action"] == "stats") {
        const int ms = atoi(a["ms"].c_str());
        c->statsMs = a["on"] != "1" ? 0 : ms < 250 ? 250 : ms > 60000 ? 60000 : (unsigned)ms;
        statsWanted();
    } else if (m["action"] == "volume") {
        const int key = atoi(a["key"].c_str());
        g_volume.press(key > 0 ? 1 : key < 0 ? -1 : 0);
        volumeWork(false);
    } else if (m["action"] == "wheel") {
        // the steering wheel's roller as the page's rocker: one step up / down, the push pressed / released; nbt_knob
        // takes them as the car's (its main loop reads the file, appended to here)
        const Str k = a["key"];
        const bool down = a["down"] == "1";
        const char* line = k == "up" ? "C30 80\n" : k == "down" ? "C30 7e\n" : k == "push" ? (down ? "C31 01\n" : "C31 00\n") :
                           k == "phone" ? (down ? "400 01\n" : "400 00\n") : 0;
        if (line) {
            const int fd = open(RAM3 "nbt-aa-wheel", O_WRONLY | O_CREAT | O_APPEND, 0644);
            const bool ok = fd >= 0 && write(fd, line, strlen(line)) == (ssize_t)strlen(line);
            if (fd >= 0) close(fd);
            say("key: steering wheel %s%s", k.c_str(), ok ? (k == "push" || k == "phone" ? (down ? " pressed" : " released") : "") : ": NOT written");
        }
    } else if (m["action"] == "voice") {
        // as the steering wheel's voice button held (nbt_knob: SEARCH 84): Siri in CarPlay (cp_input.c, airplay_siri),
        // the Google Assistant in Android Auto
        const bool ok = phoneRuns() && phoneLine("K 84 1\nK 84 0\n");
        say("key: voice (Siri / Assistant)%s", ok ? "" : ": no CarPlay / Android Auto session");
        if (!ok) wsSend(c, "idrive_error", web::Json::quote(tr("No CarPlay / Android Auto session.")));
    } else if (m["action"] == "pdc") {
        if (g_pdcResetAt) return;                  // one toggle at a time
        touch(RAM3 "nbt-aa-pdc-toggle");
        const bool realOn = carPdc();
        const bool ok = realOn ? (pdcCloseReal() && pdcC22(false)) : pdcC22(true);
        say("key: PDC%s", ok ? (realOn ? " (close car PDC)" : "") : ": NOT sent, no MOST connection");
        if (!ok) {
            unlink(RAM3 "nbt-aa-pdc-toggle");
            wsSend(c, "idrive_error", web::Json::quote(tr("No connection to iDrive's controller bus.")));
        } else {
            if (!realOn) g_pdcResetAt = nowMs() + kPdcResetMs;
            g_plan.key(nowMs());
        }
    } else if (m["action"] == "idrive_ack") {
        if (c->sending) --c->sending;
        if (a["seq"] == "-1") c->have = -1;   // it could not show it: all of it
        offer(c);
    } else if (m["action"] == "idrive_onButtonEvent") {
        const int key = atoi(a["id"].c_str()), status = atoi(a["status"].c_str());
        std::vector<ccs::Out> out;
        if (key == ccs::kTurnLeft || key == ccs::kTurnRight) {   // status: how many detents
            const int n = status < 1 ? 0 : status > 10 ? 10 : status;
            controllerSync();
            g_controller.turn(key == ccs::kTurnRight ? n : -n, nowMs(), &out);
            keySent(c, out, key, (" " + num(n)).c_str());
        } else if (key > 0 && key < ccs::kKeys) {
            if (status) {
                bool held = false;
                for (size_t i = 0; i < g_conns.size(); ++i) held = held || g_conns[i]->held.count(key);
                c->held[key] = nowMs();
                if (!held) keyChanged(c, key, true, " down");
            } else if (c->held.count(key)) releaseKey(c, key, " up");
        }
    }
}
void received(Conn* c) {
    while (!c->closing && !c->waits && !c->job) {   // one request after the other
        if (c->upload) {
            uploadData(c);
            if (c->upload) return;
        } else if (c->ws) {
            int op;
            Str d;
            const long n = web::wsParse(c->in, &op, &d);
            if (!n) return;
            if (n < 0 || op == web::kWsClose) {
                c->out += web::wsFrame(web::kWsClose, n < 0 ? Str("\x03\xea", 2) : Str());
                c->closing = true;
                return;
            }
            c->in.erase(0, (size_t)n);
            if (op == web::kWsPing) c->out += web::wsFrame(web::kWsPong, d);
            else if (op == web::kWsBinary && c->mic) micWrite(d);
            else if (op == web::kWsText && c->shell) { if (!d.empty()) terminalTyped(c, d); }
            else if (op == web::kWsText) message(c, d);
        } else if (!uploadBegins(c)) {
            web::Request r;
            const long n = web::parseRequest(c->in, &r);
            if (!n) return;
            if (n < 0) { c->keep = false; respondError(c, 400, "Bad Request"); return; }
            c->in.erase(0, (size_t)n);
            request(c, r);
        }
    }
}
void drop(size_t i) {
    Conn* c = g_conns[i];
    g_conns.erase(g_conns.begin() + (long)i);
    while (!c->held.empty()) releaseKey(c, c->held.begin()->first, " up (its page is gone)");
    if (c->job) jobLeave(c);
    if (c->ws && !c->shell && !c->sound) say("web: %s gone", c->peer.c_str());
    close(c->fd);
    delete c;
    statsWanted();
}
void pictureDone() {
    Shot s;
    static frame::Image spare;   // goes back to the picture thread
    s.image.swap(spare);
    pthread_mutex_lock(&g_shotMx);
    const bool done = g_shotDone;
    g_shotDone = false;
    if (done) {
        s.image.swap(g_shot.image);
        s.part.swap(g_shot.part);
        s.ok = g_shot.ok;
        s.error = g_shot.error;
        s.changed = g_shot.changed;
        s.readMs = g_shot.readMs;
        s.stillMs = g_shot.stillMs;
        s.workMs = g_shot.workMs;
        s.packMs = g_shot.packMs;
        s.waitMs = g_shot.waitMs;
        s.queueMs = g_shot.queueMs;
        s.ended = g_shot.ended;
        s.gpu = g_shot.gpu;
        s.idle = g_shot.idle;
        s.frames = g_shot.frames;
        pthread_cond_broadcast(&g_shotFree);
    }
    pthread_mutex_unlock(&g_shotMx);
    if (!done) { spare.swap(s.image); return; }
    const long long now = nowMs();
    const bool ok = s.ok;
    const Str err = s.error;
    static int told = 0;
    g_plan.end(now, s.gpu ? s.workMs : s.stillMs, ok, s.gpu);
    if (g_fastWanted) { tuneServer(true); told = 0; }
    if (ok) {
        static bool still = true;
        if (still == s.gpu) { still = !still; told = 0; }   // the first ones of either kind
        if (told < (s.gpu ? 15 : 5) && !(s.gpu && s.changed.empty())) {
            ++told;
            say("screen: read back in %d ms, the screen stood still for %d ms, all of it %d ms (%d to pack it), %u frames since, changed %d x %d, %u bytes to send", s.readMs, s.stillMs, s.workMs,
                s.packMs, s.frames, s.changed.w, s.changed.h, (unsigned)s.part.size());
        }
        if (!s.idle) g_steps.add(now, s);
        g_imageAt = now;
        g_readMs = s.readMs;
        g_stillMs = s.stillMs;
        if (!s.changed.empty()) {
            if (s.gpu) { g_image.w = s.image.w; g_image.h = s.image.h; }
            else g_image.swap(s.image);
            g_imageGpu = s.gpu;
            g_part.swap(s.part);
            g_whole.clear();
            g_history.add(++g_seq, s.changed);
        }
        spare.swap(s.image);
        if (!g_screenError.empty()) for (size_t i = 0; i < g_conns.size(); ++i) g_conns[i]->have = -1;   // the pages show the error
        g_screenError.clear();
        for (size_t i = 0; i < g_conns.size(); ++i) offer(g_conns[i]);
    } else {
        if (err != g_screenError) say("screen: %s", err.c_str());
        g_screenError = err;
        told = 0;
        for (size_t i = 0; i < g_conns.size(); ++i)
            if (g_conns[i]->view) wsSend(g_conns[i], "idrive_error", web::Json::quote(tr("No picture from the car:") + " " + err));
    }
    for (size_t i = 0; i < g_conns.size(); ++i) {
        Conn* c = g_conns[i];
        if (!c->waits) continue;
        c->waits = false;
        if (ok) respondPicture(c);
        else respond(c, 503, "Service Unavailable", "text/plain; charset=utf-8", err + "\n", "Cache-Control: no-store\r\n");
        received(c);
    }
}
tls::Server g_tls;
ssize_t connRecv(Conn* c, char* b, size_t n) { return c->tls ? c->tls->read(b, n) : recv(c->fd, b, n, 0); }
bool tlsFailed(Conn* c) {         // its handshake failed: said once
    if (!c->tls || !c->tls->failed()) return false;
    say("web: %s: TLS: %s", c->peer.c_str(), tls::error(c->tls->why()).c_str());
    return true;
}
// the first byte decides: TLS (0x16) or http; false: the connection is over
bool sniff(Conn* c) {
    if (c->sniffed) return true;
    const int what = ssh::look(c->fd);   // SSH on the same port: Dropbear's (ssh.hpp)
    if (what == ssh::kNothingYet) return true;
    if (what == ssh::kSsh) { sshGive(c->fd, c->peer.c_str()); return false; }
    if (what == ssh::kOther && !webOn()) return false;
    unsigned char first;
    const ssize_t k = recv(c->fd, &first, 1, MSG_PEEK);
    if (k <= 0) return k < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR);
    c->sniffed = true;
    if (first != 0x16) return true;
    if (!g_tls.ready()) return false;
    c->tls = new tls::Session(g_tls, c->fd);
    return true;
}
bool flushOut(Conn* c) {   // false: the connection is over
    if (c->tls && !c->tls->done()) {
        c->tls->step();
        if (tlsFailed(c)) return false;
        if (!c->tls->done()) return true;
    }
    for (int pieces = 0;;) {
        while (c->sent < c->out.size()) {
            const ssize_t n = c->tls ? c->tls->write(c->out.data() + c->sent, c->out.size() - c->sent) : send(c->fd, c->out.data() + c->sent, c->out.size() - c->sent, 0);
            if (n > 0) { c->sent += (size_t)n; c->last = nowMs(); continue; }
            if (n < 0 && errno == EINTR) continue;
            if (n < 0 && c->tls && errno == ECONNRESET) say("web: %s: TLS: %s", c->peer.c_str(), tls::error(c->tls->why()).c_str());
            return n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK);
        }
        c->out.clear();
        c->sent = 0;
        if (c->file < 0) return !c->closing;
        if (!c->fileLeft) return false;                        // all of it
        c->out.resize(c->fileLeft > 65536 ? 65536 : (size_t)c->fileLeft);
        const ssize_t n = read(c->file, &c->out[0], c->out.size());
        if (n <= 0) { c->out.clear(); return false; }          // shorter than it was: the browser sees that too
        c->out.resize((size_t)n);
        c->fileLeft -= n;
        if (++pieces > 16) return true;                        // the others too
    }
}
// ls: the listening socket, a connection is accepted; or first: a connection service() accepted (--first)
void acceptOne(int ls, int first = -1) {
    struct sockaddr_in from;
    socklen_t n = sizeof(from);
    memset(&from, 0, sizeof(from));
    const int fd = first >= 0 ? first : accept(ls, (struct sockaddr*)&from, &n);
    if (fd < 0 || (first >= 0 && getpeername(fd, (struct sockaddr*)&from, &n) != 0)) return;
    int one = 1;
    char ip[32] = "";
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (const char*)&one, sizeof(one));
    inet_ntop(AF_INET, &from.sin_addr, ip, sizeof(ip));
    Conn* c = new Conn();
    c->fd = fd;
    c->last = nowMs();
    c->peer = ip;
    g_conns.push_back(c);
}
int listenOn(const Str& address, unsigned port) {
    const int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return -1;
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char*)&one, sizeof(one));
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)port);
    a.sin_addr.s_addr = inet_addr(address.c_str());
    if (bind(s, (struct sockaddr*)&a, sizeof(a)) != 0 || listen(s, 16) != 0) { close(s); return -1; }
    fcntl(s, F_SETFL, fcntl(s, F_GETFL) | O_NONBLOCK);
    return s;
}
#ifdef __QNX__
void gpuWatch(long long now) {
    pthread_mutex_lock(&g_shotMx);
    const bool stuck = g_gpuSince && now - g_gpuSince > 3000 && !g_gpuGivenUp;
    if (stuck) { g_gpuGivenUp = true; g_gpuSince = 0; g_shotAsked = true; }
    pthread_mutex_unlock(&g_shotMx);
    if (!stuck) return;
    say("screen: not from the GPU: it does not answer; the window server's pictures go on");
    struct sched_param sp;
    int policy;
    if (pthread_getschedparam(g_shotThread, &policy, &sp) == 0) { sp.sched_priority = 1; pthread_setschedparam(g_shotThread, policy, &sp); }   // it may wait busily
    if (pthread_create(&g_shotThread, NULL, shotThread, NULL) != 0) say("screen: no thread");
}
#else
void gpuWatch(long long) {}
#endif
// the keys held too long, the turn that ended, a picture that is due; how long poll may wait (-1: nothing to do)
// ---- the simulated cluster in Live view (owner 2026-12-19) ----------------------------------------------------------------
// nbt_cluster writes what it drew in the cluster (cluster_scene.hpp) to nbt-cluster-scene, nbt_knob its list to
// nbt-cluster-list, in RAM, when they change. While a page shows Live view (its view), both are read every 100 ms and a
// change goes to that page (cluster_scene / cluster_list); with nobody looking nothing is read.
struct ClusterFeed { const char* path; const char* action; Str data; unsigned version; };
ClusterFeed g_clusterFeeds[2] = { { RAM3 "nbt-cluster-scene", "cluster_scene", Str(), 0 },
                                  { RAM3 "nbt-cluster-list", "cluster_list", Str(), 0 } };
void clusterWork(long long now, long long* wait) {
    static long long checked = 0;
    bool any = false;
    for (size_t i = 0; i < g_conns.size() && !any; ++i) any = g_conns[i]->ws && g_conns[i]->view;
    if (!any) return;
    if (now - checked >= 100) {
        checked = now;
        for (int f = 0; f < 2; ++f) {
            Str d;
            if (!readFile(g_clusterFeeds[f].path, &d)) d.clear();
            if (d != g_clusterFeeds[f].data || !g_clusterFeeds[f].version) {
                g_clusterFeeds[f].data = d;
                ++g_clusterFeeds[f].version;
            }
        }
    }
    for (size_t i = 0; i < g_conns.size(); ++i) {
        Conn* c = g_conns[i];
        if (!c->ws || !c->view) { c->clusterSeen[0] = c->clusterSeen[1] = 0; continue; }
        for (int f = 0; f < 2; ++f)
            if (c->clusterSeen[f] != g_clusterFeeds[f].version) {
                c->clusterSeen[f] = g_clusterFeeds[f].version;
                wsSend(c, g_clusterFeeds[f].action, g_clusterFeeds[f].data.empty() ? Str("null") : g_clusterFeeds[f].data);
            }
    }
    if (*wait < 0 || *wait > 100) *wait = 100;
}

long long housekeeping() {
    const long long now = nowMs();
    std::vector<ccs::Out> out;
    backHeld(now);
    gpuWatch(now);
    controllerSync();
    g_controller.tick(now, &out);
    sendAll(out);
    double fps = 0;
    bool busy = g_controller.turning() || g_plan.busy();   // gpuWatch
    for (size_t i = 0; i < g_conns.size(); ++i) {
        Conn* c = g_conns[i];
        if (c->view && c->fps > fps) fps = c->fps;
        for (std::map<int, long long>::iterator h = c->held.begin(); h != c->held.end();) {
            const int key = h->first;
            const bool tooLong = now - h->second >= kHoldMs;
            ++h;
            busy = true;
            if (tooLong) releaseKey(c, key, " up (held for 20 s)");
        }
    }
    volumeWork(false);
    pdcWork(now, false);
    if (g_pdcResetAt) busy = true;
    long long wait = g_plan.wait(now, fps, g_conf.maxFps);
    if (wait == 0) {
        g_plan.start(now);
        pthread_mutex_lock(&g_shotMx);
        g_eagerUntil = g_plan.eagerUntil(now);
        g_shotAsked = true;
        pthread_cond_signal(&g_shotCv);
        pthread_mutex_unlock(&g_shotMx);
        wait = -1;
    }
    for (size_t i = 0; i < g_conns.size(); ++i) if (g_conns[i]->job && (wait < 0 || wait > 1000)) wait = 1000;
    if (busy && (wait < 0 || wait > 100)) wait = 100;
    if ((g_volume.busy() || g_pdcResetAt) && (wait < 0 || wait > 20)) wait = 20;
    if (!g_conns.empty() && (wait < 0 || wait > 5000)) wait = 5000;
    clusterWork(now, &wait);
    return wait;
}
int usage() {
    printf("usage: nbt_remote [--conf FILE] [--root FOLDER] [--port N] [--fast] [--no-gpu] [--service]"
#ifndef __QNX__
           " --pictures A.png [B.png ...]"
#endif
           "\n  iDrive's screen and controller in the browser (docs/REMOTE.md); settings: " RT_DIR "/remote.conf\n");
    return 1;
}

}   // namespace

int main(int argc, char** argv) {
    if (getenv("NBT_UPDATE_ROOT")) settings::g_top = getenv("NBT_UPDATE_ROOT");   // the tests
    setvbuf(stdout, NULL, _IOLBF, 0);
    signal(SIGTERM, onSignal); signal(SIGINT, onSignal); signal(SIGPIPE, SIG_IGN);
    void (*const hup)(int) = signal(SIGHUP, onSignal);
    if (hup == SIG_IGN) signal(SIGHUP, SIG_IGN);   // nohup: it goes on when the terminal closes
    if (argc == 2 && !strcmp(argv[1], "--shell")) return term::shell();   // from term.hpp
    const Str exe = g_exe = g_program = argv[0];
    g_root = (exe.rfind('/') == Str::npos ? Str(".") : exe.substr(0, exe.rfind('/'))) + "/nbt-remote";
    Str port, text, err;
    bool fast = false, gpu = true, waits = false, stay = false;
    int given = -1, first = -1;
    for (int i = 1; i < argc; ++i) {
        const Str a = argv[i];
        if (a == "--conf" && i + 1 < argc) g_confPath = argv[++i];
        else if (a == "--root" && i + 1 < argc) g_root = argv[++i];
        else if (a == "--port" && i + 1 < argc) port = argv[++i];
        else if (a == "--fast") fast = true;
        else if (a == "--no-gpu") gpu = false;
        else if (a == "--service") waits = true;
        else if (a == "--listening" && i + 1 < argc) given = atoi(argv[++i]);   // from service()
        else if (a == "--first" && i + 1 < argc) first = atoi(argv[++i]);       // from service(): a connection it accepted
        else if (a == "--stay") stay = true;
        else if (a == "--cert" && i + 1 < argc) g_certPath = argv[++i];
        else if (a == "--make-cert" && i + 1 < argc) {   // web-server.sh, when the server is enabled
            const Str err = tls::makeCert(argv[++i]);
            printf("%s: %s\n", argv[i], err.empty() ? "a new certificate" : err.c_str());
            return err.empty() ? 0 : 1;
        }
#ifndef __QNX__
        else if (a == "--pictures") { g_picture = g_root + ".png"; while (i + 1 < argc) g_fake.push_back(argv[++i]); }
#endif
        else return usage();
    }
    if (readFile(g_confPath, &text)) err = conf::parse(text, &g_conf);
    if (err.empty() && !port.empty()) err = conf::set(&g_conf, "port", port);
    if (!err.empty()) { say("%s: %s", g_confPath.c_str(), err.c_str()); return 1; }
    int ls = given;
    if (ls < 0 && (ls = listenOn(g_conf.bind, g_conf.port)) < 0) { say("web: %s:%u: %s", g_conf.bind.c_str(), g_conf.port, strerror(errno)); return 1; }
    if (!waits) {
        const Str why = access(g_certPath.c_str(), R_OK) == 0 ? g_tls.load(g_certPath) : Str("no certificate");
        say("web: https %s", why.empty() ? "too" : ("not: " + why).c_str());
    }
    g_asService = waits || given >= 0;
    if (waits) { say("service: waits on %s:%u", g_conf.bind.c_str(), g_conf.port); return service(ls, argv, argc); }
    unpack(exe);
    if (access((g_root + "/wwwroot/default.html").c_str(), R_OK) != 0) { say("web: no pages in %s/wwwroot", g_root.c_str()); return 1; }
    loadLanguage();
    if (pipe(g_wake) != 0) { say("pipe: %s", strerror(errno)); return 1; }
    fcntl(g_wake[0], F_SETFL, fcntl(g_wake[0], F_GETFL) | O_NONBLOCK);
    tuneServer(g_conf.fast || fast);
#ifdef __QNX__
    g_gpuWanted = gpu;
    if (pthread_create(&g_shotThread, NULL, shotThread, NULL) != 0) return 1;
#else
    pthread_t t;
    if (!gpu) say("screen: --no-gpu only in the car");
    if (pthread_create(&t, NULL, shotThread, NULL) != 0) return 1;
#endif
    say("web: http://%s:%u/ (user %s), the picture at /stream/%s, %g a second, files in %s", g_conf.bind.c_str(), g_conf.port,
        g_conf.user.c_str(), g_conf.stream.c_str(), g_conf.fps, g_root.c_str());
    if (g_conf.user == "admin" && g_conf.password == "admin") say("web: the password is still the default one");

    // started over ssh without nohup: the connection is our input; when it ends (Ctrl+C there, the window closed) so do we
    struct stat in;
    const bool terminal = fstat(0, &in) == 0 && (S_ISFIFO(in.st_mode) || S_ISSOCK(in.st_mode)) && !(hup == SIG_IGN);
    long long alone = nowMs();      // since when nobody is connected
    bool bus = false;
    if (first >= 0) acceptOne(ls, first);
    while (!g_stop) {
        long long wait = housekeeping();
        const size_t had = g_conns.size();
        for (size_t i = 0; i < had; ++i) if (!g_conns[i]->sniffed && (wait < 0 || wait > 250)) wait = 250;   // ssh.hpp: one that says nothing
        trimLog();
        if (g_listened && (wait < 0 || wait > kSoundMs)) wait = kSoundMs;
        if (had || updateRuns()) alone = nowMs();
        else if (given >= 0 && !stay) {
            if (nowMs() - alone >= kLinger) { say("web: nobody is connected any more"); break; }
            wait = kLinger;
        }
        for (size_t i = 0; i < had && !bus; ++i) if (g_conns[i]->ws && !g_conns[i]->shell && !g_conns[i]->sound) {   // a page, not only a picture: the controller's bus
            bus = true;
            err = controllerOpen();
            if (!err.empty()) say("controller: %s", err.c_str());
        }
        std::vector<struct pollfd> p(3 + had);
        std::vector<size_t> whose;              // the shells' connections
        p[0].fd = ls; p[0].events = had < kMaxConns ? POLLIN : 0;
        p[1].fd = g_wake[0]; p[1].events = POLLIN;
        p[2 + had].fd = 0; p[2 + had].events = POLLIN;
        for (size_t i = 0; i < had; ++i) {
            p[i + 2].fd = g_conns[i]->fd;
            p[i + 2].events = (short)(POLLIN | (g_conns[i]->out.empty() && !(g_conns[i]->tls && g_conns[i]->tls->wantsWrite()) ? 0 : POLLOUT));
        }
        if (!terminal) p.pop_back();
        const size_t shells = p.size();
        for (size_t i = 0; i < had; ++i) {
            const Conn* const c = g_conns[i];
            if (!c->shell || c->shell->fd() < 0 || c->closing) continue;
            struct pollfd q = { c->shell->fd(), (short)((c->out.size() - c->sent < kShellAhead ? POLLIN : 0) | (c->shell->wants() ? POLLOUT : 0)), 0 };
            p.push_back(q);
            whose.push_back(i);
        }
        for (size_t i = 0; i < had; ++i) if (g_conns[i]->tls && g_conns[i]->tls->pending()) wait = 0;
        for (size_t i = 0; i < p.size(); ++i) p[i].revents = 0;
        if (poll(&p[0], (nfds_t)p.size(), (int)wait) < 0 && errno != EINTR) { say("web: poll: %s", strerror(errno)); break; }
        static char b[32768];
        if (terminal && p[2 + had].revents && read(0, b, sizeof(b)) == 0) { say("the terminal is gone"); break; }
        if (p[1].revents) while (read(g_wake[0], b, sizeof(b)) > 0) {}
        std::vector<bool> over(had, false);
        for (size_t i = 0; i < had; ++i) {
            Conn* c = g_conns[i];
            if (!(p[i + 2].revents & (POLLIN | POLLHUP | POLLERR)) && !(c->tls && c->tls->pending())) continue;
            if (!sniff(c)) { over[i] = true; continue; }
            if (!c->sniffed) continue;
            ssize_t n = 0;
            int why = 0;                            // errno of the last read: handling what came may change errno
            for (int k = 0; k < 32; ++k) {          // TLS may hold more than the socket says: all of it
                n = connRecv(c, b, sizeof(b));
                why = errno;
                if (n <= 0) break;
                c->last = nowMs();
                c->in.append(b, (size_t)n);
                if (c->in.size() > web::kMaxHeader + web::kMaxBody + sizeof(b)) { over[i] = true; break; }
                received(c);                        // after each read: an upload over TLS would pile up past the limit
                if (!c->tls) break;
            }
            if (tlsFailed(c) || n == 0 || (n < 0 && why != EAGAIN && why != EWOULDBLOCK && why != EINTR)) over[i] = true;
        }
        for (size_t k = 0; k < whose.size(); ++k) {
            Conn* const c = g_conns[whose[k]];
            if (p[shells + k].revents & POLLOUT) c->shell->send();
            if (p[shells + k].revents & (POLLIN | POLLHUP | POLLERR)) terminalWrote(c);
        }
        pictureDone();
        statsSend();
        soundPump();
        updateTell(0);
        for (size_t i = 0; i < had; ++i) if (g_conns[i]->job && jobAnswer(g_conns[i])) received(g_conns[i]);
        for (size_t i = 0; i < had; ++i) {
            Conn* c = g_conns[i];
            if (!c->sniffed && !over[i] && nowMs() - c->last > ssh::kSilentMs && sshOn()) {   // an SSH client that waits for the server's line
                sshGive(c->fd, c->peer.c_str());
                over[i] = true;
            }
            if (nowMs() - c->last > kIdleMs && !c->waits && !c->job) {
                if (!c->ws) over[i] = true;
                else if (c->out.empty()) c->out += web::wsFrame(web::kWsPing, "");   // a page that is gone: the send fails
                else over[i] = true;                                                 // nothing got through for a minute
            }
            if (!over[i] && !flushOut(c)) over[i] = true;
        }
        for (size_t i = had; i-- > 0;) if (over[i]) drop(i);
        if (p[0].revents & POLLIN) acceptOne(ls);
    }
    while (updateRuns()) usleep(100000);                 // to its end: it writes the next version
    while (!g_conns.empty()) drop(g_conns.size() - 1);   // the held keys up
    soundPump();
    volumeWork(true);
    pdcWork(nowMs(), true);
    if (g_connSub) { connNotify(false); usleep(50000); }
    std::vector<ccs::Out> out;
    g_controller.tick(nowMs() + 2 * ccs::kTurnEndMs, &out);
    sendAll(out);
    g_stop = 1;
    for (int i = 0; i < 600; ++i) {   // the last picture to its end, then the window server as it was
        pthread_mutex_lock(&g_shotMx);
        g_eagerUntil = 0;
        pthread_cond_broadcast(&g_shotFree);
        const bool runs = g_shotRuns || g_shotAsked;
        pthread_mutex_unlock(&g_shotMx);
        if (!runs) break;
        usleep(20000);
    }
    tuneServer(false);
    unlink(g_picture.c_str());
    say("stopped");
    fflush(stdout);
    _exit(0);   // as the other MOST tools: no DSI teardown races
}
