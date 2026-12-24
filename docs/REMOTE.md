# iDrive in the browser (nbt_remote)

`nbt_remote` is a small web server on the car. It shows iDrive's screen in a web page and takes the controller from there:
turns, tilts, the push and MENU, BACK, OPTION, MEDIA, RADIO, TEL, NAV, long presses included. It is a program of its own.
Off by default.

Use it with the car parked, not in reverse: the first picture after the page is opened stops iDrive's screen for a moment (0.13 s),
all others do not (see [The picture](#the-picture)).

## In iDrive: Enable web interface on port 8000

Settings > System > Developer Options > **Enable web interface on port 8000** starts it at once and at every boot (30 s after the plugin), unticked ends it. Then
open `http://169.254.199.99:8000/` (the ENET cable) and log in as `admin`, password `admin`; change that on the Password page.
The box is the package file `web-server`; `web-server.sh` of the slot makes what runs fit it (`scripts/nbt-web-server.sh`). The
log is `/fs/ram3/nbt-web-server.log`, 256 KB at most.

- **Unticked** nothing of it runs or is copied to memory.
- **Ticked, nobody connected:** one process (`nbt_remote --service`) that waits for a connection, without a timer: no CPU, and
  nothing of the car is open, no bus, no window server, no GPU (PC: 0 wake-ups in 5 s).
- **Somebody connects:** it starts the program itself as a child, which opens what it needs: the controller's bus when a page is
  open, the window server and the GPU for the pictures. 20 s after the last connection is closed the child ends, and all of
  that with it. A child that crashes is started again with the next connection, after 5 s at the earliest. A page that stays
  open in a browser is a connection; in a tab in the background it gets no pictures.

`nbt_knob` takes the page for another controller: over CarPlay / Android Auto its keys and the car's own count alike
(`ctrl_sources.hpp`; until 2026-12-16 only those of the first one that had turned, so with the page first the car's controller
had no MENU, BACK, push and tilts there until the next boot).

## SSH and SFTP on the same port

Developer Options > **Enable SSH and SFTP on port 8000** (the package file `ssh-server`, off by default; owner 2026-12-23)
serves SSH on the web interface's port: `ssh -p 8000 admin@169.254.199.99`, `scp -P 8000`, `sftp -P 8000`, WinSCP. The
user and the password are the web interface's (the Password page changes both at once), and whoever has them is root, with
the web page's terminal's `PATH` and `LD_LIBRARY_PATH`. Keys are not accepted yet. Each box works without the other: with
only this one ticked the port answers SSH and closes a browser's connection.

- **How the port is shared:** `nbt_remote` looks at a new connection's first bytes (`src/remote/ssh.hpp`). `SSH-` is an SSH
  client, anything else a browser (`0x16`: https). A connection that says nothing for 2 s is an SSH client waiting for the
  server's line, which the protocol allows; a browser always speaks first.
- **Who serves it:** [Dropbear](https://matt.ucc.asn.au/dropbear/dropbear.html), started for that one connection
  (`dropbear -i`, the connection as its stdin and stdout), and for files OpenSSH's `sftp-server`, which Dropbear starts. No
  SSH program runs while nobody is connected, and an SSH client does not start the web program (nothing of the car is
  opened for it). `web-server.sh` copies both next to `nbt_remote` in `/fs/ram3/nbt-web-server`; unticking the box ends
  the open sessions and removes them.
- **The login:** `nbt_remote` gives Dropbear the user and the password in its environment; Dropbear's `getpwnam()` and
  `crypt()` are ours (`src/ssh/nbt_ssh_auth.c`): the web interface's user is root's entry, and only the right password
  matches. They are taken out of the environment before a session starts. No file of Dropbear or OpenSSH is changed.
- **The host key:** one Ed25519 key, made at the first connection, `ssh-host-key` in the package's folder, so it stays over
  updates (an uninstall removes it).
- **The build:** both are fetched at a fixed commit into `local/` and compiled with the rest (`scripts/ssh_deps.py`,
  `scripts/build_qnx.py`): Dropbear 2026.95 as a server alone (password login, no forwarding of X11 or agents, no zlib)
  with its own libtomcrypt, and `sftp-server` of OpenSSH 10.6p2 without OpenSSL. Their `config.h` for QNX 6.5 is in
  `src/ssh`, written by hand in place of their `configure`.
- **Tried** on the emulator (2026-12-23): `ssh`, `scp` and `sftp` of OpenSSH 10.6 and Paramiko, a shell in a
  pseudo-terminal, 1 MiB up and down unchanged, a wrong password and `root` refused, the page still served, the box
  unticked. The emulator gets `/dev/urandom`, `/etc/passwd` and `devc-pty` for it, which the car has. Not tried in the car.

## Over the car's Wi-Fi

While wireless CarPlay's Wi-Fi is on (the head unit's own module or a USB stick), a phone or a laptop on it opens
`http://192.168.105.1:8000/` (https too), also while CarPlay runs on that phone. The Wi-Fi's password is in
`NbtAndroidAutoRT/wifi.psk`; an iPhone with CarPlay is on it already. `nbt_carplay` passes the connections on
(`src/carplay/cp_web.c`), because the phones' network ends in it. **The login is needed there as everywhere: change `admin` /
`admin` first**, whoever is on the Wi-Fi and knows it has a terminal as root. The picture goes over the same Wi-Fi as CarPlay.
Not with wireless Android Auto.

## By hand: build, copy, start

Untick the box first.

Set `%CAR%` as in [WORKFLOW.md](WORKFLOW.md).

```
python scripts\build_remote.py
%CAR% "cat > /fs/ram3/nbt_remote && chmod 755 /fs/ram3/nbt_remote" < build\nbt_remote
%CAR% "LD_LIBRARY_PATH=/opt/sys/lib:/lib:/usr/lib /fs/ram3/nbt_remote"
```

Then open `http://169.254.199.99:8000/` and log in as `admin`, password `admin`. Ctrl+C in the terminal ends the program, as
does closing the window (if it still runs, see `%CAR% "pidin -p nbt_remote"`: `%CAR% "slay nbt_remote"`). `/fs/ram3` is memory: a reboot of the head unit removes everything.

The file contains the web pages too. At its start the program writes them to `nbt-remote/` next to itself; they can be
edited there (reload the page to see it) and stay until another build is started.

## Settings: remote.conf

`/var/opt/hmi/data/rw/NbtAndroidAutoRT/remote.conf`, lines `key=value`, `#` comments, as `wifi.conf`; none: the defaults.
Restart the program after a change. The Password and Language pages write into it.

| Key | Values | Default |
|---|---|---|
| `port` | 1 to 65535, see below | `8000` |
| `bind` | the address it listens on; `0.0.0.0`: all of the car's, `127.0.0.1`: only from the car | `0.0.0.0` |
| `user`, `password` | 1 to 64 printable characters | `admin`, `admin` |
| `language` | a folder of `lang/`: `en-US`, `ro-RO` | `en-US` |
| `stream` | the picture's name in its address | `idrive` |
| `fps` | pictures a second while a page is open, 0.1 to 30 | `1` |
| `max_fps` | the most a page may choose, and for 1.2 s after a key | `30` |
| `fast` | `1`: as `--fast`, see [The picture](#the-picture) | `0` |

The car's packet filter (`/opt/sys/etc/pf_OBD_vlan0.conf`, `pf_OBD_sta0.conf`) lets in only some TCP ports from the
diagnostic network (the ENET cable, 169.254.199.99): 22, 23, 80, 851, 3804, 6801, 6811 and 8000. With another port the
program starts and listens, but the browser gets no answer (car 2026-12-16, port 8080).

`--conf FILE`, `--port N` and `--root FOLDER` (instead of `nbt-remote/`) are for tests. The login is HTTP Basic
authentication without encryption: whoever can listen on that network can read it. Everybody has to log in, programs
on the car itself too.

## The picture

`WalHmiInterface::screenshot(path)` in `libwal_nvidia.so` asks BMW's window server (`WalServer`) for a PNG of the screen. The
server reads back what it has put together (iDrive, map, video), opens the file, packs and writes the PNG, all between two
frames, so the screen stands still meanwhile. The page shows for how many ms.

Car 2026-12-16: the picture was read back after about 110 ms, the PNG took another 1.2 to 1.9 s. So the path is one that
`nbt_remote` serves itself, `/dev/nbt-remote-screen` (a QNX resource manager): the server waits in `open()` for the answer, and
meanwhile `nbt_remote` takes the pixels out of its memory (`src/remote/wal_grab.h`), sets the height of the picture it is
about to pack to 1, a variable on its stack that is gone a moment later, and answers with an error. `WalServer`'s whole
screenshot function run on a PC: 111 ms with its PNG, 3 ms this way, the same pixels. Every value on the way is checked; if
one is not as expected, the program says so and takes the PNG from a file in `/fs/ram3` from then on.

For that case there is **`--fast`** (or `fast=1`): zlib's slowest setting, 9, which `WalServer` uses, is made to mean the same as
1, the fastest: 12 bytes of zlib's table of settings, in `WalServer`'s memory (`src/remote/wal_fast.hpp`), put back when
`nbt_remote` ends. In the car the screen stood still for 333 to 375 ms with it. (Our own instructions in `WalServer` are not
possible: the car refuses to change its code and does not run any in its data, both tried on 2026-12-16.)

**From the GPU** (`src/remote/nv_screen.hpp`; car 2026-12-16: the same picture, the screen does not stop): what takes the 110 ms is the graphics driver, which fetches the
screen in 80 pieces of 6 lines and waits for the GPU after each. So after the first pictures `nbt_remote` does without the window
server: it looks up in its memory which of its screen buffers is in front, has the driver give it access to that buffer (as
the window server gets the programs' windows) and lets the GPU copy it, all at once, in a channel of its own. `WalServer` is
only read and the screen does not stop. It is used only when the car's `libEGL`, `libnvgpu` and `libnvblt` are the ones this was
written for and a picture taken this way is the window server's own (97 % of the pixels; both are taken one after the other,
so while the screen moves it is tried again, up to 40 times). Anything else, or a GPU that does not answer within 3 s: the window
server's pictures go on, and the program says why. `--no-gpu` does without. On a PC the car's `libnvblt` was run with a pretended
GPU: 80 copies the driver's way, 1 this way, the same pixels.

In the car a picture still took 110 to 130 ms this way, though nobody waits for them any more: 98 of them the CPU reading the copy,
as the driver maps that memory uncached, whatever it is asked for, and every 4 bytes go over the bus by themselves. So
`nbt_remote` maps the same memory once more, cached, or else reads it 16 bytes at a time (`src/remote/nv_read.h`); it
measures both at the start, says so, and takes the faster one (car 2026-12-16: 34 ms 16 bytes at a time, 5 ms cached; a picture read
back in 24 to 34 ms). Then one pass over the picture and the last one makes what goes to the page: all of the screen as QOI,
with the pixels that did not change as "stays" (`FF`, not in QOI; `Qoi` in `frame.hpp`). Car 2026-12-16: 30 to 57 ms a
picture in all, 30 to 130 KB; seen from a PC the first one after a turn comes after 90 to
170 ms, the next ones 20 to 150 ms apart, 75 on average: 4 to 6 pictures of a knob turn's animation, which lasts about 0.4 s.
Where the time beyond the 30 to 60 ms of a picture goes is not known; there are new frames enough, the window server shows up to
60 a second. 12 changes one after the other gave exactly the whole picture. And the
driver counts the frames: while that number stays there is nothing to copy. While one picture is packed the GPU copies the next one
(`src/remote/pipeline.hpp`, not tried in a car yet), and two may be on their way to the page. For 1.2 s after a key `nbt_remote` waits for each new
frame and takes it at once.

`nbt_remote` then compares the picture with the last one, at a priority below iDrive's, and sends the page only the part that
changed, as [QOI](https://qoiformat.org) (one quick pass over the pixels; the page's script takes it apart), over the
WebSocket; the next one goes out when the page has shown the last, so old pictures never pile up. One is taken only while a
page is open and in front: once every 1 / `fps` s; 40 ms after a key, and then up to `max_fps` a second for 1.2 s. The screen
gets at least twice as long as the last picture took, after a key as long.

`http://<car>:8000/stream/idrive` gives the whole picture alone, as a PNG.

`WalServer` has a web server of its own (`startWebserver`), not used here: it only sends such a picture, its thread has no
graphics context of its own, and it keeps the window server's lock while it sends, so a slow browser would stop the screen.

## The controller

The keys go out as the controller's own MOST messages (FBlock E5, `C20` keys, `C10` turns; `src/remote/ccs.hpp`), as
`nbt_knob` sends MENU and BACK to iDrive. While CarPlay or Android Auto is on the screen iDrive does not get them, so they go the
ways `nbt_knob` has for the driver's: tilts, OK and a short BACK to the phone, MENU and a long BACK (0.7 s) to iDrive. In iDrive
a long BACK opens CarPlay / Android Auto, when that is on in the plugin's settings; so a short one goes out on its release. A key is down as long as it is held in the page; iDrive takes the time of a long
press itself. A key is let go when its page goes away, and after 20 s at the latest.

On the page: the iDrive controller on the left (the cross tilts, the round arrows either side of it turn, its buttons either side), the cluster with the steering wheel's PHONE and roller on the right; the buttons, the mouse wheel over the picture (turn), and the keyboard: up / down turn, left / right tilt,
Shift + up / down tilt up / down, Enter the push, Esc or Backspace BACK, M MENU, O OPTION, 1 MEDIA, 2 RADIO, 3 TEL, 4 NAV.

**The steering wheel's roller** (up, push, down; held 0.7 s: the long push): `wheel` messages; `nbt_remote` appends
them to `/fs/ram3/nbt-aa-wheel` as the roller's own values (C30 80 / 7e, C31 01 / 00), which `nbt_knob` takes in its main
loop as the car's (`wheelValue`): the cluster's lists (calls, track, the overlay menu) answer them. iDrive's own lists
do not: they get only the real roller.

**The simulated instrument cluster** beside the controller: what `nbt_cluster` drew there, rebuilt from the commands
that went to the cluster (`src/android_auto/knob/cluster_scene.hpp`: polygons, colours, texts, BMW's bar, shown / hidden,
swapped), or `nbt_knob`'s list (its symbol, signal bars, the row in focus between the orange lines, the arrows, a selection
list's scroll bar). Both write their state to RAM when it changes (`/fs/ram3/nbt-cluster-scene`, `nbt-cluster-list`, a
few KB); `nbt_remote` reads them every 100 ms only while a page shows the picture and sends a change (`cluster_scene`,
`cluster_list`). Placed as on a plain 6WA with BMW's shapes, measured off the owner's photos (2026-12-19); the car's
own gauges and traffic signs are not known (their column is outlined). Not pixel for pixel: the cluster's fonts and
list layout are approximations.

## Statistics

Read from the kernel itself, no program is started for it (`src/remote/stats.hpp`): the CPU's load (all of it without procnto's idle
threads), the adaptive partitions as `aps show -v` has them (the last 100 ms, 1 s, 10 s), and every program with its CPU time since the
last look, priority, threads and private memory (the sum of its private mappings, an estimate, a few programs each time). Percent
are of all CPUs. The search box takes parts of names with commas between them (`HmiMain3D,nbt_remote`) and adds up what it shows. Every second, or what the page says (0.25 to 60 s; `stats_ms`), and only while the page is in front. Under it
the last 40 pictures of the live view, step by step: how long it waited for a new frame, the GPU's copy, the queue, the packing,
the hand-over.

## Terminal

A shell (`/bin/sh`) in a pseudo-terminal of `devc-pty`, shown by [xterm.js](https://xtermjs.org/) (`src/remote/term.hpp`), so `vi` or
`top` work as over SSH. It has the rights of the web server. It ends when the page is closed; eight at the same time at the most.
Car 2026-12-16: it came up, but Ctrl+C did nothing ("won't have full job control"): the shell had no controlling terminal, as it was
started as the leader of a process group. Corrected since, not tried in a car yet.

## Files

The head unit's folders: a click opens a folder or downloads a file, Upload or dropping files puts them into the folder that is
shown. Everything else is for the terminal. A folder is looked at in a thread of its own (`src/remote/folder.hpp`); what is in
`/dev` is only listed, and nothing in `/dev` and `/proc` can be downloaded, as reading there may wait for ever or do something. An
upload goes next to its place first (`.upload`) and is renamed when it is whole. "Make programs and scripts executable": files that
begin like one (`ELF`, `#!`) get 755, all others 644. Without the page: `curl -u admin:admin --data-binary @x
"http://<car>:8000/upload?path=/fs/ram3/x"` (`&program=1`: executable, `&program=auto`: when it begins like a program),
`curl -u admin:admin -O "http://<car>:8000/download?path=/fs/ram3/x"`.

## https, the microphone

The same port serves https too (a TLS connection begins with 0x16). The certificate is the car's own: `web-server.sh` makes it when
the server is enabled (`nbt_remote --make-cert`, a P-256 key, self-signed, in `NbtAndroidAutoRT/remote.pem`) and deletes it when
it is disabled; the browser asks once whether to trust it. Browsers give the microphone only to https pages: **Microphone** in Live
view sends it, 16 kHz mono, over `/mic` into shared memory (`src/remote/mic_tap.h`). While it comes (fresh within 300 ms), nbt_carplay
and oneplus_native give the phone that instead of the car's microphone, whose capture goes on as before. Not tried in a car yet.

## Settings

The plugin's menu. The browser draws it out of the file iDrive has it from, `NbtAndroidAuto.xml` of the running slot (`/menu.xml`):
pages, rows, texts, sliders' ranges. Which control writes which file is in `src/idrive/settings.hpp`, one list for the plugin and the web
server. So a new page or row in the XML is on the web page without a change there, and a new setting as soon as it is in that list, which
iDrive needs too. What neither knows is greyed. By hand: buttons that do something (Reset, Reboot, the other slot: `kButtons` in
`src/remote/menu.hpp`) and sliders. Greyed on purpose: Dead reckoning, "Listen to CarPlay / Android Auto".

iDrive's menu reads the files again every 500 ms while one of its settings pages is open, the web page every 2 s while its tab is in front;
so each shows what the other changed. A setting with a * still needs a restart. The texts are the XML's, English.
Emulated on a PC only so far (2026-12-16).

## Updates

Installs another version of NBT Android Auto / CarPlay out of the Windows installer (the `.exe`; any with slots, from 2026-12-07 on). The
page reads the list at the end of the installer (PyInstaller's) and sends the car only the package's own files, 3.5 of 19 MB; they are in
there one by one, packed with zlib, with the manifest. The car does what the installer does over SSH (`src/remote/update.hpp`), and shows
the same lines: everything is checked first (SHA-256 of each file, only names in our own two folders), then it goes into the slot that
is not running, or the one chosen, marked as not complete until it is, and the next start of the head unit takes it; should that one not
come up, the loader starts the other slot. Settings stay. Nothing is signed: who can log in can install. A PyInstaller with another
kind of list: the page says that it cannot read the file.

**Reboot** runs `nbt_reset` of the version in use, as Settings > System > Reboot does, and says what the head unit answered.

## Cluster

nbt_cluster's demo and a 6WA's layout, tried parked (`static/cluster_9E3B6A51C2D8.js`, `cluster_*` messages in
`nbt_remote.cpp`): the phone's guidance, Demo (our scenes), Manual (exactly the turn, exit number and angle, distance,
street, lanes, speed limit and alert set on the page, sent as they change) or Colours (the palette numbers 0x00..0x1F as
squares in the picture's area, 8 a row from the top left, as `nbt_cluster --palette`), in `/fs/ram3/nbt-cluster-demo`,
gone after a restart;
the layout's sliders, kept in `cluster-6wa-tune` when let go, "Revert to defaults" removes it. The page shows the values
nbt_cluster says it uses (`/fs/ram3/nbt-cluster-layout`). Details: [CLUSTER-GUIDANCE.md](CLUSTER-GUIDANCE.md).

## Route

A drive played back to the phone while the car stands, so that Apple Maps, Waze, Google Maps and the cluster's guidance can be tried
in the garage (`static/route_6D2A94F17C3B.js`; the same as `scripts/fake_drive.py`, [CARPLAY.md](CARPLAY.md)). An iPhone gets it
from nbt_carplay (`src/carplay/cp_loc_feed.c`), an Android phone from the Android Auto session (`src/android_auto/aa_replay.hpp`,
in place of the car's position it sends once a second; host-tested, the build not tried in a car yet). With Settings > Navigation >
"Offer CarPlay / Android Auto data from vehicle's GPS" ticked (the page says so when it is not):

- Click the map where to go. The route comes from OSRM's public router, asked by the browser (the car has no internet), from where the
  phone is told it is: the simulated position while a drive is there, else the car's. The page makes the drive: OSRM's speed for each
  stretch of road (from its road type and limits), slower before bends (35 km/h under 45 degrees, 25 under 90, 15 sharper), 1.5 m/s²
  up and 2 m/s² down, a point a second.
- **Start** sends it to the car (in parts: a WebSocket frame holds 16 KB) as `/fs/ram3/nbt-aa-location-replay`; the phone's session plays it
  to the phone instead of the car's position. **Stop** removes it. Driving off ends it too.
- **Speed** (0.5x to 10x) applies at once: the drive goes on that much faster, its speeds too (`nbt-aa-location-replay-factor`), to skip
  the dull stretches.
- The red dot is the position the phone is given (`nbt-aa-location-replay-status`, once a second), the blue one the car's GPS.

Messages: `route_state` (back: `car`, `gpsOption`, `loaded`, `sim`), `route_drive` (`part`, `last`, `text`), `route_factor` (`factor`),
`route_stop`, `route_error` back. This page loads the map (OpenStreetMap's tiles) and the route (OSRM) from the internet, from the
browser: they are sent the area shown, the start and the destination.

## The web pages

Built like the Apollo project's web UI:

| Place | Contents |
|---|---|
| `wwwroot/default.html` | the page; `[[_name]]` a value, `[[A text]]` a text of the language file (English: the text itself) |
| `wwwroot/default_navs_<feature>.html`, `default_tabs_<feature>.html` | a feature's tab and its content |
| `wwwroot/static/index.js` | the common script; served as `/static/default.js` with the features' scripts in it |
| `wwwroot/static/<feature>.js` | a feature's script |
| `lang/<language>/<feature>.json`, `lang/map.json` | the texts; the languages' names |

Forms are POSTed and come back as `/?p=<tab>&msg=<text>`. The page and the server talk over a WebSocket, JSON with
`action`: `idrive_onButtonEvent` (`id`, `status`), `idrive_view` (`on`, `fps`), `idrive_ack` (`seq`) to the server,
`idrive_error` back; the pictures are binary messages (`pictureMessage` in `nbt_remote.cpp`). Everything the page needs is on the car; it loads nothing from the internet, but for the Route tab's map and route.

## Test on a PC

```
g++ -std=gnu++98 -Wall -Wextra -Isrc/remote -Isrc/android_auto/knob/ref src/remote/test_remote_host.cpp -lz -lpthread -o t && ./t
g++ -std=gnu++98 -Wall -Wextra -pthread -Isrc/remote src/remote/nbt_remote.cpp -lz -o nbt_remote
./nbt_remote --root src/remote --conf my.conf --pictures a.png b.png
```

The first takes copies of the car's `WalServer` and `libz.so.2` as arguments, to check what `--fast` changes. The second is the server
itself with pictures from files; the MOST messages are printed.

## To find out in the car

- whether the camera is in the picture (iDrive, the trip computer and CarPlay are, car 2026-12-16)
- what the time between two pictures goes to beyond the 30 to 60 ms one takes
- whether the first turn of the real knob right after ours is taken as it should
- whether a long BACK opens CarPlay / Android Auto, and MENU and a long BACK leave it
