#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Valentin Radu
"""A drive played back to the phone, parked: CarPlay or Android Auto then guides as if the car drove (docs/CARPLAY.md).

The phone's session sends it the car's position (Features "Use the car's GPS in CarPlay / Android Auto"); while
/fs/ram3/nbt-aa-location-replay is on the car it sends that file's points instead, in real time, and stops by itself
when the car moves (nbt_carplay's cp_loc_feed.c for an iPhone, the Android Auto session's aa_replay.hpp for an Android
phone). This script makes such a drive from where the car stands to a destination with
OSRM's public router (router.project-osrm.org: it is sent the start and the destination) and puts it on the car.

  python scripts/fake_drive.py --to 45.6427,25.5887            from the car's position, OSRM's speeds
  python scripts/fake_drive.py --to 45.64,25.58 --factor 1.5   50 % faster than OSRM's
  python scripts/fake_drive.py --to 45.64,25.58 --from 45.65,25.60 --no-upload   only the file (build/fake-drive/)
  python scripts/fake_drive.py --stop                          the car's own position again

On the car (each printed before it runs): "cat /fs/ram3/nbt-aa-gps" (where the car stands, unless --from), then
"cat > /fs/ram3/nbt-aa-location-replay.tmp" with the drive and "mv" to its name; --stop: "rm -f" of it. Password:
local/password.txt (its first line), user root, as the installer. Run it with the installer's Python (paramiko):
build/installer-venv/Scripts/python scripts/fake_drive.py ...

The speed: OSRM's for each stretch of road (from its road classes and limits), slowed before bends (15 to 35 km/h by
how sharp), 1.5 m/s^2 up and 2 m/s^2 down, from and to a standstill. Each point also carries the road's legal limit
where the router gives one (OSRM's maxspeed annotation; the public server does not have it, 2026-12-18: then 0),
which nbt_carplay logs at each change, to set against the speed sign read off Waze's picture. The file holds
positions: it stays in build/ (not in git) and in the car's RAM.
"""
import argparse
import json
import math
import os
import sys
import time
import urllib.error
import urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REPLAY = '/fs/ram3/nbt-aa-location-replay'
OSRM = 'https://router.project-osrm.org/route/v1/driving/%f,%f;%f,%f'
ACCEL, DECEL = 1.5, 2.0   # m/s^2


def coords(text):
    lat, lon = (float(v) for v in text.replace(' ', '').split(','))
    if abs(lat) > 89 or abs(lon) > 180:
        raise argparse.ArgumentTypeError('LAT,LON in degrees, for example 45.6427,25.5887')
    return lat, lon


def osrm(start, end):
    """the route: [(lat, lon)], per stretch [(metres, m/s, limit km/h or 0)]"""
    base = OSRM % (start[1], start[0], end[1], end[0]) + '?overview=full&geometries=geojson&steps=false&annotations='
    for annotations in ('distance,duration,speed,maxspeed', 'distance,duration,speed'):
        req = urllib.request.Request(base + annotations, headers={'User-Agent': 'fake-drive/1.0'})
        try:
            with urllib.request.urlopen(req, timeout=30) as r:
                data = json.load(r)
            break
        except urllib.error.HTTPError as e:
            if e.code != 400 or 'maxspeed' not in annotations:
                raise
    if data.get('code') != 'Ok' or not data.get('routes'):
        raise SystemExit('OSRM: %s %s' % (data.get('code'), data.get('message', '')))
    route = data['routes'][0]
    pts = [(c[1], c[0]) for c in route['geometry']['coordinates']]
    legs = []
    for leg in route['legs']:
        a = leg['annotation']
        maxs = a.get('maxspeed') or [{}] * len(a['distance'])
        for d, t, s, m in zip(a['distance'], a['duration'], a['speed'], maxs):
            lim = 0
            if isinstance(m, dict) and 'speed' in m:
                lim = round(m['speed'] * (1.609344 if m.get('unit') == 'mph' else 1))
            legs.append((d, s if s > 0 else (d / t if t > 0 else 8.0), lim))
    return pts, legs, route.get('distance', 0), route.get('duration', 0)


def bearing(a, b):
    la1, la2 = math.radians(a[0]), math.radians(b[0])
    dl = math.radians(b[1] - a[1])
    y = math.sin(dl) * math.cos(la2)
    x = math.cos(la1) * math.sin(la2) - math.sin(la1) * math.cos(la2) * math.cos(dl)
    return (math.degrees(math.atan2(y, x)) + 360) % 360


def bend_cap(turn):   # m/s at a corner turning this many degrees
    turn = abs(turn)
    return None if turn < 20 else 35 / 3.6 if turn < 45 else 25 / 3.6 if turn < 90 else 15 / 3.6


def drive(pts, legs, factor, kmh):
    """one point a second: (s, lat, lon, m/s, course, limit)"""
    n = len(legs)
    if n == 0:
        raise SystemExit('the route has no road between the two points')
    seg = [(d, (kmh / 3.6 if kmh else s * factor), lim) for d, s, lim in legs]
    course = [bearing(pts[i], pts[i + 1]) for i in range(n)]
    # the speed allowed at each corner (point i, between stretch i-1 and i), then accelerating and braking into it
    cap = [0.0] * (n + 1)
    for i in range(1, n):
        turn = (course[i] - course[i - 1] + 540) % 360 - 180
        c = bend_cap(turn)
        cap[i] = min(seg[i - 1][1], seg[i][1], c if c else 1e9)
    for i in range(1, n + 1):   # forward: how fast it can be by accelerating
        cap[i] = min(cap[i], math.sqrt(cap[i - 1] ** 2 + 2 * ACCEL * seg[i - 1][0])) if i < n else 0.0
    for i in range(n - 1, -1, -1):   # backward: slow enough to brake for the next
        cap[i] = min(cap[i], math.sqrt(cap[i + 1] ** 2 + 2 * DECEL * seg[i][0]))
    out, t, i, x, dt, next_at = [], 0.0, 0, 0.0, 0.1, 0.0
    while i < n:
        d, target, lim = seg[i]
        v = min(target, math.sqrt(cap[i] ** 2 + 2 * ACCEL * x), math.sqrt(cap[i + 1] ** 2 + 2 * DECEL * max(d - x, 0)))
        v = max(v, 1.0)
        if t >= next_at:
            w = x / d if d > 0 else 0
            a, b = pts[i], pts[i + 1]
            out.append((round(t, 1), a[0] + (b[0] - a[0]) * w, a[1] + (b[1] - a[1]) * w, v, course[i], lim))
            next_at += 1.0
        x += v * dt
        t += dt
        while i < n and x >= seg[i][0]:
            x -= seg[i][0]
            i += 1
    end = pts[-1]
    out.append((round(t, 1), end[0], end[1], 0.0, course[-1], seg[-1][2]))
    return out


class Car:
    def __init__(self, host):
        import paramiko
        password = open(os.path.join(ROOT, 'local', 'password.txt'), encoding='utf-8-sig').read().splitlines()[0]
        self.c = paramiko.SSHClient()
        self.c.set_missing_host_key_policy(paramiko.AutoAddPolicy())
        self.c.connect(host, username='root', password=password, look_for_keys=False, allow_agent=False,
                       timeout=20, banner_timeout=60, auth_timeout=60)

    def run(self, command, data=None):
        print('car$ ' + command + (' (%d bytes in)' % len(data) if data is not None else ''))
        i, o, e = self.c.exec_command(command, timeout=60)
        if data is not None:
            i.write(data)
            i.channel.shutdown_write()
        out = o.read().decode('utf-8', 'replace')
        if o.channel.recv_exit_status():
            raise SystemExit('failed: %s %s' % (command, e.read().decode('utf-8', 'replace')))
        return out

    def close(self):
        self.c.close()


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--to', type=coords, help='destination LAT,LON')
    p.add_argument('--from', dest='start', type=coords, help='start LAT,LON (default: where the car stands)')
    p.add_argument('--factor', type=float, default=1.0, help="OSRM's speeds times this (default 1)")
    p.add_argument('--kmh', type=float, help='one speed everywhere instead of OSRM\'s')
    p.add_argument('--host', default='169.254.199.99')
    p.add_argument('--no-upload', action='store_true', help='only write the file')
    p.add_argument('--stop', action='store_true', help='remove the drive from the car: its own position again')
    a = p.parse_args()
    if a.stop:
        car = Car(a.host)
        car.run('rm -f %s' % REPLAY)
        car.close()
        print('stopped: nbt_carplay sends the car\'s own position again')
        return
    if not a.to:
        p.error('--to LAT,LON is needed (or --stop)')
    car = None
    start = a.start
    if not start:
        if a.no_upload:
            p.error('--from is needed with --no-upload')
        car = Car(a.host)
        line = car.run('cat /fs/ram3/nbt-aa-gps').split()
        if len(line) < 2:
            raise SystemExit('no position from the car yet (/fs/ram3/nbt-aa-gps): is "Use the car\'s GPS" ticked?')
        start = (int(line[0]) / 1e7, int(line[1]) / 1e7)
    print('route from OSRM (router.project-osrm.org)...')
    pts, legs, metres, secs = osrm(start, a.to)
    points = drive(pts, legs, a.factor, a.kmh)
    known = sum(d for d, _, lim in legs if lim) / max(sum(d for d, _, _ in legs), 1)
    text = '# fake_drive.py %s: %.1f km, %d s, %d points\n' % (time.strftime('%Y-%m-%d %H:%M'), metres / 1000,
                                                              points[-1][0], len(points))
    text += ''.join('%.1f %.7f %.7f %.2f %.1f %d\n' % pt for pt in points)
    folder = os.path.join(ROOT, 'build', 'fake-drive')
    os.makedirs(folder, exist_ok=True)
    path = os.path.join(folder, 'drive-%s.txt' % time.strftime('%Y%m%d-%H%M%S'))
    with open(path, 'w', newline='\n') as f:
        f.write(text)
    print('%.1f km, %d min %02d s (OSRM: %d min), %d points, the road\'s limit known on %.0f %% of it -> %s'
          % (metres / 1000, points[-1][0] // 60, points[-1][0] % 60, secs / 60, len(points), known * 100, path))
    if a.no_upload:
        return
    car = car or Car(a.host)
    car.run('cat > %s.tmp' % REPLAY, text.encode())
    car.run('mv %s.tmp %s' % (REPLAY, REPLAY))
    car.close()
    print('playing: the phone gets these positions from now on (the logs: "location: REPLAY", Android Auto "AA_LOCATION REPLAY")')
    print('stop with: --stop (or by driving off, or a reboot)')


if __name__ == '__main__':
    sys.exit(main())
