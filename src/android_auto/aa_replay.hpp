// SPDX-License-Identifier: GPL-3.0-only
//
// aa_replay.hpp - a drive played back to the Android phone, parked: the Route tab's simulation (nbt_remote,
// docs/REMOTE.md) and scripts/fake_drive.py for Android Auto, as nbt_carplay's replay() in src/carplay/cp_loc_feed.c is
// for the iPhone. Only with Navigation's "Offer CarPlay / Android Auto data from vehicle's GPS" (NBT_CAR_GPS=1): the
// session then gives the phone the car's position once a second (car_position in aa_video_capture.cpp), and while
// /fs/ram3/nbt-aa-location-replay is there, that file's points instead, from when the file appeared (or changed).
//   the file     "<s from the start> <lat> <lon> <m/s> <course, degrees clockwise> [<the road's limit>]", "#" a comment
//                (the limit is not used here)
//   the factor   /fs/ram3/nbt-aa-location-replay-factor, 0.1 .. 20, read at every step: the drive goes on that many
//                times faster from then on, its speeds too
//   the status   /fs/ram3/nbt-aa-location-replay-status, the page's red dot: the lines nbt_carplay writes
//   the car      /fs/ram3/nbt-aa-vehicle (the plugin's, vehicle_feed.hpp): never while the car moves
// Pure: the texts of the files in, what to send out; aa_video_capture.cpp reads and writes the files. Host-tested
// (test_aa_replay_host.cpp). The parsing and the steps are those of cp_loc_feed.c, so one drive plays the same on
// both phones.
#ifndef NBT_AA_REPLAY_HPP
#define NBT_AA_REPLAY_HPP

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

namespace aareplay {

enum { kMaxPoints = 20000 };   // five and a half hours at one a second, as cp_loc_feed.c

struct Point { double t, lat, lon, v, c; };
// what AASession::postLocation takes: degrees * 1e7, mm/s, degrees * 1e6
struct Fix { int latE7, lonE7, speedMm, bearingE6; };

// the drive's points: lines that are no point, are out of range or do not go on in time are left out
inline std::vector<Point> parse(const std::string& text) {
    std::vector<Point> out;
    for (size_t i = 0; i < text.size() && out.size() < (size_t)kMaxPoints;) {
        size_t e = text.find('\n', i);
        if (e == std::string::npos) e = text.size();
        const std::string line = text.substr(i, e - i);
        i = e + 1;
        Point p;
        if (line.empty() || line[0] == '#' || sscanf(line.c_str(), "%lf %lf %lf %lf %lf", &p.t, &p.lat, &p.lon, &p.v, &p.c) < 5)
            continue;
        if (!(fabs(p.lat) <= 89) || !(fabs(p.lon) <= 180) || !(p.v >= 0) || (!out.empty() && !(p.t > out.back().t)))
            continue;
        out.push_back(p);
    }
    return out;
}

// the factor file's text: how fast the drive plays; 1 without it or outside 0.1 .. 20
inline double factor(const std::string& text) {
    const double f = text.empty() ? 1 : atof(text.c_str());
    return f >= 0.1 && f <= 20 ? f : 1;
}

// /fs/ram3/nbt-aa-vehicle's text: does the car move? Its newest speed record ("s <ms> <mm/s>") is above 0. However
// old that record is (the plugin writes a speed when it changes): a drive is rather not played than played on the road.
// No record at all: it stands, as far as anyone knows.
inline bool moving(const std::string& text) {
    long long newest = -1;
    long mm = 0;
    for (size_t i = 0; i < text.size();) {
        size_t e = text.find('\n', i);
        if (e == std::string::npos) e = text.size();
        const std::string line = text.substr(i, e - i);
        i = e + 1;
        char k = 0;
        long long at = 0;
        long v = 0;
        if (sscanf(line.c_str(), "%c %lld %ld", &k, &at, &v) == 3 && k == 's' && at >= newest) {
            newest = at;
            mm = v;
        }
    }
    return newest >= 0 && mm > 0;
}

struct Player {
    std::vector<Point> pts;
    size_t i;            // the point before now
    double t, rate;      // where in the drive (its seconds), how fast it goes
    long long at;        // the last step (ms)
    bool playing, end;   // a drive is played; it is at its last point, standing there
    Fix fix;             // what the phone was given last

    Player() : i(0), t(0), rate(1), at(0), playing(false), end(false) { memset(&fix, 0, sizeof(fix)); }

    // a new drive, from its start; false: no points in it
    bool load(const std::string& text, long long now) {
        pts = parse(text);
        i = 0;
        t = pts.empty() ? 0 : pts[0].t;
        rate = 1;
        at = now;
        end = false;
        playing = !pts.empty();
        return playing;
    }
    void stop() { playing = false; }
    double total() const { return pts.empty() ? 0 : pts.back().t; }
    double kmh() const { return fix.speedMm * 0.0036; }

    // the drive moves on by the time since the last step, f times as fast; the position between its two points
    Fix step(long long now, double f) {
        rate = f;
        if (now > at) t += (double)(now - at) / 1000.0 * f;
        at = now;
        while (i + 1 < pts.size() && pts[i + 1].t <= t) ++i;
        Point a = pts[i], b = a;
        double w = 0;
        if (i + 1 >= pts.size()) {   // the end: standing there
            a.v = 0;
            end = true;
        } else if (t >= a.t) {
            b = pts[i + 1];
            w = (t - a.t) / (b.t - a.t);
        }
        double c = fmod(a.c, 360.0);
        if (c < 0) c += 360;
        fix.latE7 = (int)floor((a.lat + (b.lat - a.lat) * w) * 1e7 + 0.5);
        fix.lonE7 = (int)floor((a.lon + (b.lon - a.lon) * w) * 1e7 + 0.5);
        fix.speedMm = (int)floor(a.v * f * 1000 + 0.5);
        fix.bearingE6 = (int)floor(c * 1e6 + 0.5);
        return fix;
    }

    // the status file's text, the lines of cp_loc_feed.c's replay_status: state playing | end | stopped
    std::string status(const char* state, const char* why) const {
        char b[300];
        snprintf(b, sizeof(b), "state=%s\nt=%.1f\ntotal=%.1f\nlat=%.7f\nlon=%.7f\nkmh=%.1f\nfactor=%.2f\nwhy=%s\n", state, t, total(),
                 fix.latE7 / 1e7, fix.lonE7 / 1e7, !strcmp(state, "playing") ? kmh() : 0.0, rate, why);
        return b;
    }
};

}   // namespace aareplay

#endif
