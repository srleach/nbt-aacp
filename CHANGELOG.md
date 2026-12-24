# Changelog

Versions are named after the build date of the installer payload. Since 2026-12-07 the package version is the
GitHub build's name (`2026.12.07.17-b345a1ff`: UTC date, run number, commit) with `+CLEAN` or `+DIRTY`; iDrive's
Settings > About shows it for each slot.

## Unreleased (fork valinet/nbt-android-auto)

- Route simulation for Android Auto: the web page's Route tab (and `scripts/fake_drive.py`) plays its drive to an Android
  phone too, so Google Maps' guidance and the cluster can be tried parked. The Android Auto session sends the drive's
  points in place of the car's position, with Navigation's "Offer CarPlay / Android Auto data from vehicle's GPS" ticked
  only and never while the car moves, and writes the page's status (`src/android_auto/aa_replay.hpp`). The page says
  "the phone" where it said "the iPhone" ([docs/REMOTE.md](docs/REMOTE.md)): host. Car 2026-12-24 (F11, 6WA, Pixel 9 Pro
  XL): Google Maps followed positions written by hand into `/fs/ram3/nbt-aa-gps`, 20 km from the car and moving; this
  build itself is not tried in the car.
- Cluster and HUD: when the car's network restarted while guiding (ignition off for a moment, the head unit still on),
  the 6WB's cluster empties itself and we went on sending changes only, so the arrow and street stayed away till the
  route ended. Everything is drawn again 3 s after the network is back, on a 6WA too: host, not tried in the car.
- Android Auto with the phone also on the car's Bluetooth telephone: iDrive's call screen no longer shows for a few
  seconds when a call starts, Android Auto's picture stays in front while its page is brought back under it: host (the
  decision only), not tried in the car.
- Developer Options > "Enable SSH and SFTP on port 8000": SSH, `scp` and SFTP on the web interface's port, with its
  user and password, as root. `nbt_remote` tells an SSH client from a browser by the connection's first bytes and gives
  it to Dropbear 2026.95, started for that connection alone; files go through OpenSSH 10.6p2's `sftp-server`. Both are
  built with the rest from a fixed commit, unchanged. "Enable web interface" is now "Enable web interface on port
  8000"; each box works without the other ([docs/REMOTE.md](docs/REMOTE.md)): emulator.
- 6WA: a roundabout Waze shows as a ring with its arrow (the way out, no exit number) is BMW's near view from 320 m,
  its arrow through the ring to that exit, instead of our ring with nothing in it. Far away and with an exit number
  as before; a 6WB as before: host.
- "Always resume playback when displaying the image" is off by default (its file is now `resume-back`, there when
  ticked; a ticked box of before has to be ticked again): host.
- A selection page (the overlay's, the driver side's, ...) stays after a choice; BACK leaves it: not tried.
- An empty device list (USB, Manage USB devices, Wireless) shows a grey "(no entries)" line in its place, on the web
  page too: car (the line), host.
- Wireless Android Auto ends when its phone is unticked in Settings > Connections > Wireless, as CarPlay does (it
  went on until the phone left): host.
- Installer: Uninstall removes a package from before the boot service at once (its loader reads no queued request:
  it said queued, and after a restart nothing had happened; discussion 249). Over SSH only: installer test.
- The device lists' checkboxes stand where iDrive's own checkbox rows have theirs again: the two settings for that are
  read from the car's widget file, as the other numbers. Emulator.
- A long BACK (or the menu entry) shows CarPlay / Android Auto at once again: the second in which the picture stays
  behind iDrive's window is only for a popup that leaves; the 150 ms wait before a key goes to iDrive is out: emulator.
- Settings: no widget setting of ours in the lists any more: those have other numbers on other software, and the rows
  were unreadable on G14024I (BainHAMMER, discussion 249). A row with its value is the car's plain list, name and value
  as two columns, no box; an option page's two-line rows are BMW's own row, by its name, where the car has it. Emulator.
- The checkbox and the check mark of the lists are read from the car's own widget file (by the widgets' names), no
  longer fixed numbers of one software. Emulator.
- The see-through page (popups over the picture) takes its layer property from the car's own widget file as well: the
  fixed number was this software's, and G14024I has another one. Emulator (the number read; no session there).
- The Bluetooth services are not renewed in the same second the paired phones are asked for: an iPhone was turned down
  then and asked again only 3 s later: host.
- Bluetooth: an answer that comes faster than the call returns is still taken as ours. It was lost, and Android Auto's
  service was then gone till the next renewal, up to 30 s (found by BainHAMMER, discussion 243): host.
- Menu: a page sends iDrive the option lists of its own rows only, not all nine each time (also his): not tried.
- A call on iDrive's telephone 2 is seen too (connections `163` / `160`): Android Auto / CarPlay comes back over iDrive's
  call screen, and the phone's music pauses for the call, as with telephone 1: not tried in the car.

### In short: what test/next has that the release 2026.12.14.48 does not

For testers. One line per change; the entries below this list have the details. After each line: **car** = seen
working in a car, **host** = tested on a PC only, **simulated** = drawn by the cluster simulator, which is fitted to
photos of an F10's 6WB and HUD; neither was driven. Everything marked "off by default" changes nothing until it is
switched on.

**Wireless CarPlay without a bridge board** ([docs](docs/WIRELESS-LOCAL-WIFI.md))

- The head unit need not be coded `BTAS_IAP` any more: the iPhone's iAP channel over the car's Bluetooth is opened by our
  own `nbt_btlink`: car. A coded car works as before: host.
- Unticking the phone for wireless during CarPlay: the phone's channel is closed before our Bluetooth services are
  removed (car 2026-12-22: the head unit restarted shortly after; that this was the cause is not shown yet): host.
- A phone's Bluetooth channel is asked for only right after its service was registered anew and the car confirmed it
  (car 2026-12-22: the head unit restarted while an iPhone connected after the start; the car's Bluetooth program
  crashes on a connect whose service it does not have). Each change of the car's answer to a registration is logged:
  host.
- Wireless Android Auto: a phone that is connected over Bluetooth but does not ask, or that did not get on the Wi-Fi, is
  invited again every 30 s (our Bluetooth service registered anew); before, the screen stayed at "waiting for a phone
  over Bluetooth": host.
- Wireless Android Auto and CarPlay side by side: the phone that comes decides, no switch
  ([docs](docs/WIRELESS-ANDROID-AUTO.md)): host.
- With a USB Wi-Fi stick in the car's USB port, one of these four: TP-Link Archer T3U (F10), T3U Nano (F15) and Mercusys
  MA30N (F11), all RTL8812BU at 5 GHz, 40 MHz and two streams, or TP-Link Archer T2U Nano (F30, RTL8821AU): car. What to
  buy and how to set it up: [docs/WIRELESS.md](docs/WIRELESS.md).
- With the head unit's own Wi-Fi module, no extra hardware (2.4 GHz, 802.11g): car, on two head units. It needs the
  car's Wi-Fi antenna (without it the signal is too weak, measured on two cars) and is used when nothing is on USB.
- A phone is used without a cable once it is ticked in Settings > Connections > Wireless; there is no other switch: car.
- Wireless Android Auto over the stick: car on an F11.
- The network's name is `BMW ` and the last 5 characters of the VIN, the same as the car's Bluetooth name (`ssid` in
  `wifi.conf` sets another): host.
- The first connection works at the first try, CarPlay comes back by itself when the iPhone returns after being out
  of range, and a session no longer ends at the edge of the range while the iPhone is still heard: car, with the
  head unit's own module (the stick runs the same code, not tried with it).
- A stick that hangs or is pulled out is started again, and `/dev/IAP1` is taken back from BMW's iPod driver: car.
- CarPlay over a stick is there sooner after the car's start: the stick starts while iDrive still boots, not after it (it
  took 8 of an F10's 60 s to the first picture), and the numbers for pairing with the iPhone are made ahead (0.65 s, over
  the cable too): host.
- Sound: a packet lost on the Wi-Fi is asked for again (car: 4 of 4 came back in 90 s of music) and one that does
  not come is covered instead of skipped (host). The AAC decoder needs about half the CPU: 14 % to 8 % of one core,
  measured in a car.
- Wireless music is rounded right to 16 bits: the fixed-point decoder took 1 LSB off every negative sample; now
  within 1 LSB of floating point (host).
- Picture: a still screen no longer shows "Device connected" for a moment: host (the cause is the likely one, not
  seen in a log).
- The empty page no longer shows before the picture when CarPlay / Android Auto comes back (up to 0.25 s, car 2026-12-22).
- iDrive's drive mode screen (Comfort / Sport / Eco Pro) opens straight over the live picture and goes straight back to
  it, as with BMW's own video, with no empty page before or after it: emulator. Its other popups (Check Control) take the
  same way: not tried.
- MENU pressed just as the picture comes back is no longer lost, with an empty page left on the screen: emulator.
- After reversing, the picture waits for BMW's camera stream to close; before it, it could restart the head unit: host.
- CarPlay / Android Auto that connected while the parking display was open comes up when that closes: host.
- MEDIA, TEL and NAV under "Forward buttons" go straight to CarPlay / Android Auto: iDrive no longer gets the key, so its
  own page does not show first (0.26 to 1.85 s before, car 2026-12-22). On software where the place is not known they are
  undone with BACK as before: emulator.
- MENU right after a redirected MEDIA / NAV / TEL key is no longer taken back: host.
- The music stays paused while the car's own voice dialog is open (short press of the steering wheel's voice button): host.
- CarPlay: a call in an app (WhatsApp, FaceTime) keeps the car's telephone sound to its end: host.
- The iPhone is on the car's Bluetooth again after a wireless session with "Maintain Bluetooth" off: car.

**The controller's touchpad** (Interaction > "Use controller touchpad in CarPlay / Android Auto", off by default)

- With an iDrive Touch controller, its pad works CarPlay and Android Auto: swipe up or down to turn, a long swipe left or
  right to tilt, double tap to push. A single tap does nothing, so a resting finger selects nothing. The pad is switched
  on only while the picture is on screen, so without the tick nothing changes. How the pad talks was found out by
  aurimelisltu, mmsa-tech and bralex3399, and aurimelisltu's own program works this way in an F31: host.

**Navigation in the cluster and the Head-Up Display**

- Waze after a new route: the cluster and HUD follow within half a second. The iPhone sends up to 30 pictures a second
  then, each was read in turn at 0.1 to 0.17 s, and the cluster stood empty for 4 to 6 s, up to 23 s behind (car
  2026-12-22). Now only the newest picture is read, a reading takes about a third of the time, and the last card stays
  while Waze shows its "Rerouting" words in any language (8 s at most): host.
- Waze's streets: Lithuanian, Latvian, Polish, Czech, Estonian and other letters with marks are read ("J. Tiškevičiaus
  g." came as "|. TiSkeviciaus g."); not yet ß æ ø ł đ, whose picture is kept as `snapshots/alt-08.pgm` and up: host.
- 6WB: cluster and HUD show the same street at the same moment. The cluster got 15 characters, the HUD 24, and the HUD
  kept the turn before's street until 700 m before the next (car 2026-12-22). A street now fills the field by the real
  width of its letters: "J. Tiškevičiaus g." whole, "Abiejų Tautų Respublikos pl." as "Abiejų Tautų Respubli.":
  simulated.
- Waze's roundabouts: a ring drawn closed was not known (street and distance without a symbol), now it is, and the
  exit's number in it is read only where it is clear. On a 6WB and its HUD exits 1 to 4 are BMW's own roundabout symbol
  going right, straight on, left and back; with any other number, or none, BMW's small ring without a way. Waze gives the
  number alone, so at a roundabout that isn't a plain cross the drawn way can differ from the road's: host, simulated.
- Waze's slight turn or exit to the left (a white arrow beside the grey road ahead) and its U-turn to the right show
  their arrow. The reader knew them only the other way round: host, with a photo of the icon from the car.
- Waze's streets keep their "g." at the end ("J. Tiškevičiaus ." came whenever the g was a row higher than usual): host.
- 6WB HUD: more than 700 m before a turn the distance's "km" ran into the small arrow. BMW's own layout from 700 m on,
  with the distance further left, is now used all the way: simulated.
- The web page's Live view shows the instrument cluster as we draw it: the guidance (rebuilt from the commands that
  went to the cluster, placed as on a plain 6WA) or our list (calls, track, overlay menu), and has the steering wheel's
  roller (up, push, down) for those lists; the iDrive controller on one side (its turn buttons either side of the
  cross, as before), the cluster with the roller on the other: host (the page drawn in a browser), not yet in a car.
- The web page's messages and questions (reboot, replace files, install, the menu's confirmations, the microphone's
  https) in Bootstrap dialogs instead of the browser's alert / confirm boxes: host (drawn in a browser).
- Live view: the steering wheel's PHONE too (our phone list, or answer / end the iPhone's call); a list moved from the
  page no longer closes with the HMI's own (which never saw the page's keys), only 5 s after the page's last key; the
  track list drawn as the cluster shows it, its three rows in place, the focus moving: host.
- The cluster's lists leave emoji and symbols out ("Iubi ♥" showed as "Iubi ?"); "…" stays (BMW's own texts have it):
  host.
- Streets fill the line: the word that does not fit is cut with a point ("Str. Iuliu Hatieg." in a 6WA's 18
  characters, was "Str. Iuliu"); symbols the cluster shows as "?" (Waze's " • " between two streets, » and arrows)
  are left out and the words after them kept; the AltScreen's reader writes no "?" for a glyph it does not know: host.
- Roundabouts: far away BMW's arrow with the small roundabout on top and the exit number beside it; near (from 320 m)
  our own roundabout, BMW's small one drawn large (three arcs with arrowheads), the exit number in its middle. Straight
  on near: BMW's near view's arrow alone, no longer the same picture as far away. Their lanes are BMW's lane row like everywhere else (our own row showed beside our earlier ring): host.
- The destination: a chequered flag, as Waze shows it, instead of BMW's arrow to a dot, 20 px nearer the middle; on
  the right, mirrored: host.
- The speed sign is drawn last, over everything, with a 3.5 px black outline, the alert first (under the sign's edge
  where they meet, as BMW's own signs); sharp turns' near views at 95 %: host.
- The lane row in a plain 6WA's wide area ends at x 196, where BMW's bar starts; 7 or 8 lanes made smaller to fit: host.
- While Waze computes its route again ("Rerouting", "Proceed to route" on the AltScreen) the cluster keeps the card it
  shows, as long as Waze does; it went blank at each recalculation. An empty AltScreen (the navigation ended) still
  clears it: host (the recorded drive W1: every whole "Rerouting" / "Proceed to route" picture read so, the cards
  unchanged).
- The AltScreen's card with an icon we do not know (Waze's destination flag) is no longer dropped: its distance and
  street go to the cluster without an arrow, and its picture is kept as `snapshots/alt-NN.pgm` (at most 16) to be
  added as a known icon: host.
- CarPlay over Wi-Fi: the knob turned fast no longer freezes and ends the session. While the iPhone has more than 4
  messages unanswered, turns are held and added up, then sent as one report when it has caught up (car 2026-12-19:
  sent at once, two messages a step, the iPhone fell 129 behind in 7 s, stopped reading and ended the session). The
  event connection is sent on outside the session lock: a send the iPhone did not take held that lock for ever and
  the session's end hung. A backlog of unanswered messages is logged. While the iPhone is behind, the car's position
  is held back too (4 sentences a second over the same connection), and a send it does not take is given up only
  after 20 s (3 s cut a stall a throttled iPhone would have come out of; it ended the session 30 s later: car
  2026-12-19): host.
- Volume display: Settings > Features > "Volume display: BMW / Compact / Off" in place of the checkbox "Show volume
  changes": Compact is a small CarPlay-style bar at the top of the picture (376x48, slides in and fades out, with an
  icon for music, a call or a voice prompt), by RobertStaceyCodes (PR 148); an install with the checkbox unticked
  shows Off: host (drawn on the PC), not yet in a car.
- Wireless CarPlay on a still screen: the picture no longer blinks off. The iPhone's empty message each second goes on
  to nbt_decoder as a keep-alive that keeps its last picture; the key frames asked for to keep it are gone (one
  answer over 5 s hid the picture: 6 times in 7 minutes, car 2026-12-19): host.
- Waze's speed sign is looked for only in the top half of the picture (top right on the map, elsewhere on the home
  screen), not on the whole picture: red with white digits low on the map was read as a limit (90 as 50 and 5 right
  after recalculations): host.
- The alert also while Waze pulses a new speed limit (and 4 s after), and with Waze's report cards ("Still there" /
  "Not there": a pothole, police, a hazard), found by their blue button; the amber badge as before: host.
- The alert triangle's rim as three sides meeting in mitred corners (its base showed doubled), its "!" narrowing
  downwards with a round dot; the sign's digits round (curves in 15 degree steps), the 4 without its notch, no slit in
  the 8: host.
- The speed sign's fast path (readback, reading the car's decoded surface) is on by default: off only with
  `decoder.snreadback-off` in the package folder; the old opt-in `decoder.snreadback` is ignored. It still falls back
  to key frames by itself where the surface cannot be read (owner: it works fine): host.
- Waze's speed sign on the fast path (readback): read every 500 ms, a new one confirmed after 150 ms (was
  1000 / 250 ms), each read the whole picture: host.
- The web page's Cluster tab: a demo of our scenes, exactly what is set (every turn nbt_cluster knows, exit number
  and angle, distance, street, lanes, speed limit, alert) or a colour test (the 32 colour numbers as squares, to see
  each by day and by night), not kept after a restart; and a 6WA's layout (the drawing's move and size, the speed sign's and
  the alert's place and size), kept until "Revert to defaults" (docs/CLUSTER-GUIDANCE.md): host (the page drawn in a
  browser), not yet in a car.
- **Waze's turn card off the iPhone's second screen.** With "Show Waze arrows from the CarPlay picture", nbt_carplay
  gives the iPhone CarPlay's instrument-cluster screen (1280 x 200) with the turn card alone, and reads it: the arrow
  or the roundabout with its number, the distance, the whole street with its Romanian letters, the lanes and the next
  turn, whatever the main screen shows (another app, iDrive's own pages). Apple Maps and Google Maps still come first;
  without that screen nothing is shown. The main picture is no longer read for the card. Host: a drive recorded
  through ChairPlay (2929 pictures, 530 cards reviewed, all read right; 49 streets and 54 rings drawn with the
  iPhone's font), the stream as the iPhone sends it through nbt_carplay's own code; not yet in a car.
- Waze's speed sign: read off the main picture only while Waze guides, with one key frame every 2 s (was one every
  second whenever the Waze arrows were on, guided or not): host.
- 6WA: the speed sign 4 px further right (x 150..200): BMW's arrows reaching x 141 touched it: not yet seen in the car.
- Route (the tab was "Route Simulation"): a right click on the map picks where the drive starts (again: clears it); a left click is still
  the destination: host (the page's script checked, not tried in a browser).
- Waze's speeding pulse (the new limit as a big red disc for 2 to 3 s) is read as the speed sign, so a lower limit
  counts at once: host (drawn discs 49 and 120 px high, 30 to 130).
- A roundabout's exit number in BMW's pictures (6WA): beside the far view's small roundabout, in the middle of the near
  view's ring; from Android Auto's maneuver and the iPhone's route guidance: host (drawn from BMW's files on a PC).
- A street line of several streets joined with " • " shows the first (`nav-street-segment` picks another).
- Waze's roundabouts read again: the ring half dim grey, in every frame (at times the map's grey was taken for the
  card's), and the ring with the exit's number (taken as a four-way roundabout's: 1 right, 2 straight on, 3 left);
  a slight turn no longer read as a destination flag, and "7,8 km" read (its comma under the 7): host, on 13
  pictures from a car (`test_screen_nav_pictures_host.c` reads a folder of them).
- **6WA: BMW's pictures in their whole field** (when the head unit has BMW's shapes): area 0x09 / 0x0A, 227 x 161,
  instead of a 145 x 120 box that cut the near views off. With BMW's lane row under the pictures for apps that send
  lanes, the street on the 6WA's text line (18 characters), BMW's bar from 320 m, the speed sign top right as a
  road sign (white, a red ring, black digits). BMW's lines and circles go as filled shapes (a 6WA draws no lines:
  roundabouts showed only their white parts). Areas of the cluster left on by others are switched off at each
  start of the guidance (they lay over the sign as dark strips): car (one 6WA).
- A plain turn shows BMW's turn arrow big from 320 m, as roundabouts, forks and exits show their big symbol
  (BMW's big view has no turn picture: it shows a map of the junction there): car (6WA).
- Waze's speed limit off the CarPlay picture: its narrow digits (90 read as 10 or 80 before), the 5 km/h sign,
  CarPlay at 800x480; a new limit only after two reads that agree: host (252 signs drawn from 9 fonts it has no
  pattern of: 206 right, 2 wrong, 44 not read; before 158, 56 and 38).
- **BMW's own drawing** on the 6WB cluster, its Head-Up Display and the 6WA: the arrows, symbols and lane row are
  read at start from the head unit's own navigation files and sent the way BMW's guidance sends them (nothing of
  BMW's is in the package; where the files are missing or of another build, everything draws as before). Far from
  the turn BMW's direction arrow with its small symbol; from 320 m BMW's big symbol for roundabouts, forks and
  exits, its U-turn, and its destination picture at the end (a plain turn keeps the far view); the bar counts down
  from 320 m; the HUD gets BMW's guiding step, so its street comes at 700 m: simulated. The 6WA's far view equals a
  frame recorded from BMW's navigation on an F10; a 6WA's near view was never seen (its colours are not known).
- The distance is rounded and written as BMW's guidance does, on every cluster and HUD: 10 m steps below 95 m,
  50 m steps up to 974 m, then "1.0" km; hidden until the phone gives one: simulated.
- CarPlay: off-ramps are drawn as off-ramps, and in left-hand traffic the U-turn goes to the right and roundabouts
  clockwise (from the iPhone's driving side): host.
- 6WB: the guidance appears with its first frame in place and goes off in one piece: simulated.
- Waze in the cluster and HUD: its arrow, distance and street are read off the CarPlay picture (Features > "Show
  Waze arrows from the CarPlay picture", off by default): car. Reading from the car's decoded picture instead of an
  extra key frame every second (`decoder.snreadback`, off by default): car.
- Waze's speed limit as a road sign (Features > "Phone map speed limit": Off, Cluster and HUD, Cluster only, HUD
  only): car.
- The 6WB Head-Up Display shows the guidance (Features > "Show navigation in the 6WB Head-Up Display", off by
  default): car, on an F11 and an F10.
- The 6WB cluster keeps up with its HUD: its messages go the fast way too (MOST type 0). An F10's cluster showed
  each arrow and distance 2 to 3 s after its HUD: simulated.
- 6WB lane row redrawn, on the cluster and the HUD: slim arrows, the lane to take solid, the others thin lines of the
  same arrow, larger than before: simulated.
- 6WB HUD speed sign redrawn: a white number in an orange ring instead of one orange blob, beside the arrow
  instead of under the distance, three-digit limits drawn, the alert right of the arrow: simulated; the white
  (colour 7) was reported on an F11's HUD, not seen on an F10's.
- 6WB speed sign with bolder digits. On the HUD, with the third word of `hud.on` set to 1 (off by default), the sign
  is a picture in BMW's look (red ring, white disc) instead of a one-colour shape: simulated; where the HUD shows it
  is not known yet.
- Waze's arrow and distance keep counting while the radio or a menu is on screen (before, they went 15 s after
  leaving the CarPlay page): host.
- A Waze card that hangs is dropped, a house number or "Str." / "Rd." is no longer read as a distance in feet, and an
  iPhone that is "not guiding" no longer clears Waze's guidance: host.
- The cluster looks at the guidance every 100 ms instead of 250: car (6WA).
- Features > "Prefer street names to road numbers" (off by default): host.
- 6WA and its HUDs: a larger speed limit sign, a layout with distance and street, lane arrows (off by default), the
  arrow at HUD size, messages sent the fast way: car on F11 / F15 / F34 for the parts their owners reported.

**The car's GPS for the phone** (Features > "Use the car's GPS in CarPlay / Android Auto", off by default)

- The iPhone gets the car's position, speed and heading over iAP2, wired and wireless: car (a real tunnel not yet).
- Dead reckoning from the wheel counters and the yaw rate while the GPS is lost, with a page that shows what it has
  learned (Advanced > "Dead reckoning") and a reset: host; in a car only the learning was seen.
- A drive played back to the iPhone, parked: `scripts/fake_drive.py --to LAT,LON` makes one from where the car
  stands (OSRM's public router) and the apps guide as on the road, into the cluster too: car.
- The same in the web page: Route Simulation, a map to click the destination on, Start and Stop, a speed of 0.5x to
  10x applied at once, and the position the iPhone is given shown live (Leaflet, OpenStreetMap's map, OSRM's route,
  asked by the browser): host.
- Android Auto gets the car's GPS on its sensor channel: car on an F11.

**Calls, sound and Bluetooth**

- After a CarPlay call with "Maintain Bluetooth" off, no music comes out of the car's call channel for a moment
  any more: car. The music is back about a second sooner after hanging up: host.
- Recent calls and favourites in the cluster close together with iDrive's list instead of blinking back: host.
- The Bluetooth source is asked for again when it was not back yet after a session: host.

**Parking assistant and camera**

- BACK in R brings our page back; when the gear then leaves R without the car saying "off", CarPlay's picture now
  comes back instead of staying on the hold page: host.
- No "Device connected" text flashing at R before the camera or CarPlay's picture comes, nor when CarPlay comes
  back from the park display or the side view: host (third fix: the page under the picture has no text while a
  session runs; the first two came too late in a car).
- The side view and night vision take CarPlay's picture off as they open, like the park display: host.

**Connection and start**

- Apple Maps' guidance into the cluster over wireless CarPlay: car. Its request is logged and asked again when
  nothing comes for 15 s.
- CarPlay starts sooner after the car wakes (its USB part runs while iDrive starts, no 3 s waits on a fresh
  plug-in): car, once (first picture 9.1 s after the head unit was ready).
- After a failed CarPlay run the iPhone is reset over USB and tried again, later each time, 6 runs in all, instead of
  being left alone after 3: not driven.
- Wired CarPlay when the iPhone runs at full speed (12 Mbit/s): no more lost multiplexor and NCM data, which ended
  sessions at the TLS or lockdown step: host.
- Advanced > "Charge iPhone with 500 mA (if CarPlay keeps reconnecting)", for iPhones that leave USB right after
  the 1000 mA offer: car, on one F10.
- The authentication chip's certificate is read when the iPhone asks, and a signature that BMW's iPod driver got in
  between is made again: car.
- Online Entertainment row on the older `HmiMain3D` B13322A, and with audio source F6 (MEDIA button, return from
  the parking assistant): host, needs a car.

**Menu**

- Settings are on three pages: Features, Compatibility, Advanced. Options marked `*` apply after a reboot.
- Compatibility > "Enable MINI screen" draws 1200x480 in the middle of the display.

**Logs and installer**

- Save logs also takes `wifi.log`, `iapgate.log`, the watchdog report and the newest freeze snapshots, and its ZIP
  appears under its name only when it is complete.
- The current offered to the iPhone and its power updates are in the log; times on the cluster's arrow lines.
- The logs can't fill the head unit's RAM disk any more (reported and first solved by simex31, PR 205): once half of
  its 35 MB are used they are cut to 8 MB, a normal drive writes about 1 MB an hour. When a program keeps repeating an
  error, its own log loses the middle. Persistent logs stay under 20 MB during a session too. `nbt-cluster.log` no
  longer has two lines for every drawing command (573 of 586 KB on an hour's drive).

**For people who build it**

- The Realtek Wi-Fi firmwares and FreeBSD's `rtwn` headers are downloaded and checked by SHA-256 in the build.
- `make_payload.py` makes a package without local wireless when `local/wifi/` has no firmware, instead of stopping.

### The changes one by one, newest first

- **Start-up after switching off in CarPlay (logisk, PR 113; car-tested on an F31 NBT_B13185A):** iDrive reopened our
  page as its last screen before the plugin had it and fell back to Settings > Control display. The plugin now makes
  iDrive store home as its last screen (a hook on its last-screen save, found at run time), presses MENU at the
  switch-off, and sends MENU once at the next start as the fallback. Show requests wait while the key is off (a phone
  that connects after unlocking comes to the front after START), and "Open when connected" waits for the first picture,
  so the status pages no longer flash up. The last-screen lines go to `lum.log` in the package. `build_all.py
  --install --port` for head units with SSH on another port. Other cars: the hook attaches where iDrive's save is found
  the same way; not tested on other builds.

- **Waze's turn card off the iPhone's second screen (host, not driven):** Waze gives CarPlay's route guidance nothing
  but its name. With "Show Waze arrows from the CarPlay picture" nbt_carplay declares CarPlay's instrument-cluster screen
  in /info (stream 111, 1280 x 200, 292 x 46 mm, the turn card alone: `maps:/car/instrumentcluster/instructioncard`),
  decodes it on the CPU (FFmpeg 2.8, linked into nbt_carplay), reads each changed picture against templates recorded
  off Waze's card (`cp_alt_card.h`, `cp_alt_tpl.h` from `scripts/alt_card_templates.py`; unseen letters from Inter
  4.1, SIL OFL) and writes it into nav.state once it stood 300 ms (`cp_alt.c`, `cp_alt_pub.h`), never over the
  iPhone's own route guidance. Recorded through ChairPlay (local, not committed): 2929 pictures, 530 cards reviewed,
  all read right, 0.7 ms a picture on a PC, 62 % of the pictures not read again; 49 streets and 54 rings drawn with
  the iPhone's font. The main picture is read for the speed sign alone, while Waze guides, a key frame each 2 s.
- **A roundabout's exit number in BMW's pictures (host, 6WA):** nav.state gets `exitno=` (the AltScreen card's ring;
  Android Auto's maneuver exit_number and its older turn event's turn_number; the iPhone's exits 1..19); a 6WA with BMW's shapes draws it in white
  stroke digits (the speed sign's) right of the far view's small roundabout symbol, and centred in the near view's ring
  (`gv::exitNumberAt`), on roundabouts only. The 6WB is not done.
- **CarPlay tries again after a failed run, with a USB reset (not driven):** after a run that failed, the next
  nbt_carplay found the iPhone still in its CarPlay configuration; its multiplexor answered but lockdown did not (`tcp:
  port 62078 did not answer`, all 4 second runs of 2026-12-17), and after 3 short runs in about 50 s native_service left
  the iPhone alone until it was unplugged. Now each run that ends within 60 s is followed by a USB reset of the iPhone
  (`oneplus_native --reset`, as for Android phones since 2026-11-12: it comes back fresh, and the car tries high speed
  again) and a wait of 2, 4, 8, 16, then 30 s. The 6th early end in a row still leaves it alone until it is unplugged
  (about 3 minutes in all); unplugging gives all tries again. native.log: `[native] nbt_carplay ended early (1 of 6):
  USB reset of the iPhone (bus B device D), again in 2 s`, the reset's own output in `reset.log`
  (`nbt_native_service.c`).
- **The multiplexor's TCP takes only the next bytes (host-tested, not driven):** `tcp_poll()` took every payload
  whatever its sequence number, so a piece lost on the USB link (see the entry below) or a repeated one went into the
  lockdown / TLS stream unnoticed and the handshake only timed out. Now only what follows what came so far is taken; a
  repeat (or the part of a segment that was had already) is dropped, a segment after a gap too, and the last
  acknowledgement goes out again. The log says so, 3 times each per connection: `tcp 62078: N bytes that start M bytes
  after the next one expected (lost on the way): dropped`, `tcp 62078: N bytes that had come already: dropped`
  (`cp_lockdown.c`, `tcp_new_part` in `cp_lockdown.h`, `test_tcpseq_host.c`).
- **Wired CarPlay on a full-speed USB link (host-tested, not driven):** in 7 captures of 2026-12-17 every session that got as
  far as "mux: version 2" ended with `tls: handshake: -0x6800 SSL - The operation timed out` or `lockdown: answer of N
  bytes not read`. In all of them the iPhone had failed to start at high speed (`EHCI - Error on Control Transfer`,
  `Get device descriptor failed 5`) and ran on the full-speed companion controller (slog `bus 1 ... speed 0`, 64-byte
  packets). There io-usb lost the start of the iPhone's next transfer after a short one (`udi__async_cbf: invalid urb
  ... (path 1, ...)`: 327 of 328 such lines on that bus; TLS timed out 8 s and lockdown 10 s after an ep 133 line, their
  waits; each `ncm: N bytes outside a block skipped` came in the same second as an ep 136 one). Most likely a read of
  16384 / 18432 bytes is several OHCI transfer descriptors and those after a short packet take the next data. On a
  full-speed link a read now asks for 4096 bytes at most (one descriptor); the multiplexor and NCM put their frames
  together as before. The log says `usb: interface N is on a full-speed link ...`, and a transfer that does not end
  complete is logged (`usb: pipe 85: a transfer ended with status ...`, 5 times per pipe). High speed is unchanged. Why
  the iPhone does not get high speed there is not known (`cp_usb.c`, `cp_usb.h`, `test_usb_host.c`).
- **Route Simulation in the web page (host):** a tab of `nbt_remote` with an OpenStreetMap map (Leaflet 1.9.4): click
  the destination, the browser asks OSRM for the route and makes the drive as `scripts/fake_drive.py` does (the same
  points: compared on one route), from the simulated position while a drive is there, else the car's. Start sends it in
  parts over the page's WebSocket, Stop removes it. Its speed slider (0.5x to 10x) sets `nbt-aa-location-replay-factor`,
  which nbt_carplay's player now reads live: the drive and its speeds go that many times faster from then on. Its
  status file (`nbt-aa-location-replay-status`, RAM, once a second) puts the iPhone's position on the map
  ([docs/REMOTE.md](docs/REMOTE.md)).
- **Waze's roundabouts (host, 13 car pictures):** Waze draws the ring half dim grey (15 % of the white), so the
  reader saw no hole and a straight arrow. The ring is now looked for in a box twice the icon's size bigger each way
  (to the distance at most), against the colour most common there (the region's was at times the map's grey), at 30 %
  and then 10 % of the contrast, for the ring alone (at 10 % a plain arrow's soft edges made specks that counted as a
  flag's holes). A digit in the ring is the exit's number. A point or comma tucked under the digit before it is read.
  `test_screen_nav_pictures_host.c` reads a folder of the reader's snapshots with the expected readings (the owner's
  pictures stay out of git).
- **6WA: BMW's pictures in their whole field (car, one 6WA):** BMW's 6WA pictures and lane row fill x -1..225,
  y 0..160 (`--boxes` on the car), the area 0x09 / 0x0A, not the 0x05 / 0x06 box. With BMW's shapes a plain 6WA now
  draws there: BMW's lane row below the cluster's band (y 128..160), the speed sign at x 146..198 (64 sides, ring 19 %
  of its radius, palette 0x04 white, 0x0B red, 0x0A black), the alert under it, BMW's bar 0x16 from 320 m, the street
  in the text line 0x02. A 6WA draws filled polygons only: BMW's lines go as one band a segment, its circles as
  polygons. At each start the areas 0x05..0x30 not used are switched off (two strips left on by others lay over the
  sign). A plain turn's big symbol is BMW's far view turn arrow made as big as the big view's straight arrow (its 19
  programs have no turn). Test options of nbt_cluster for such work: `--fill`, `--palette`, `--boxes`, `--gvprog`,
  `--hide` and others ([docs/CLUSTER-GUIDANCE.md](docs/CLUSTER-GUIDANCE.md)). Files: `nbt_cluster.cpp`, `gv_shapes.hpp`.
- **A drive played back, parked (car: the iPhone takes our position):** while `/fs/ram3/nbt-aa-location-replay` is
  there, nbt_carplay sends the iPhone its points instead of the car's position, in real time, GGA and RMC only; it
  stops when the car moves. `scripts/fake_drive.py --to LAT,LON` makes one from where the car stands with OSRM's public
  router (it is sent the start and the destination), at OSRM's speeds slowed before bends, and puts it on the car;
  `--stop` ends it ([docs/CARPLAY.md](docs/CARPLAY.md)).
- **Apple Maps' guidance over wireless CarPlay (car):** it came, after a session where the iPhone sent none. Each
  StartRouteGuidanceUpdate is now logged per link, the first three route guidance messages too (with their state; one
  that is not guiding was not logged at all), and with none 15 s after the request it is stopped and asked again, up to
  3 times (`cp_iap2.c`).
- **The speed sign read off Waze's CarPlay picture (host):** Waze's narrow digits did not look like the patterns (Roboto and
  drawn ones): a 9 was read as 8, a narrow box as 1 (90 as 10). Now each digit is set against the screen-nav reader's
  eight fonts by shape (tight box, 1 in a wider one), inside the sign's inner white disc only; one digit for the 5 km/h
  sign; CarPlay at 800 x 480 has square pixels (it was taken as Android Auto's wide ones); a new limit counts once two
  reads agree, also while none is shown (`nbt_sli.h`, `test_sli_host.c`).
- **The web server over the car's Wi-Fi (not driven):** with "Enable web server" ticked, a phone on the wireless CarPlay network
  opens `http://192.168.105.1:8000/`, also the one CarPlay runs on. With its login, as over the cable
  ([docs/REMOTE.md](docs/REMOTE.md)).
- **The head unit's own Wi-Fi can be switched off and on again (cause found and shown on a car):** after off and on the network
  was "started" but not on the air until the head unit restarted. BMW's driver writes `uap0`'s all-zero address into the
  module at the next `ifconfig ... up` once anybody has asked the module for its address, as nbt_wifi did since the day
  before. It is not asked any more, and every start gives the module an address again: one made of the car's Bluetooth address,
  so each car's network has its own (`aa:bb:cc:dd:ee:ff` was every car's).
- **CarPlay knows the car by an address of its own (not driven):** the ID was the access point's address. The head unit's own
  Wi-Fi module gives all zeros or `aa:bb:cc:dd:ee:ff` there, the same on every car and not even always the same on one; with
  another one the iPhone takes the car for a new one and the first connection failed. Now it is made of the car's Bluetooth address, each car's own,
  and stays, over Wi-Fi and over the cable. The iPhone pairs once more after this update, by itself.
- **"Press OPTION for Settings" is there again while wireless waits for the iPhone (host-tested):** it was hidden for the whole
  session; now from the first picture on.
- **"Wireless CarPlay / Android Auto" works at once (not driven):** the switch no longer needs a reboot, as the one for the
  head unit's own Wi-Fi. Unticked, a running wireless session ends and BMW's iPod driver gets the iPhone's Bluetooth channel
  back.
- **Wi-Fi: three small repairs (host-tested, not driven):** a command to the head unit's own module is stopped after 10 s
  whatever it does; a beacon that did not get into a USB stick's chip is tried again after 200 ms (before: only at its
  next change, so the reset after 5 failures could never come); the log of the run before stays (`wifi.log.1`, also in
  Save logs).
- **iDrive in the browser (Advanced > Enable web server, off by default):** a web server on the car (`nbt_remote`) that shows
  iDrive's screen and takes the controller's keys, turns and tilts from the page, long presses included. The pictures come
  from the GPU without stopping iDrive's screen (car 2026-12-16: 30 to 60 ms each). While nobody is connected it only waits: no
  CPU, nothing of the car open; unticked it does not run at all. Login, port and the rest in `remote.conf`. Further pages:
  Statistics (CPU, memory, partitions, every program, each second), Terminal (a real one, xterm.js), Files (the head unit's
  folders, uploads and downloads), Settings (the plugin's menu, drawn out of iDrive's own XML), Updates (a new version out of the
  Windows installer, as that does it, with a choice of the slot).
  [docs/REMOTE.md](docs/REMOTE.md).
- **Any controller's keys over CarPlay / Android Auto:** MENU, BACK, the push and the tilts count from every device that has
  turned a knob, and always from the car's own controller. Until now only the first one counted: with the web page's knob
  turned first, the car's controller could not leave CarPlay until the next boot. Host-tested.
- **The car is called the same everywhere (not driven):** its Wi-Fi and its CarPlay name are now its Bluetooth's, `BMW ` and
  the last 5 characters of the VIN, e.g. `BMW 56985`, instead of `BMW-NBT-` and the last 7, and `BMW NBT`. The iPhone gets the new name over Bluetooth by itself; an Android
  phone that was joined by hand has to be joined again.
- **The pairing keys before the first iPhone (timed on the car; the start from the plugin is not driven yet):** CarPlay by
  cable needs two keys of the car's own. They were made with the first iPhone already connected, about a minute in which
  some iPhones dropped off USB before "Trust". Now `nbt_keygen` makes them in the background as iDrive starts, when they
  are missing: 11 s instead of 59 for both. An iPhone plugged in sooner waits until they are there. Cars that are paired
  keep their keys. The idea of making them ahead is simex31's (PR #19).
- **BMW's own guidance drawing (host-tested and simulated, not driven):** the plug-in drew its own arrows. It now
  reads BMW's from the head unit (`/fs/sda0/opt/nav`: the vector models and the style archive of BMW's guidance
  viewer) and sends them as BMW's controller does: view 2201 on the 6WB, 3201 on its HUD, 1201 on a 6WA, and from
  BMW's main point (320 m in town) its big symbol 2401 / 3401 / 1401 for roundabouts (with their other exits),
  forks and off-ramps, its U-turn 2204 and, for 7 s at a destination, its picture 2206. A plain turn keeps the far
  view: BMW shows a map cut-out of the junction there, which a phone cannot give. Phases by distance (prepare 700 m,
  main 320 m, now 60 m, a destination 25 m) are the most common cells of BMW's table, since a phone names no road
  class. HUD: guiding step 1 / 2 / 3 by phase (C07), no street in step 1, distance and unit sent again when the
  step changes (the HUD keeps a field for each layout). Bar: 255 x distance / 320 from the main point on. Nothing
  is used unless every file reads whole and has the expected counts; the log then has `[gv] ...: BMW's shapes`,
  else the reason. Files: `gv_shapes.hpp`, `nbt_cluster.cpp`. Not known: a 6WA's colours in the near view, the HUD
  on a 6WA car, the exact main distance per road.
- **Distance as BMW writes it (host-tested and simulated, not driven):** from the phone's metres, by the table of
  BMW's guidance (`cluster_text.hpp`, `bmwDistance`): 10 m steps below 95 m, 50 m to 974 m, "1.0" to "9.9" km,
  then whole km; miles and feet or yards likewise once the phone has shown which it uses. A phone that gives miles
  only keeps its own text. No distance yet: the field is hidden, as BMW hides it.
- **CarPlay manoeuvres (host-tested, not driven):** the iPhone's off-ramps (8, 22, 23) went out as motorway
  changes; they are off-ramps now. With the iPhone's driving side (5202's parameter 8) a U-turn goes to the right
  and a roundabout clockwise in left-hand traffic; right-hand traffic is as before. A manoeuvre no longer inherits
  the angle of the one that had its slot before (`cp_iap2.c`).
- **The head unit's own Wi-Fi module is off by default (host-tested, not driven):** it works where the car has its
  Wi-Fi antenna (one car: a phone on the dashboard at -43 dBm) and not without it (one car: -80 to -87 dBm with the
  phone at the head unit; another: no phone ever joined). So it is now an option: Settings > Features > "Wireless:
  use the head unit's own Wi-Fi", unticked by default, file `wifi-onboard.on`. **If you used it before, tick it once
  after this update.** `wifi-onboard.off` from the day it was on by default does nothing any more ("Reset values"
  removes it). Without the antenna a USB Wi-Fi stick is the way ([docs](docs/WIRELESS-LOCAL-WIFI.md)).
- **The connection page for a moment at R, third fix (host-tested, not driven):** a car log showed why the second
  fix could not work. iDrive opened the park display at 337.960 while the car still said N (R came 0.37 s later),
  our picture went at 337.972 and the page's text was taken off at 337.971; iDrive draws about 10 frames a second, so
  the page under the picture still had its text. No event comes early enough, so the text is now off as long as a
  session runs, from the page's first frame on; the stage line before the first picture stays, and without a session
  the page is as before (`pdc_state.hpp`, `holdLinesOff`). What can still show for that moment is iDrive's own empty
  frame of the page: our picture has to go a quarter of a second before the camera's starts (`docs/DECODER.md`).
- **Side view and night vision over CarPlay / Android Auto (host-tested, not driven):** in a car the side view
  opened over CarPlay and our picture stayed for 0.6 s (the park display took it off within 20 ms, the other two
  camera displays waited for the page-left check and the decoder's 400 ms); the cameras' picture cut out. All three
  now take the picture off as they open (`pdc_state.hpp`, `cameraDisplayOpening`).
- **"Device connected" when CarPlay comes back from a camera (host-tested, not driven):** the first fix looked at
  the hold page's lines after iDrive's own call, when our page had already lost the focus, so at the park display
  they stayed and showed for a moment at every return (car log). While a session runs they are now off whenever our
  page is not in front, for its first second back, at R and while a camera display is up; without a session the
  page is as before. A frame or two of the empty page may still show before the picture.
- **Music back sooner after a call (CarPlay, "Maintain Bluetooth" off; host-tested, not driven):** of the 5.1 s
  between hanging up and the music in a car log, 3 s are the iPhone's (it keeps the call stream open) and 0.85 s the
  car's audio manager; two waits of ours of 500 ms each are gone: a stream's close no longer waits for its receive
  timeout (now 50 ms), and nbt_carplay says "none" in its want file so nbt_knob lets go of the call at once (an
  empty or missing file still holds it 500 ms, the guard against a half-written file).
- **Save logs: no cut-off ZIP.** The installer wrote the ZIP under its final name while it was still reading the
  last files from the car; copied in that moment it had no directory. It is written as `.part` and renamed.
- **Log: the cluster's own messages, 20 lines per kind.** The 300 lines for all kinds were used up by the clock 219 s
  after a start, so a notice at a later first reverse was not in the log.
- **Wireless CarPlay music rounded right (host-tested, not in a car):** FAAD2's fixed-point 16-bit output rounds
  every negative sample 1 LSB too low (an arithmetic shift where it means to round). The decoder now gives 32 bits
  and `cp_codec.c` rounds them to 16 itself. Against the floating-point build, on 86 test files (two encoders,
  128-256 kbit/s, 44.1 / 48 kHz): before -90.4 .. -91.3 dBFS, up to 2 LSB, a DC of -0.4 LSB and odd harmonics at
  -104 dBFS; after -100 dBFS or lower, at most 1 LSB, no DC, the harmonics gone (81 files; the 5 others differ
  between all decoders). Same CPU on the PC. Test: `test_codec_host.c`.
- **Wireless switches in the menu (host-tested, not in a car):** three rows in Settings > Features after the car's
  GPS. Wireless on / off (on by default, after a reboot, file `wifi.off`), the head unit's own Wi-Fi (off,
  `wifi-onboard.on`; until the change at the top of this list it was on, with `wifi-onboard.off` as its switch),
  Android Auto instead of CarPlay (off, `wifi-aa`); the last two are greyed out while wireless is
  off. Switching either of the first two off also removes `wifi.ap`, so a wired iPhone is no longer offered the
  network. A wired phone needs no switch: the cable always comes first. Without the files nothing changes.
- **6WB lane row redrawn (simulated, not driven):** slim arrows on one baseline, the lane to take a solid arrow, the
  others thin lines of the same arrow. Before, a lane to take was filled and the others hollow, which needs a thick
  shaft at this size: all of them looked fat and alike. The row is larger on both displays, and the HUD's is drawn for
  its own strip instead of being shrunk to 72 % x 80 %. Up to 6 lanes at full size, 7 to 9 smaller. The two colours
  are constants (`kLaneTake`, `kLaneOther`), for a dimmer colour for the other lanes once a car has shown which
  palette entry is one. The 6WA and its HUDs are unchanged, byte for byte.
- **6WB HUD speed sign redrawn (simulated, not driven):** the default sign (`hud.on` third word 0) was one orange
  shape whose digits ran together, touching the distance and the alert under it. Now the ring is orange (colour
  4) and the number white (colour 7: white by day and night on an F11's HUD, not seen on an F10's), the number in
  3 px lines so that 100 to 160 fit too, the sign left of the arrow under the distance and the alert right of the
  arrow. As the HUD shows them (fills 3 px wider, 1 px taller), every gap and hollow is at least 3 px and nothing
  comes within 5 px of the distance, the bar, the arrow's box or the lane row, for every limit 5 to 160 with and
  without the alert. `kHudSignDigits = kHudArrow` puts it back to one colour. The 6WA, its HUDs and the 6WB
  cluster's messages are unchanged, byte for byte.
- **6WB speed sign (simulated, not driven):** bolder, taller digits in the cluster's sign (18 px instead of 15, with
  3.4 px strokes): the bright disc washed the old ones out to thin grey lines. On the HUD, with the third word of
  `hud.on` set to 1 (`0101 02 1 both`, off by default), the HUD gets a picture of its own size (286 x 42, or what it
  answers) with the sign in BMW's look, the road shield and the alert, and no one-colour shape; before, that word sent
  it the cluster's 305 x 44 picture, which it cannot show. Where the HUD puts the picture is not known yet.
- **Music in the car's call channel after a CarPlay call (host-tested, not heard in a car):** with "Maintain
  Bluetooth" off, a call's sound reaches the car's call channel from the iPhone's telephony stream. After the far end
  hung up, the iPhone kept that stream open for some 3 s and started the music in it, which came out of the call
  channel at 8 kHz for a moment. Now, once the last call is reported ended, nothing from that stream is played; the
  music starts on its own stream as before. A call that is held or waiting, a new call and a stream without any call
  state are heard as before (`cp_callplan.c`, `test_callplan_host.c`).
- **"Device connected" flashing when reverse is engaged (host-tested, not driven):** at R our picture is hidden for
  a second (it has to be: the camera's stream needs the quiet, or the head unit can reset), and the page under it
  showed its "Device connected" lines until the camera or the picture came. While a session runs, that page now shows
  no text at R or while the park display is open (`pdc_state.hpp`).
- **A notice in the cluster at the first reverse after a start: not found yet, log only.** Nothing in the logs so far
  names the notice or its sender. nbt_knob now writes the cluster's own messages (MOST E0/00, when they change, at
  most 300 a start) to `knob.log` as `[Kombi]` lines, and the plug-in logs how long its page stays visible. One Save
  logs within 3 minutes of a first reverse will show it.
- **Log: why the cluster hid the guidance.** `[cluster] hide` now says the cause (how old nav.state is, status 0 from
  the screen reader or from the phone, no nav.state, no session). With `decoder.screennavrec` the picture recorder
  keeps a picture at each new arrow type and when a card is lost, instead of filling its 16 places with every 10 m.
- **Waze arrows while another iDrive page is on screen (host-tested, not driven):** Waze's arrow and distance keep
  counting in the cluster and HUD while the radio or a menu is on screen (before, they went about 15 s after leaving
  the CarPlay page). Only then, one key frame a second goes to the reader alone, marked in the decoder's stream: the
  car's hardware decoder and the window never get it. It costs about 8-9 % of one CPU near a turn (a third of that
  further out or with no route), only while the page is hidden with "Show Waze arrows" on; not under the reverse
  camera or the parking assistant, not with `decoder.snreadback`, not while Apple or Google Maps guide.
- **Wireless CarPlay, a still screen:** the picture is asked for again sooner, so one late answer no longer hides CarPlay
  for a moment ("Device connected").
- **Wireless CarPlay, music with short drops:** a sound packet lost on the Wi-Fi is asked for again (AirPlay's own request);
  one that does not come is covered instead of skipped, so the music no longer jumps 23 ms each time and its buffer does not
  run empty after a while.
- **Wireless CarPlay without board, the first connection:** the start request (`CarPlayStartSession`) now waits until the
  iPhone is on our Wi-Fi. Sent before that, the iPhone joined the Wi-Fi but never opened CarPlay, and only the next session
  worked, about a minute later ("iPhone joining the Wi-Fi").
- **Wireless CarPlay without board, at the edge of the range:** a session no longer ends because the picture stops for 10 s
  while the iPhone is still heard (15 s then). When it does end, the iPhone's connections are reset, so it does not go on
  with the old session and ignore the next one.
- **Wireless CarPlay over the head unit's own Wi-Fi module, no stick:** with no phone, board or stick on USB, the
  module makes the access point (`nbt_wifi --onboard`, BMW's `uaputl`); everything after it is as with the stick. Works in
  the car. On with `wifi-onboard.on` ([docs](docs/WIRELESS-LOCAL-WIFI.md); at first on by default). The commands that bring the module's access
  point up are from Nunovaz9117.
- **The car's own Wi-Fi name (local wireless mode):** `BMW-NBT-` and the last 7 characters of the VIN instead of
  `NBT-CarPlay`, so two cars next to each other no longer have the same network. The iPhone gets the new name over
  Bluetooth by itself. `ssid` in `wifi.conf` still sets another one. Host-tested.
- **Wireless CarPlay music uses less CPU:** its AAC decoder (FAAD2) is built in fixed point instead of floating point,
  which this head unit's Atom does slowly. The audio thread went from about 14 % to about 8 % of one CPU core while
  music plays (car-measured, 2026-12-17); the sound is the same. Wired CarPlay sends uncompressed audio and is not affected.
- **Automatic Realtek Wi-Fi firmware download in the build (`scripts/local_setup.py`, build-tested):** `build_all.py`
  and `make_payload.py` now download and SHA-256-verify both `rtl8821aufw.bin` (from pinned FreeBSD `rtwn`, decoded
  from `.fw.uu`) and `rtw8822b_fw.bin` (from pinned `linux-firmware`), plus their licence texts, into `local/wifi/`
  automatically so they no longer need to be placed in `local/wifi/` or `local.7z` by hand.
- **Waze turn-card / speed-limit reader from the car's decoded surface (opt-in `decoder.snreadback`, car-tested 2026-12-16):**
  on the default hardware-decoder path (`nbt_decoder --hw`), creating `/var/opt/hmi/data/rw/NbtAndroidAutoRT/decoder.snreadback`
  lets the screen-nav reader thread read straight from the car's decoded NVVA surface at `sn_gap_ms()` cadence (250 ms
  confirming, 350 ms under 1 km, 500 ms with no card, 1000 ms otherwise; without it the rate stays as it was) instead of asking the iPhone for a key frame every second
  (`nbt_carplay`) and CPU-decoding it with FFmpeg. Turn-card-only samples copy only the top half of the luma fields
  via `nvvaMemfetch2D` (~300 KB, ~21 ms on car); speed-limit samples (`decoder.speedlimit`) run every 2.0 s (or
  immediately when confirming a new sign) via `NVVAVideoSurfaceGetBits` mode 0 (NV12, ~58 ms) + cached host
  de-interleave; an 8x8-px signature skips redundant `sn_read()` work when the card is unchanged. The GPU channel
  mutex (`g_nv_lock`) is gated strictly on active readback (zero overhead when off). Automatic fallback to the
  key-frame path (`/fs/ram3/nbt-aa-native/decoder.snreadfail`) if unavailable or failing; default off until fully
  car-validated. Host-tested (`src/android_auto/decoder/test_sn_readback_host.c`, `test_sn_gap_host.c`);
  [docs/DECODER.md](docs/DECODER.md).
- **Local wireless CarPlay recovery (car-tested 2026-12-16):**
  - `nbt_wifi` (`wifi_usb.c`, `wifi_health.h`, `nbt_wifi.c`): mark the stick wedged if a bulk-out abort times out instead
    of leaving `p->pending = 1` dropping outgoing frames; reset on initial beacon failure or 5 consecutive beacon
    failures (`rtwn_r21au_beacon` error 260); exit cleanly after unplug/wedge/leaked URBs so QNX `io-usb` releases all
    handles and `native_service` spawns a fresh process.
  - `nbt_carplay` (`cp_mdns.c`, `cp_wifi.c`, `cp_iap2.c`): actually re-announce `_airplay._tcp` over mDNS when the
    iPhone joins Wi-Fi or receives a DHCP lease; on Bluetooth iAP2, re-send `CarPlayStartSession` 3 s after a post-start
    DHCP lease (and every 10 s up to 3 retries), timing out cleanly at 45 s instead of hanging indefinitely in
    `"Wireless: iPhone joining the Wi-Fi"`.
  - `nbt_carplay` + `nbt_knob` (`cp_bt.c`, `nbt_carplay.c`, `bt_start.hpp`, `nbt_knob.cpp`): if `/dev/IAP1` returns
    `EBUSY` (held by BMW's `io-fs-media` when Bluetooth connected before `nbt_iapgate` started, e.g. replugging the
    stick after Bluetooth reconnected or plugging the stick in after boot), write `"busy"` to `/fs/ram3/nbt-cp-bt-wait`
    so `nbt_knob` cycles Bluetooth audio (`BTDDisconnectAs` / `BTDConnectAs` profile 3) and `nbt_iapgate` blocks
    `io-fs-media` on reconnect.
  - `nbt_knob` (`bt_start.hpp`, `nbt_knob.cpp`): `Open when connected` and `Resume playback` now wait until
    `/fs/ram3/nbt-aa-step` reports `"ready"` (first picture arrived) instead of firing as soon as `state=running`
    appears while wireless CarPlay is still waiting for a phone.
- **Local wireless with the Archer T3U (the fix is not car-tested yet):** in the car the stick's chip switched itself
  off at the end of every start, and the access point was reported up all the same. Cause: QNX has no
  `__LITTLE_ENDIAN`, so rtw88's bit fields took the big-endian order on the head unit (never on a PC); the conditions
  in its PHY tables became register writes and one reached the chip's power register (fixed in dcd766a7; reproduced on
  a PC with the head unit's layout: the car's `mailbox ea, MCU c078, functions 501f`). On top of that: a start whose
  firmware takes no commands is no longer reported as an access point but started again; an rtw88 stick is started
  5 s after it appears, after BMW's media launcher has reset it (it resets a new USB device 2 to 3 s after it
  appears; at the head unit's start, where the stick has been there for long, the access point no longer waits these
  5 s: host-tested only); wifi.log names what rtw88 read from the chip and the USB stack's notices for the stick.
- **Parking assistant over CarPlay (not car-tested):** when BACK in R brought our page back and the gear then left R
  without the car sending "off", CarPlay's picture now comes back (it stayed on the hold page until our page was
  opened again).
- **6WB cluster in step with the HUD (not car-tested):** the 6WB cluster's navigation now goes on MOST transmission
  type 0 like the HUD's and the 6WA's. On type 4 its answers come in batches seconds apart, and an F10's cluster showed
  each arrow and distance later than its HUD.
- **Save logs takes `wifi.log` and `iapgate.log` (the local wireless logs in RAM).**
- **make_payload with a GitHub build (host-tested):** a build's output with `nbt_wifi` on a clone without
  `local\wifi\` gives a package without local wireless instead of stopping; a firmware that is there but wrong still
  stops it.
- **Bluetooth after wireless CarPlay (PR #86, car-tested 2026-12-16 with local wireless, the bridge board not):** with
  "Maintain Bluetooth" off, the 00 that iDrive sends back for the iPhone during a session is no longer kept as the
  driver's own choice, so the iPhone is connected again after the session. A selection counts as the plug-in's own only
  while `bt-audio-restore` names that phone, so an untick in iDrive right after a start stays the driver's. While local
  wireless CarPlay waits for the iPhone, its selection is given back at once instead of after a minute; the bridge board
  and the cable keep the minute.
- **The car's GPS in CarPlay, review fixes (PR #87, host-tested):** a refused identification drops the position only
  when the iPhone refuses the position itself; an unknown heading or speed is left empty in the RMC, and 359.995 and up
  goes out as 0.00; dead reckoning's positions are marked as estimated (GGA quality 6, RMC mode E; whether iOS uses them
  is not known yet); a wheel calibration more than 2 % off is saved after 10 stretches instead of 20; the test switch
  `/fs/ram3/nbt-aa-location-nogps` ignores the car's GPS for 5 minutes, to try dead reckoning without a tunnel.
- **Waze reader (PR #88, host-tested):** a card whose distance does not count down while the car drives on is dropped
  (Waze hung on the iPhone and the cluster showed 480 m for 5 minutes); a street number with "Str." or "Rd." is no longer
  read as feet; iOS's "not guiding" updates no longer clear the guidance the reader wrote.
- **Online Entertainment row on the older HmiMain3D B13322A (PR #91, host-tested on both binaries, needs a car):** the
  plug-in finds its page through `CHmiDescription`, and the remote application ids' offset and the park display's
  macro ids (10-12, or 12-14 on B13322A) are read from `HmiMain3D` itself (`oe_probe.hpp`), with the old values as the
  fallback.
- **The car's GPS in CarPlay (car-tested 2026-12-15, cable and wireless; a real tunnel not yet):** Features > "Use the car's GPS in CarPlay / Android Auto" (was "... for
  Android Auto", the same flag `car-gps-on`, still off by default, after a reboot) now also offers the iPhone the car's
  position over iAP2, wired and wireless (on one link of a session only, as iOS binds it to the first that offers it,
  DiPlay PR #157): GGA and RMC once a second, the car's speed (`$PASCD`), and, where the car's
  MOST bus has wheel counters and a yaw rate, `$PAGCD` and dead reckoning while the GPS is lost. Whatever the car does not
  give is left out; `/fs/ram3/nbt-aa-location-status` says what was found. Advanced > Dead reckoning shows the learning, its
  dates and how far off it is, and resets it. Off: CarPlay's bytes as before. Android Auto's
  part is unchanged. Host-tested (`src/carplay/test_location_host.c`, `src/carplay/test_iap2_location_host.c`,
  `src/idrive/test_vehicle_feed_host.cpp`, `src/android_auto/knob/test_motion_feed_host.cpp`);
  [docs/CARPLAY.md](docs/CARPLAY.md#the-cars-gps).
- **Wireless CarPlay with a USB Wi-Fi stick, no board (car-tested 2026-12-15):** with a TP-Link Archer T2U AC600
  (USB ID 2357:011e, RTL8821AU; the only stick supported so far, others need their driver ported) on the NBT's USB
  port, `nbt_wifi` makes the access point (5 GHz, channel 36, WPA2) and the iPhone, paired with the car's own
  Bluetooth, gets CarPlay over it: `nbt_carplay --wireless-local` runs iAP2 over the car's Bluetooth (`/dev/IAP1`),
  mDNS and the connect request itself. **Needs the head unit coded `BTAS_IAP` = `aktiv`** (iAP over Bluetooth; not
  coded: iDrive shows no cover art for an iPhone's music over Bluetooth), then the iPhone's Bluetooth connection
  redone from iDrive; `scripts/nbt_read_coding.py` reads the coding over ENET. The stick works when plugged in at boot
  or later; unplugging it ends the session, the bridge board and a phone on the cable come first (these mode changes
  are not car-tested yet). Settings in `wifi.conf` (`wifi.conf.default`), off with `wifi.off`. The firmware
  (Realtek's, not in the repository) comes from `local\wifi\` into the package. Host-tested
  (`src/wifi/test_wifi_host.c`, `src/carplay/test_mdns_host.c`, `src/carplay/test_wifi_link_host.c`);
  [docs/WIRELESS-LOCAL-WIFI.md](docs/WIRELESS-LOCAL-WIFI.md).
- **Local wireless: CarPlay back when the iPhone returns after going out of range (car-tested 2026-12-15).** Before,
  the car connected the iPhone once after the session, while it was still away, and the screen stayed at "Wireless:
  waiting for the iPhone over Bluetooth". Now nbt_knob asks the car to connect it while nbt_carplay waits (15 s after a
  session, then every 15 s). The connect asks for the right thing: BTDConnectAs takes one profile value (3 audio, as
  iDrive's own reconnect sends; 1 telephone; 2 telephone 2), not the selection's bits, so audio only (selection 02)
  had connected the iPhone as "telephone 2" without audio and the car opened no iAP for it. A connected telephone no
  longer stops the audio request while nbt_carplay waits, and when the telephone comes back first the audio is asked
  for 5 s later. When the audio comes back first and the iPhone does not start CarPlay, its telephone is connected
  30 s later (not car-tested). Car 2026-12-15: back about 5 s after the iPhone returned.
- **Audio source F6 — Online Entertainment row, MEDIA button and PDC return:** F6 is BMW's Online Entertainment 2
  (`OE_2`), which `HmiMain3D` already classifies as an Online Entertainment multimedia source (`cmdId 4`), only omitting
  it from `CHmiBestStateService` on the front head unit (zone 1 registers only `OE_1` / F3). The plugin now keeps the
  Online Entertainment row takeover and PDC return hook active when `Audio source: F6` is selected, dynamically decodes
  `OE_2` from `HmiMain3D` (`src/idrive/oe_audio_probe.hpp`), and registers it with `CHmiBestStateService` via
  `CBestStateProviderAbstract::registerForAudioSource` (slot 9), so leaving PDC, pressing `MEDIA`, and the Multimedia
  checkmark behave identically to F3 without switching MOST to F3. Host-tested (`src/idrive/test_oe_audio_probe_host.cpp`
  against both newer `HmiMain3D` and `HmiMain3D_B13322A`); needs car verification.
- **Log:** the iPhone's power update (`ae01`) is logged when it changes, for the sessions where the iPhone leaves USB
  right after authentication (JayJay #157). No change in behaviour.
- **Coming back to the phone's picture after more than 5 s** (from a menu, the radio, the camera): the picture is there
  at once. Before, iDrive's page underneath showed for up to a second until the phone's next picture came, and a
  return after a little under 5 s could show the picture, take it away and show it again. nbt_decoder counted the time
  the page was away as "the phone sends no picture" (`nbt_picture_stale.h`). Seen 29 times in the logs of 11 cars.
  Host-tested (`src/android_auto/decoder/test_picture_stale_host.c`, with two timelines from a car's log); not driven yet.
- **6WA: a larger, clearer speed limit sign, and quicker.** Radius 26 on the 6WA (11 before), 16 on its HUD, 18 on the
  colour HUD; the cluster program looks for a new turn or limit every 100 ms (250 before) and sends to the 6WA with
  tx 0, as to the HUD. [docs/CLUSTER-GUIDANCE.md](docs/CLUSTER-GUIDANCE.md).
- **Distance bar in the 6WB is a countdown now:** it appears full 300 m before the maneuver and is empty at it. Further
  out there is no bar, only the number. Before, it ran over the last kilometre: a fifth full at 200 m and all but empty
  for the whole approach, which told the driver nothing. Host-tested (`test_cluster_arrows_host.cpp`); not driven yet.
- **Cluster and HUD arrows redrawn (6WB, 6WA, 6WA HUD):** every maneuver arrow is now laid out in one design
  (`src/android_auto/knob/cluster_arrows.hpp`) and fitted into its display's box, so none leaves it. Seen in an F10 6WB
  before: a roundabout exit straight ahead lost its arrow head at the top edge and looked like a fork; an exit back
  towards the car lay on the way in; sharp turns ran out at the bottom; a right turn ended on the distance bar. The
  6WB's plane turned out to be drawn nearly flat (measured on photos), so the roundabout ring is a circle now, not an
  egg, and arrows are centred in the navigation area. On the 6WA the sharp turns no longer fold into a blob and the
  roundabout ring has the arrows' weight. A new lane row no longer clears and redraws the arrow. Host-tested
  (`src/android_auto/knob/test_cluster_arrows_host.cpp`: every maneuver number and roundabout angle stays in its box)
  and drawn on a PC simulator of both clusters; not driven yet.
- **Log:** `acp: certificate 908 bytes, check xxxxxxxx` gives the car's CarPlay certificate a fingerprint. It is the
  same on every start of one car; a different value on a connect that failed once ("the iPhone is checking the car",
  then a second try) would show that the certificate was read wrongly. No change in behaviour.
- **Radio panel skip buttons:** |<< and >>| on the radio panel skip the phone's track while CarPlay or Android Auto
  plays on our source (not during a call; on iDrive's own sources they stay iDrive's). They send FBlock 15/0C fkt C07:
  02 next, 01 previous, 00 released, found in Shadow-Ulli's logs (discussions 40 / 48). Host-tested
  (`src/android_auto/knob/test_panel_keys_host.cpp`); car-tested in two cars (2026-12-13, discussions 40 and 48).
- **CarPlay calls without Bluetooth: the caller is heard on incoming calls.** After the ringtone, the car takes about
  0.6 s to take the ring's connection (093) down. The call's hands-free path was started inside that time, and the
  car's `natp` then timed out on the speaker output and kept the call silent until hang-up ("AUDIO IS NOT AUDIBLE until
  next audio close" in the system log); the driver was still heard. Now the call path waits until 093 has left the
  car's source table (+300 ms, at most 2 s). Outgoing calls are unchanged. Seen on an F30 with NBT_B13322A
  (discussion 45); host-tested (`src/android_auto/knob/test_call_after_ring_host.cpp`); car-tested (2026-12-13, discussion 48).
- **6WA detection:** a 6WA that answers the start-up question (C04 on area 0x17) with an ErrorAck (op 9) is now taken
  for a 6WA, like the ones that answer with an Error (op F). An F10 6WA + HUD answered op 9 and was detected as a 6WB
  (discussion 38).
- **Service restart after a crash:** a `native_service` that was killed or crashed left its `service.lock`, and no
  service started again until the head unit rebooted. The lock now holds its pid; `nbt-aa-boot.sh` removes a lock
  whose pid is gone, after stopping the programs that service left running (not `nbt_decoder`). Tested in the NBT
  emulator, before and after.
- **Audio source (Advanced, after a reboot):** F3 (Online Entertainment, the default) or F6, the source used until
  2026-12-06 (io-amp `input_stereo_1`, 48 kHz stereo, as in 2026.12.04). For cars that play no sound on F3: try F6
  without another build. With F6, Multimedia's Online Entertainment row stays BMW's own (its source is F3), and
  choosing the source in iDrive does not open the phone's picture. Package file `audio-source` (`f6`), read by
  `native_service` at its start. By Snaggly; car-tested on their F30 with NBT_B13322A, which plays nothing on F3
  (discussion 14).
- **Sound quality:** a polyphase sample-rate converter (`src/carplay/hq_resample.h`, SSE on the NBT) replaces the
  straight line in CarPlay and Android Auto: flat to 20 kHz, aliasing about 100 dB down. CarPlay music is asked for at
  44.1 kHz on F3, so at 0 dB gain it reaches the amplifier bit for bit; the limiter's crossover no longer runs at
  0 dB. Less CPU than before for music at 0 dB. Car-tested on an F10 (2026-12-13): music, prompts, calls, all volumes.
- **Parking assistant:** the picture goes as soon as iDrive opens the park display, not only once the car reports R
  (the display can come first; with the picture still drawn the camera started under it, and once the car showed
  "park systems unavailable"). And after R, N, P without the car's "off", our page coming back ends it: before, the
  picture stayed frozen and the controller did nothing until the engine was switched off (F10, 2026-12-13).
  Host-tested (`src/idrive/test_pdc_state_host.cpp`).
- **Cluster street names:** the 6WB shows its one-byte text as Latin-1, not ISO-8859-15 (car 2026-12-13: "Lukšio"
  showed as "Luk¨io", "Žukausko" as "´ukausko"), so names with Š š Ž ž Œ œ € now go in UTF-16 like other non-Latin-1
  names.

- **Installer:** every command is checked before it is sent: nothing outside the two installed folders, no `.` / `..`,
  no wildcards; `--dry-run` prints what would change without changing it. The slot cleanup no longer takes `.` and `..`
  for files (it removed the slot it had just written). What the code can change on the car: docs/CAR-SAFETY.md.
- **Logging (Advanced):** "Enable persistent logging" (off by default, after a reboot) keeps the session logs on the
  head unit's storage, up to 20 MB, so they survive a crash or a restart; the page shows the sessions logged, the
  space they take and the storage's size. Every log now starts with the version that wrote it, and CarPlay's logs are
  copied to storage like Android Auto's. Advanced: Logging is the last row before the checkboxes. Not car-tested yet.
- **Reboot:** talks to the head unit's own diagnostic server; no gateway address to store or search for any more
  (the installer's Gateway field and Search button are gone). Not car-tested yet.
- **Decoder mode (default):** the picture decoded with FFmpeg and shown through the car's own video path; no more lag
  when the USB sound runs, up to 60 pictures/s. Used whenever `nbt_decoder` is installed (`decoder.off` = the old path); see
  [docs/DECODER.md](docs/DECODER.md).
- **Parking assistant:** while it is on, Android Auto stays out of the way; when it closes, Android Auto comes back
  (NAV), also right after boot before the controller has been touched.
- **Decoder:** each picture is shown as soon as it has arrived, not when the next one comes (the knob reacted late in
  apps that send few pictures, such as YouTube Music).
- **Car microphone:** Google Assistant and voice search hear the car's microphone (endpoint `/output_multich_0`,
  converted to 16 kHz mono); `NBT_MIC=0` turns it off. A long press of the steering-wheel voice button starts the
  Assistant while Android Auto is on screen; a short press stays with BMW's voice control. While the Assistant
  listens and answers, another playing source (radio, Bluetooth) is muted and the answer plays in its place; BMW's voice control pauses Android Auto music and
  plays it again afterwards.
- **Calls:** a call made or answered in iDrive pauses Android Auto music; it plays again when the call ends
  (`NBT_CALL_PAUSE=0` off). iDrive's call screen, which took the screen from Android Auto, is sent back.
- **Session:** 15 s without data from the phone before a session counts as dead (was 5 s), so a short stall freezes
  the picture instead of disconnecting; pauses are logged (`AA_USB_PAUSE`).
- **Video flow control:** the phone sends video only as fast as the decoder takes it.
- **USB sound:** three 4096-byte packages queued, writer threads at a higher priority.

## 2026.11.17 (fork valinet/nbt-android-auto)

Tested on a BMW F30 with NBT. Technical details: [docs/FORK-CHANGES.md](docs/FORK-CHANGES.md).

- **Bluetooth / AUX audio fixed:** after Android Auto had run, other sources no longer stay silent until an HMI reboot
  (the decoder switched off io-nme's audio for everyone).
- **Audio source:** the phone starting playback switches the car to Android Auto's source; leaving it pauses the
  phone, returning resumes it. (With the cable setup the source is AUX, and choosing AUX brings Android Auto to the
  front.)
- **Steering wheel:** roller = next / previous, push = play / pause, only on Android Auto's source; no song skip at boot; the roller stays
  with iDrive's contact list for 4 s after the phone button.
- **Controller:** BACK and tilt left / right stay in Android Auto, also with split screen on; NAV brings Android Auto to
  the front; NAV pressed again in Android Auto switches to the phone's audio (AUX) or play / pauses it. These act only
  while a session runs.
- **Start at boot** button (on / off); the service starts right away instead of after 15 s.
- **Parking assistant:** Android Auto comes back when it closes.
- **Night mode:** Android Auto (Google Maps, Waze) goes dark when the headlights are on.
- **Android Auto sound over USB:** music, prompts and system sounds play through the car as their own source (no
  cable); NAV in Android Auto switches to it. The cable setup stays available (`media-jack`).
- **Restart system** button and `scripts/nbt_reset.py` (reboot from a laptop).
- One hold screen instead of 8; USB reads wait 8 s instead of 2 s; Bluetooth audio keeps working while Android Auto
  runs.
- Docs: [docs/WORKFLOW.md](docs/WORKFLOW.md) (commands), [docs/SSH-ACCESS-SERIAL.md](docs/SSH-ACCESS-SERIAL.md) (free
  SSH unlock over the debug serial port).

## 2026.11.10.2

Tested on the car (BMW F07 2014, OnePlus 7 Pro), including install with the installer.

- **Fewer drop-outs:** picking the "exit" icon in the Android Auto rail no longer ends the session ("connected but
  nothing works"); the projection is handed back to the phone after half a second.
- **Clean session end:** before stopping, the service now says goodbye to the phone (ByeBye). After a service restart
  the phone no longer stays stuck until Android Auto is force-stopped.
- **No false "replug the phone":** a session that ran for at least a minute no longer counts as a failed attempt.
- **More reliable menu entry:** the plugin sends at most one hold command per second (two commands 50 ms apart in the
  middle of an iDrive page animation were ignored).
- **Cluster:** smoother road shields and digits (anti-aliased), distances like "5.4" show correctly (the cluster font
  has no comma), the distance bar appears only below 1 km.
- **Diagnostics:** the restart snapshot now includes the session, decoder and video logs of the current boot.
- Fix: updating `nbt_cluster` while it was running failed ("Resource busy").
- Investigated and documented, not shipped: hardware decoding (`-wd 1`, more delay) and a map picture in the cluster
  (the 6WB cluster shows bitmaps only in the top line), see `docs/CLUSTER-HUDTERMINAL.md`.

## 2026.11.09

First release candidate: wired Android Auto with hardware video, iDrive controller, menu entry with autostart, cluster
turn-by-turn guidance, installer for Windows and Python.
