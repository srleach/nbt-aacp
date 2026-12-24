// Host test of aa_replay.hpp, the drive played back to the Android phone (the Route tab's simulation for Android Auto).
// SPDX-License-Identifier: GPL-3.0-only
//   g++ -std=gnu++98 -Wall -Wextra -Isrc/android_auto src/android_auto/test_aa_replay_host.cpp -o /tmp/tar && /tmp/tar
#include "aa_replay.hpp"

static int g_fail = 0, g_n = 0;
static void check(const char* what, bool ok) { ++g_n; if (!ok) { ++g_fail; printf("FAIL %s\n", what); } }

int main() {
    // the file: fake_drive.py's lines, comments, lines that are no point
    {
        const std::vector<aareplay::Point> p = aareplay::parse(
            "# a drive\n"
            "0 45.0000000 25.0000000 0.0 90.0 50\n"
            "1 45.0000000 25.0001000 5.0 90.0\n"
            "nonsense\n"
            "1 45.0 25.0002 5.0 90.0\n"        // not later than the one before
            "2 95.0 25.0002 5.0 90.0\n"        // no latitude
            "3 45.0 25.0002 -1 90.0\n"         // no speed
            "4 45.0 25.0003\n"                 // too short
            "5 45.0000000 25.0005000 10.0 180.0 30");
        check("three points of nine lines", p.size() == 3);
        check("the first", p.size() == 3 && p[0].t == 0 && p[0].lat == 45 && p[0].lon == 25 && p[0].v == 0 && p[0].c == 90);
        check("the last, without a newline", p.size() == 3 && p[2].t == 5 && p[2].v == 10 && p[2].c == 180);
        check("an empty file", aareplay::parse("").empty() && aareplay::parse("\n\n# nothing\n").empty());
        std::string many;
        char b[64];
        for (int i = 0; i < aareplay::kMaxPoints + 50; ++i) {
            snprintf(b, sizeof(b), "%d 45.0 25.0 1.0 0.0\n", i);
            many += b;
        }
        check("no more than the most", aareplay::parse(many).size() == (size_t)aareplay::kMaxPoints);
    }
    // the factor
    check("no factor file: 1", aareplay::factor("") == 1);
    check("a factor", aareplay::factor("2.50\n") == 2.5 && aareplay::factor("0.1") == 0.1 && aareplay::factor("20") == 20);
    check("a factor out of range: 1", aareplay::factor("0.05") == 1 && aareplay::factor("21") == 1 && aareplay::factor("x") == 1);
    // the car
    check("no vehicle file: it stands", !aareplay::moving(""));
    check("no speed record: it stands", !aareplay::moving("p 1300\ng 1200 D\n"));
    check("the newest speed is 0: it stands", !aareplay::moving("p 1300\ng 1200 D\ns 1000 10000\ns 2000 0\n"));
    check("the newest speed is above 0: it moves", aareplay::moving("s 1000 0\ns 2000 278\n"));
    check("the newest by its time, not its place", aareplay::moving("s 3000 500\ns 2000 0\n") && !aareplay::moving("s 3000 0\ns 2000 500\n"));
    check("an old speed still counts", aareplay::moving("s 5 12000\n"));
    // a drive: east for 100 m at 10 m/s, then north
    const char* const drive = "0 45.0 25.0 10.0 90.0\n10 45.0 25.001 10.0 0.0\n20 45.001 25.001 10.0 0.0\n";
    {
        aareplay::Player p;
        check("nothing loaded: not playing", !p.playing);
        check("no points: not playing", !p.load("# none\n", 1000) && !p.playing);
        check("loaded", p.load(drive, 1000) && p.playing && !p.end && p.total() == 20);
        aareplay::Fix f = p.step(1000, 1);
        check("at its start", f.latE7 == 450000000 && f.lonE7 == 250000000 && f.speedMm == 10000 && f.bearingE6 == 90000000);
        f = p.step(6000, 1);
        check("half of the first stretch", f.latE7 == 450000000 && f.lonE7 == 250005000 && f.bearingE6 == 90000000 && !p.end);
        f = p.step(16000, 1);
        check("half of the second, north", f.latE7 == 450005000 && f.lonE7 == 250010000 && f.bearingE6 == 0);
        check("its speed in km/h", fabs(p.kmh() - 36) < 0.01);
        check("the status while it plays", p.status("playing", "") ==
                                               "state=playing\nt=15.0\ntotal=20.0\nlat=45.0005000\nlon=25.0010000\nkmh=36.0\nfactor=1.00\nwhy=\n");
        f = p.step(15000, 1);
        check("a clock that went back: stays", f.latE7 == 450005000 && p.t == 15);
        f = p.step(40000, 1);
        check("the end: the last point, standing", p.end && f.latE7 == 450010000 && f.lonE7 == 250010000 && f.speedMm == 0);
        f = p.step(90000, 1);
        check("stays at the end", p.end && p.playing && f.latE7 == 450010000 && f.speedMm == 0);
        check("the status at the end", p.status("end", "").find("state=end\n") == 0 && p.status("end", "").find("kmh=0.0\n") != std::string::npos);
        p.stop();
        check("stopped", !p.playing && p.status("stopped", "the car moves").find("why=the car moves\n") != std::string::npos);
        check("a new drive starts again", p.load(drive, 100000) && !p.end && p.step(100000, 1).lonE7 == 250000000);
    }
    {   // the factor, live: twice as fast from now on, its speed too
        aareplay::Player p;
        p.load(drive, 0);
        p.step(2000, 1);
        aareplay::Fix f = p.step(4000, 2);
        check("2 s at 1x and 2 s at 2x are 6 s of the drive", fabs(p.t - 6) < 1e-9 && f.lonE7 == 250006000);
        check("twice the speed", f.speedMm == 20000);
        check("the status has the factor", p.status("playing", "").find("factor=2.00\n") != std::string::npos);
    }
    {   // courses outside 0 .. 360, the southern and western half
        aareplay::Player p;
        p.load("0 -33.5 -70.5 1.0 -90.0\n10 -33.5001 -70.5001 1.0 450.0\n20 -33.5002 -70.5002 1.0 0.0\n", 0);
        aareplay::Fix f = p.step(0, 1);
        check("-90 is 270", f.bearingE6 == 270000000 && f.latE7 == -335000000 && f.lonE7 == -705000000);
        f = p.step(15000, 1);
        check("450 is 90, negative degrees between two points", f.bearingE6 == 90000000 && f.latE7 == -335001500 && f.lonE7 == -705001500);
    }
    {   // one point: at its end at once
        aareplay::Player p;
        check("a drive of one point", p.load("0 45.0 25.0 10.0 90.0\n", 0));
        const aareplay::Fix f = p.step(1000, 1);
        check("stands there", p.end && f.speedMm == 0 && f.latE7 == 450000000);
    }
    printf("%d checks, %d failed\n", g_n, g_fail);
    return g_fail != 0;
}
