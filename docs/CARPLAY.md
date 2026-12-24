# Wired CarPlay

<!-- SPDX-License-Identifier: GPL-3.0-only -->

Wired CarPlay on the original NBT, through its own USB port and its own Apple authentication chip: no adapter. Works
in the developer's car since 2026-11-23 (BMW F30, iPhone 15 Pro Max, iOS 17.7.2): picture, sound, the iDrive
controller, Siri, the car microphone, calls and the parking assistant. The program is `nbt_carplay` (`src/carplay/`,
GPLv3); the picture is shown by `nbt_decoder` as for Android Auto ([DECODER.md](DECODER.md)).

Wireless CarPlay: not with wired-to-wireless adapters (they need a USB role switch); see [WIRELESS.md](WIRELESS.md).
Through a bridge board (`nbt_carplay --wireless`): [WIRELESS-BRIDGE.md](WIRELESS-BRIDGE.md).

## Use

With `nbt_carplay` installed (the installer ships it) and decoder mode on (the default), plugging in an iPhone starts
CarPlay. The first time, the iPhone asks "Trust this computer?"; after that it connects by itself, also after a reboot
of the car. Unplugging it ends the session; plugging it in again starts a new one.

| File in `/var/opt/hmi/data/rw/NbtAndroidAutoRT` | Effect |
|---|---|
| `carplay.off` | Apple devices are left to the car's own iPod / USB audio support, as before |
| `carplay/` | The pairing with the iPhone (`pair-*`) and the car's AirPlay identity and paired iPhones (`airplay-*`). Deleting it makes the iPhone ask "Trust" again |
| `carplay.rounded` | "Prefer rounded corners" (Advanced): CarPlay's own rounded corners; without it (the default) square ones, from the next connection on (2026-12-03, not car-tested) |
| `carplay.media-48k` | Wired music offered at 44.1 and 48 kHz, as before 2026-12-13. Without it (the default, on `f3`) only 44.1 kHz, the amplifier's own rate, so the music arrives bit for bit (see Sound below; not car-tested) |
| `audio-linear` | Both programs convert other rates by a straight line between two samples, as before 2026-12-13, instead of the filter (Sound below): only if the head unit's CPU struggles |

If `nbt_carplay` ends within 60 s, native_service resets the iPhone over USB and starts it again after 2, 4, 8, 16, then
30 s; after the 6th early end in a row the iPhone is left alone until it is unplugged. Log of each session:
`/fs/ram3/nbt-aa-native/carplay-<session>.log`.

## Sound

The amplifier's input on `f3` (`input_multich_0`) is 16-bit, 44.1 kHz, CD quality, so that is the ceiling.
- Wired CarPlay music: `/info` offers only 44.1 kHz for media (2026-12-13), and nbt_carplay's mix runs at 44.1 kHz, so
  at the level setting's 0 dB every sample reaches the amplifier as the iPhone sent it, bit for bit (below 0 dB each
  sample is only scaled; above it the loudness limiter works). Log: `airplay: /info media LPCM 44.1 kHz only`.
- Everything at another rate (Android Auto's music, always 48 kHz; prompts, Siri and speech streams; wireless CarPlay;
  the prompt output at 48 kHz) goes through one polyphase windowed-sinc filter (`src/carplay/hq_resample.h`): flat to
  20 kHz within 0.0001 dB, images and aliases at least 100 dB down, linear phase, under 1 ms delay. Until 2026-12-13
  it was a straight line between two samples: -5.3 dB at 20 kHz and, for a 10 kHz tone, everything else only 22 dB
  below it. Measured by `src/carplay/test_hq_resample_host.c`; the whole way to the amplifier, sample by sample, by
  `test_audio_rate_host.c` and `src/android_auto/test_aa_audio_host.cpp`.
- CPU: the filter's sums run in SSE (the NBT's Atom has it: nbt_decoder logs `SIMD SSE2 SSSE3`), and at 0 dB the mix
  and the level stage skip work they did before (the limiter's crossover, float to int of whole numbers), so at 0 dB
  the sound path costs less than before: on a PC, x87 build as for the NBT, wired CarPlay music about half, Android
  Auto music about 30 % less. A unit without SSE does the sums on the x87 unit (the filter then costs about 4 times
  as much).
- Calls keep their own path (the car's call audio).

## How it works

The car proves to the iPhone that it is an approved accessory with Apple's authentication chip, over iAP2 (iPod
Accessory Protocol 2); then the iPhone sends its screen (H.264) and sound to the car over AirPlay, through a network
link over the USB cable. Only the car is checked: the iPhone signs nothing.

A car normally switches its USB port to device mode for this (the iPhone becomes the host). The NBT's port is host
only, so the route is the one LIVI and xcertplay (GPL-3.0, <https://github.com/shilapi/xcertplay>) use for Android
head units with the same limitation:

1. A vendor request (0x52, IN, value 0, index 4) makes the iPhone re-connect with extra USB configurations: the Apple
   USB multiplexor (`ff/fe/02`) plus a CDC NCM network function (`02/0d`).
2. Over the multiplexor: lockdown, pairing ("Trust"), TLS, then the service `com.apple.carkit.service`.
3. iAP2 over that service: identification as a CarPlay car, authentication with the chip, then CarPlayStartSession
   tells the iPhone where to connect.
4. A network link over NCM (IPv6 link-local), then AirPlay on port 7000: pairing and encryption, the screen as H.264,
   the sound streams, the microphone and the controller (CarPlay supports a rotary knob).

### Bluetooth audio off while CarPlay runs

The iPhone asks for it itself: right after a session starts it sends
the AirPlay command `disableBluetooth {deviceID: its Bluetooth address}`. nbt_carplay writes that address into
`/fs/ram3/nbt-aa-bt-off`; native_service removes the file when the session ends. nbt_knob then does what iDrive's
device configuration does when "Audio" is unticked (MOST trace 2026-11-27): FBlock 54 (Bluetooth, address 204C)
inst 00 fkt C13 op StartResultAck `{handle, address (6 bytes), selection}`, selection 01 = Audio off, 03 = telephone
and audio. The phone reconnects for a few seconds, its telephone too. When the file goes, Audio is on again at once.
While Audio is off the address is kept in `NbtAndroidAutoRT/bt-audio-restore` (written only when nbt_knob turns it
off, removed when it is on again). Left over at a start (the NBT went down during a session): Audio on at once; a
CarPlay session that comes later turns it off again. A selection the phone already has is not answered (car
2026-11-27), so once 204C has been heard, three unanswered requests count as done; before that Audio on is retried
every 5 s. Log lines `[BT]` in knob.log. `NBT_BT_AUDIO=0`
turns it off; `NBT_BT_SEL_OFF` / `NBT_BT_SEL_ON` (hex) change the two selections. While CarPlay runs, iDrive's menu
shows Audio unticked for the iPhone.

Afterwards the phone gets its own selection back, not always 03 (2026-12-02, not car-tested; from a reader's notes on
the decompiled Connectivity): 204C's device list (fkt C10) carries each device's FunctionalSupport, a word at its
address + 10, big-endian, with the selection's bits (01 telephone, 02 audio, 04 data services, 10 additional
telephone). nbt_knob keeps the last list 204C sent (iDrive asks for it, e.g. in its device list) and, when Audio goes
off, saves the phone's bits with the address in `bt-audio-restore` (`aa:bb:cc:dd:ee:ff 07`). No list, not in it, or
bits that make no sense: `NBT_BT_SEL_ON`, as before. Each list and what was taken from it are logged (`[BT]`).

Since 2026-12-04 the selection given back is the driver's own instead (user: after the CarPlay-only mode and a switch to
"Maintain Bluetooth", the car no longer connected to the iPhone at a start, also after connecting it by hand; the list
then said 01). Our changes reach iDrive's own settings, which iDrive saves when it goes to sleep, usually during a
CarPlay session; our "Reboot" (a hard reset) saves nothing changed since the last sleep. `NbtAndroidAutoRT/bt-user`
keeps the selection the driver chose in iDrive's device menu (the HMI's own C13 request, seen on 54/00), or 03 when
nbt_knob first changes the phone and none was seen. At every start that selection is set again (CarPlay-only mode after
1 min, "Maintain Bluetooth" after 20 s) unless a CarPlay session comes or a phone is the car's telephone by then; after
every give-back the phone is connected (BTDConnectAs) if no phone is the car's telephone 5 s later. A CarPlay session
drops it again as before. The device list is only logged now.
A selection from iDrive that is the one nbt_knob holds during CarPlay is not kept (car 2026-12-16: a 00 sent by iDrive
during CarPlay was, and the iPhone was never connected again); a real "nothing ticked" is written `00 own`, and a plain
`00` from an older version counts as 03 (`src/android_auto/knob/bt_user.hpp`).

### CarPlay calls in the car's call audio

When the iPhone is also the car's Bluetooth telephone, a call on CarPlay still makes the NBT build its call connection
`090`, which mutes our outputs; its sound comes from the hands-free engine natp (`/opt/speech/bin/natp`), which writes
the io-amp input `input_stereo_4` and reads the microphone `output_multich_0` during the call (car 2026-12-01). With the
call on CarPlay that sound is silence. nbt_carplay puts the telephony stream, 48 kHz mono, in shared memory
`/dev/shmem/nbt-cp-call` (`cp_callshm.h`); `libnbt_a2i_shim.so`, loaded into natp in place of `liba2i_client.so`, writes it
into channel 2 of natp's `input_stereo_4` buffers (the downlink to the amplifier) while it is fresh, so the call plays over
`090` with the car's call volume. Channel 1, the Bluetooth uplink to the phone's Bluetooth link, is left as natp wrote it
(2026-12-03, not car-tested, no audible change expected; until then the call's sound went into both channels). When natp
writes nothing there (its own capture gets no microphone buffers because ours holds the bus), a thread in the shim plays
the call into that input with natp's handle, channel 1 silent. Everything else natp does passes to the car's library
unchanged.

The microphone bus `/output_multich_0` gives its buffers to one reader: when natp opened it first for the call, our
capture got nothing (car 2026-12-01; the cause of the calls without microphone). The shim copies natp's capture to
`/dev/shmem/nbt-cp-mic`; cp_mic.c takes it from there whenever it comes, its own capture otherwise (Siri, calls the car
does not have, a boot without the shim).

natp's channels (`natp.cfg`): `output_multich_0` carries microphone 2, microphone 1, a reference (unused on the NBT) and
the Bluetooth downlink; natp writes the Bluetooth uplink (both microphones, echo cancelled against that downlink, noise
reduced) to `input_stereo_4` channel 1 and the downlink for the amplifier to channel 2. During a CarPlay call the shim
puts the call's sound into the downlink channel of natp's capture (only if its buffers can be written, checked once per
open), so natp's echo canceller has the far end, and copies natp's uplink to `/dev/shmem/nbt-cp-mic`; cp_mic.c sends that
to the iPhone while it comes (`NBT_MIC_HF_GAIN`, default 1), the raw microphones otherwise. `/fs/ram3/nbt-cp-mic-raw`
present: neither (the raw microphones, as before). For a call (main audio stream `telephony`) our own capture opens
only after up to 1.5 s without natp's: the iPhone starts the microphone with the dialling, before natp opens the bus
(car 2026-12-01: 0.25 s later, then it got nothing). Car-tested 2026-12-01 for answered calls.

Siri (not car-tested, 2026-12-02; from a reader's notes on the decompiled NBT): natp can put out the microphones noise
reduced (no echo cancelling) on `/output_mono_MIC_Prepro` (44.1 kHz mono) when handsfreed runs its scenario
`AmxServerRecognition`, through the official DSI interface (`DSCPSpeechHandsfreeAudio`, `Nuance_ATP_Audio_Service` 1.0,
request 3 add / 4 remove). When Siri's microphone opens, cp_mic.c writes `/fs/ram3/nbt-cp-siri-mic-want`; nbt_knob adds
the scenario and writes `/fs/ram3/nbt-cp-siri-mic-ok` once handsfreed accepts it; cp_mic.c, waiting up to 0.8 s before
opening anything (one reader per bus), then captures `MIC_Prepro` (`NBT_MIC_PREPRO_GAIN`, default 1), the raw
microphones otherwise. Never while a telephone connection is in 100E's table: Bluetooth ring 093 / second phone 163,
Bluetooth call 090 / 160, eCall 015, telematics 048 / 065, A4A / voice interaction 1e0 / 1e6 / 1ec (2026-12-03, the list
from the knowledge base shared with us; before only 090, 093, 160, 048, 065), nor while the iPhone reports a call
(`/fs/ram3/nbt-aa-phonecall`, from ringing / dialling on): the scenario also writes `input_stereo_4` channel 2, which the
car's own ring player needs. One appearing removes the scenario at once (also the iPhone's call, before 093 / 090 come)
and cp_mic.c goes back to the raw microphones. Refused or unanswered: the
raw microphones, asked again after 60 s. `NBT_SIRI_PREPRO=0` (nbt_knob) / `NBT_MIC_PREPRO=0` (nbt_carplay) off. Log
lines `[Siri]` in knob.log, `mic: Siri:` in the CarPlay log.

natp loads its libraries only at its start, and stopping it resets the head unit (car 2026-12-01). The starter launches
it once the HMI has started (`/dev/shmem/HmiStarted`), so boot.sh, started when the HMI creates our plugin, links the
shim as `/opt/speech/lib/liba2i_client.so` first (process manager link, memory only) at every boot, if natp is not running
yet. Guard: `a2i-shim.trying` is written before the link and removed once natp has run 60 s with the shim; if it is
still there at a boot, that boot goes without the shim. `a2i-shim.sh off` / `on` turns the link off / on from the next
boot (`a2i-shim.off`); `a2i-shim.sh status` shows the link, natp's libraries and the logs (`/fs/ram3/nbt-aa-boot.log`,
`/fs/ram3/nbt-a2i-shim.log`). Car-tested 2026-12-01: call sound over `090` with the radio on, the microphone in every
call.

### Maintain Bluetooth (Advanced) and the CarPlay-only call mode

"Maintain Bluetooth *" in iDrive's Advanced settings (2026-12-03, not car-tested), unticked by default (user
2026-12-03; it was ticked by default before). Ticked (`maintain-bt-on` in the package): everything above, as before
(the iPhone stays the car's Bluetooth telephone with Audio unticked while CarPlay runs, its calls over `090` through
the shim, iDrive's phone menu kept). Unticked: the CarPlay-only call mode, after the next reboot. The mode is decided once per boot by boot.sh, like the shim's link, and kept in
`/fs/ram3/nbt-cp-bt-mode` (`on` / `off`); in the `off` mode the shim is not linked at all (`a2i-shim: not linked
(Maintain Bluetooth off)` in `/fs/ram3/nbt-aa-boot.log`). In the `off` mode the iPhone is no Bluetooth telephone of the
car during CarPlay, and its calls are played the car's own way: the ring over the car's ring connection 093, the call
over natp's NAD links (echo cancelled) and the call connection 090, iDrive's call volume. It follows the knowledge base
shared with us (car-proven there, written anew here; nothing of it is car-tested in this car yet). Values still to
collect in the car: [CAR_INPUTS.md](CAR_INPUTS.md). In detail:

- Bluetooth selection: while CarPlay runs, nbt_knob sets the iPhone's selection to `00` (telephone and audio unticked)
  instead of `01`, so the car builds no Bluetooth call for it; afterwards the phone's own selection comes back as above
  (`[BT] ... Audio off, telephone off (selection 00 ...)` in knob.log). Car 2026-12-03: the iPhone stayed connected
  with `00` alone, so it is also disconnected the way iDrive's device menu does it (`BTDDisconnectAs 03`, 54/00 fkt
  C12, read from HmiMain3D) and connected again after the session (`BTDConnectAs`, C11: profile 3 for its audio, as
  iDrive's own reconnect sends, then its telephone, 1 or 2 for telephone 2; one value, not the selection's bits, car 2026-12-15):
  [CAR_INPUTS.md](CAR_INPUTS.md#bt-sel-00-reconnect). Car 2026-12-03 again: still connected. Also, `/info`
  lists the car's own Bluetooth address in `bluetoothIDs` (after the bridge board's / ours; nbt_knob reads it from 204C,
  54/00 fkt 201 BD_Address, into `/fs/ram3/nbt-bt-own-addr`), so the iPhone takes the car's Bluetooth for this CarPlay
  car, as with built-in CarPlay; the package file `carplay.no-car-btid` leaves it out
  ([CAR_INPUTS.md](CAR_INPUTS.md#bt-own-id)). The Bluetooth unit's MOST address is not fixed (car 2026-12-03: 204B on
  one boot, 204C on others): nbt_knob learns it from its answers on 54/00 (also to iDrive), and asks 2040..205F for
  `BD_Address` when it has heard nothing 5 s after its start (`[BT] the Bluetooth unit is at ...`); the telephone
  unit's (50/xx, 204E before) is learned the same way.
- Telephony rate: the iPhone is offered telephony and its microphone at 8 kHz mono only (wired; before and with
  Maintain Bluetooth ticked: 8, 16 or 24 kHz), the rate of the car's NAD links the call runs through, so the voice is
  not resampled. `NBT_NAD_16K=1` or the package file `nad-16k` tries 16 kHz on the NAD links and offers 16 kHz instead
  ([CAR_INPUTS.md](CAR_INPUTS.md#nad-16k)). The CarPlay log's first line of the mode: `tel: Maintain Bluetooth off`.
  Wireless CarPlay keeps its Opus formats: the voice comes decoded at 48 kHz and is brought down to the NAD rate with
  averaging (a simple low-pass), the uplink goes up to the microphone's Opus rate.
- The call plan (`cp_callplan.c`, pure logic, host test `test_callplan_host.c`): from the iPhone's call state and its
  telephony stream, when the ring and the call paths go up and down. Phases idle, ring prep, ringing, answered, up
  prep, active. Ringing (incoming): our microphone and its scenario released first (at most 1.5 s), CarPlay on screen,
  then the ring path; connecting / active: the ring stops at once; the telephony stream: the call path (after the
  microphone, at most 1.5 s). "Disconnected" alone does not end a call whose stream is open (a second call keeps it):
  the stream's end does, or 15 s after "disconnected"; answered without a stream for 5 s: back to idle. Once the last
  call is disconnected, what still comes on the stream is no call and goes nowhere until its end (2026-12-17: after the
  far end hung up the iPhone played music into it, heard at 8 kHz); a new call or stream is heard. A second call's
  ringing and end leave the first alone; when it becomes the call, the paths stay. A path that fails goes down and is
  not tried again until the call is over; its sound then plays in the media mix as before (never silent). A telephone
  connection of someone else: everything down, nothing up while it lasts. Not car-tested.
- The runtime (`cp_tel.c`, wired and wireless; wireless was left out until the car showed 2026-12-03 that the user's
  CarPlay is wireless, its calls then stayed in the media mix at the entertainment volume): the plan gets the iPhone's call state (with its CallUUID) and the telephony
  stream's opening and end; the ringtone (`alert`) and the voice (`telephony`) go to their paths while those are up,
  nowhere while they come up, and to the media mix as before otherwise. One worker thread carries the plan's actions
  out, downs before ups. With nbt_knob, which holds the audio manager's DSI client: `/fs/ram3/nbt-cp-tel-want`
  (`ring` / `scenario` / `call` and a counter, rewritten every second; nbt_knob lets go when it stops, or at once on
  `none`) and
  `/fs/ram3/nbt-cp-tel-have` (`<what> waiting / ok / failed`, or `none`, with the counter of the want it answers, so an
  answer left from an earlier call is never taken). Log lines `tel:` in the CarPlay log, `[Tel]` in
  knob.log.
- Ring path (connection 093): `/input_stereo_4` (44100 Hz, 2 channels) opened first (the focus wakes the car's ring
  player, which opens the same input, and the router serves its first writer only), then nbt_knob takes the audio
  manager's focus for the pair (0x80, 0x01) over DSI (`DMMAudioManagement` / `AudioManagement` 1.0: the info ids
  0x80000000..7 registered with a fresh registration id, RegisterResponses, RequestFocus, StartAudio, MakeAudible,
  SetAudible; ErrorAudio = failed; down: ReleaseFocus, StopAudio, UnregisterResponses). The ringtone, resampled to
  44100, goes into channel 2; channel 1, the Bluetooth chip's uplink, stays silent. The car builds 093, mutes the
  radio and shows its ringtone volume. Not up within 7 s, or 50 failed writes in a row: down, and the ringtone plays in
  the media mix. How the registration id goes with the DSI messages is not known:
  [CAR_INPUTS.md](CAR_INPUTS.md#am-registration). Our own 093 / 090 are no call of the car's own for nbt_knob (no
  `/fs/ram3/nbt-aa-call`, not "interrupting").
- Call path (connection 090, with natp's echo cancelling): nbt_knob adds natp's scenario `AmxHandsfree_NAD` through
  handsfreed (`DSCPSpeechHandsfreeAudio`, request 3, answered 0 within 5 s; not `AmxHandsfreeRefCh_NAD`, whose echo
  reference is flat without the external amplifier's connection). Then nbt_carplay runs the NAD links at 8 kHz mono
  (4 packages of 128 bytes, client timeout 150 ms, cookie 0x0ABABABA): `/input_mono_3` gets the far end (also natp's
  echo reference), started after a first "no buffer", primed with 14 frames, then one 64-sample frame every 8 ms on an
  absolute clock (the server never throttles a writer), from a jitter buffer (500 ms; played from 60 ms on, trimmed
  back to 60 ms above 200 ms, silence for gaps: [CAR_INPUTS.md](CAR_INPUTS.md#jitter-values)); `/output_mono_3` gives
  natp's uplink (echo cancelled, noise reduced) for the iPhone's microphone. Then nbt_knob takes the focus (0x15, 0x01):
  the car builds 090, mutes the radio, shows its phone call volume. A capture GetNotification that fails, 50 failed
  writes in a row, or a step not done in time: the call path goes down and the voice plays in the media mix until the
  call ends. Down: `/output_mono_3` first (an eCall needs that bus), the writer, `/input_mono_3`; then nbt_knob releases
  the focus, unregisters, and removes the scenario (if it was answered 0 or not at all). Whether handsfreed accepts
  our scenario requests at all: [CAR_INPUTS.md](CAR_INPUTS.md#handsfreed-scenarios).
- Microphone: from the ringing (or the telephony stream of a call dialled out) to the end of the call the plan holds
  the microphone: cp_mic.c closes its own capture and does not ask for Siri's scenario (nbt_knob removes it), since a
  capture bus is served to its first reader only and natp's call scenario needs the microphones; the ring and call
  paths wait for that (at most 1.5 s). During the call the iPhone gets natp's uplink from `/output_mono_3`, and 20 ms of
  silence whenever nothing came for 40 ms (a steady stream, or the far end hears nothing). Afterwards, or when the call
  path failed (the call in the media mix), our own capture opens again; Siri asks for its scenario again at its next
  microphone. Log lines `mic: the call plan` / `mic: natp's uplink from the call path`.
- Screen and keys (user 2026-12-03 after the first car test; not car-tested):
  - One state per call in the HMI plugin (`CallScreen` in `aa_entry_plugin.cpp`; car 2026-12-03, user: the separate
    hooks before it clashed with each other and with iDrive's own reactions). Decided once when the call starts
    (`/fs/ram3/nbt-aa-phonecall` appears): where the driver was, CarPlay or iDrive.
  - On "ringing" CarPlay comes to the front if it was hidden (nbt_carplay's show request, marked "call"), so the
    iPhone's call screen is in front. During the call the call screen is CarPlay's: when our page loses the focus
    without an iDrive key of the driver's, the plugin takes it back, with BACK when a PHONE press caused it (iDrive jumps
    to its Telephone menu / Bluetooth page on that key, which cannot be blocked; BACK keeps iDrive's history as it was)
    and the show request otherwise. An iDrive key of the driver's during the call is their choice: nothing more for that
    call except taking a PHONE jump off again (BACK 1.2 s after the press).
  - After the call (no flag for 1 s): started in CarPlay, CarPlay stays (iDrive takes the screen when our 090 ends: the
    show request, for 4 s). Started in iDrive: back to that screen; iDrive's own return is left alone, a PHONE hang-up's
    jump page is taken off (BACK), and if CarPlay is still in front then, BACK once more. Every step is in the plugin
    log as `call screen: ...`.
  - The steering wheel's PHONE key answers / ends the call over CarPlay's telephony HID as before (our own 093 / 090 no
    longer count as the car's call); nbt_knob tells the plugin of the press ("6" in `/fs/ram3/nbt-aa-phone-back`).
  - The controller's TEL key (bit 40, "MAP" in `ccs_decoder.hpp`'s names; on this car's controller the key after NAV is
    TEL and "COM" is RADIO) with "TEL to CarPlay when BT off" ticked (Advanced, `tel-to-carplay`, off by default):
    CarPlay's Phone app instead of iDrive's Telephone menu, which has no phone in this mode. Unticked, the key is
    iDrive's. The steering wheel's PHONE key without a call shows the iPhone's recent calls in the cluster
    ([CLUSTER-LISTS.md](CLUSTER-LISTS.md); "CALL to CarPlay when BT off" until 2026-12-03). nbt_knob writes `/fs/ram3/nbt-cp-ui`, nbt_carplay sends the iPhone `requestUI` with `mobilephone:` (the
    package file `carplay.tel-url` replaces the URL). The plugin keeps the key from iDrive (`keysEvent`, `/fs/ram3/nbt-aa-keys-held`); where it
    cannot, iDrive still jumps to its Telephone menu: with CarPlay in front
    the plugin sends BACK as soon as our page loses the focus (straight back to CarPlay), with CarPlay hidden the show request
    (MENU first until 2026-12-04). [CAR_INPUTS.md](CAR_INPUTS.md#tel-key-url).
  - Plugin log: `phone button: ...`, `TEL / phone button: ...`, `call over: ...`, `BACK to iDrive`; whether BACK lands
    where it should: [CAR_INPUTS.md](CAR_INPUTS.md#phone-key-jump).
- Safety (each rule from a car session in the knowledge base): a client that dies keeps its focus (the radio stays
  muted), so before every focus / scenario request nbt_knob lists what it holds in `/fs/ram3/nbt-cp-tel-held`, and a
  nbt_knob that starts releases / removes what it finds there, then deletes it. A telephone connection of someone else
  in 100E's table (093, 163, 090, 160, 015, 048, 065, 1e0, 1e6, 1ec, our own 093 / 090 excepted while we hold or
  release their focus): everything down at once, nothing up while it lasts (`/fs/ram3/nbt-cp-tel-foreign`; the call
  plays in the media mix). The kill switch, without reinstalling: `NBT_CP_TEL=0` in the environment, or the package
  file `cp-tel.off` (boot.sh sets it): Maintain Bluetooth off then behaves as on, only without the shim (it was not
  linked at boot). Not car-tested.

## The car's GPS

Navigation > "Offer CarPlay / Android Auto data from vehicle's GPS" (`car-gps-on`, off by default, after a reboot; one switch for
both). On, the iPhone is offered the car's position over iAP2 LocationInformation; whether and what it takes is the
iPhone's decision. Off, nbt_carplay sends the same bytes as before the feature (host-tested on every kind of link), and
there is no new file, log line or subscription.

**Car 2026-12-15** (manual gearbox, iPhone): the car gives the position, speed, wheel counters, direction and yaw rate; the
iPhone accepted the identification with all four kinds and asked for all of them (components 1, 2, 4, 5). Driving, the GPS
gives one line a second, parked none at all (4 minutes seen). **iOS uses the position:** with the test offset below (300 m,
only while standing) the map jumped away whenever the car stood and was back on the road when it drove. The heading is 1 to
2 degrees off on average against the way driven, reverse is recognized, dead reckoning learned in one drive and is 6 m off
after 500 m. CarPlay works with it over the cable and wirelessly. Not tested yet: a real tunnel.

**Where it comes from** (nothing new is asked of the car's GPS: no DSI client, no tap on `/dev/nav/gps`)

| File in `/fs/ram3` | Written by | Content |
| --- | --- | --- |
| `nbt-aa-gps` | the plugin, at each change of the car's GPS | the line Android Auto uses: latitude, longitude x 1e7, speed mm/s (-1 unknown), heading x 1e6, has heading, altitude cm, has altitude |
| `nbt-aa-vehicle` | the plugin, at each change (`src/idrive/vehicle_feed.hpp`) | one record a line, times are CLOCK_MONOTONIC ms: `p <ms>` the GPS line was written, `g <ms> <P/R/N/D/?>` the gear (`driving.gear`), `s <ms> <mm/s>` the last 16 changes of `driving.speedActual`. A file of its own, so Android Auto's line stays as it is |
| `nbt-aa-motion` | nbt_knob, 5 times a second while nbt_carplay runs (`src/android_auto/knob/motion_feed.hpp`) | the last 1.5 s heard on the MOST bus (and the last direction), at most 25 a second of each: `f` / `r <ms> <left> <right>` wheel counters front / rear, `d <ms> <1 forward, 2 reverse>`, `y <ms> <millidegrees/s>` the yaw rate |
| `nbt-aa-location-status` | nbt_carplay, every 10 s | what was found and what is sent, never a position; also in nbt_carplay's log once a minute |

The MOST messages are FBlock 05/00 Status CA1, CA2, 626, 22C and 624, from 3002 (the test car: the wheels and the yaw
rate 10 times a second each, 626 only when it changes, no 22C). The wheel counters are two
big endian u16 (left, right), the yaw rate is (raw - 32768) x 5 millidegrees a second. nbt_knob only listens (nothing is
sent) and logs after 30 s which of them this car has
(`[Motion] MOST 05/00: ...`). The plugin logs after 30 s which of the CDS properties answered. No CDS property with a
yaw rate is known.

**Identification:** LocationInformation (`fffb`) in the sent list, Start / Stop (`fffa`, `fffc`) in the taken list, and the
group 22 with GGA (17), RMC (18), the speed (20) and the yaw rate (21) only when the car gives them at that moment
(a yaw rate only together with the speed). An iPhone that rejects it gets the identification again without speed and yaw,
then without the position, only then without the cluster's lists as before. When it says what it refuses and the position is not
among it, the cluster's lists go first and the position stays.

**One link per session** names it: iOS binds an accessory's location to the first iAP2 link that offers it and does not
move it when that link closes. Offered over Bluetooth and again over Wi-Fi, the iPhone refused every position on Wi-Fi
(DiPlay PR #157, from an iPhone's `accessoryd` log; fixed there by leaving it out of the Bluetooth identification, then
accepted on iOS 27.0.1). So it is offered on the link that stays:

| Mode | Link |
| --- | --- |
| cable | the only one (`iap2`) |
| local wireless (USB Wi-Fi stick) | the AirPlay tunnel (`iap2-tunnel`); the Bluetooth identification is as without the feature. No tunnel in a session: no position in it |
| bridge board | Bluetooth (`iap2-bt`), where the iPhone kept iAP2 in every session so far; a tunnel, should one come, does not offer it |

**Sentences**, one `fffb` each, on the link the iPhone asked on (`fffa`) and on no other, once a second until `fffc`:

| State | When | What goes out |
| --- | --- | --- |
| valid | a GPS line at most 5 s old | `$GPGGA` quality 1, `$GPRMC` A |
| valid, hardly moved | no new line, but by its speed the car drove at most 15 m since the last one, for up to 5 min; standing, as long as the wheel counters do not move either | the same position: a car's GPS that reports changes only may be silent at a red light |
| dead reckoning | older, and wheels, yaw rate and calibration are there | the estimated position, marked so (GGA quality 6, RMC mode E), see below |
| lost | older | the last valid position with quality 0 / V |

`$PASCD` (the speed, component 4) and `$PAGCD` (the yaw rate, component 5) go out whenever asked for and known, also
without a fix. The speed comes from the car when it changes: without a change it counts as the same for 10 s while
driving and without limit at 0. A gear not known is sent as R while the wheels turn backwards (626), else as D:
a manual gearbox says 15 in every gear (car 2026-12-15). **Heading:** iDrive 4 counts it 0..255 for a whole turn, counter-clockwise (BimmerGestalt, `CarLocationProvider.kt`). The
plugin's line takes the number as degrees (Android Auto's behaviour, left as it is), up to 105 degrees wrong; nbt_carplay
takes the number back out and scales it. It checks that against the way driven (straight pieces of 25 m, forwards) and
changes to degrees or clockwise when those fit clearly better, or to the way driven when nothing fits; the status file's
`heading:` line says which, and how far off it is. A heading or speed that is not known is left empty in the
RMC. Satellites, HDOP and the age are not in the car's data
(08, 1.0). The time is the head unit's clock; the log says so when that is not set.

**Dead reckoning** (`cp_dr.c`) learns while driving with GPS: metres per wheel tick (10 stretches of 100 m and more at a
steady speed, within 5 %), the yaw's sign and unit (3 turns that agree with the GPS course) and its zero (while standing).
It is kept in `carplay/wheel-scale`: metres per tick and the yaw's sign, then `learned=`, `changed=` (UTC seconds) and
`updates=`. That file is written when it was learned and when it changed (more than 2 % from what is kept, after 20 new
stretches more than 1 %), never for a date alone; every drive measures it again, and the last confirmation is only in
`/fs/ram3/nbt-aa-dr` with the steps of the learning, until the head unit restarts. iDrive shows all of it under Navigation >
Dead reckoning; "Reset dead reckoning learning" there makes it forget everything (`/fs/ram3/nbt-aa-dr-reset`). Positions from it are sent only while the GPS is stale **and** both inputs are there
**and** the calibration converged, twice a second (RMC; GGA on the whole seconds), for 10 km / 10 min at most. Its
constants are `DR_DEFAULTS`. **How good it is** is measured while the GPS works: from one fix on the wheels and the yaw alone are followed for 500 m,
then compared with the GPS (`dr accuracy:` in the status, the median of the last 16 with the same calibration; the GPS's own few metres are in it;
nothing of it goes to the iPhone). When the GPS was really gone, the log and the status say how far off the estimate was
when it came back. A simulated good car: about 4 m after 500 m, 13 m after a tunnel of 1.2 km with a bend.

**On the car:** `cat /fs/ram3/nbt-aa-location-status`; in nbt_carplay's log `location:` lines (offered, asked with which
components, the first sentence of each kind, stale and valid again), in nbt_knob's `[Motion]`. `NBT_LOCATION_TRACE=1` in
the service's environment writes every sentence to `/fs/ram3/nbt-aa-location-sent.log`: it holds positions, so it is for
debugging only and not for posting.

**Does the iPhone use it?** Parked, with CarPlay connected and Apple Maps open: `echo 300 >
/fs/ram3/nbt-aa-location-offset`. From then on the iPhone gets a position 300 m north of the car; a map that moves there
is using ours, for every app, as iOS takes one position for all. `rm /fs/ram3/nbt-aa-location-offset` ends it, a reboot
too. **Dead reckoning without a tunnel:** `echo > /fs/ram3/nbt-aa-location-nogps` while driving: the car's GPS is ignored, so
after 5 s the iPhone gets the estimated positions only. `rm` ends it (so does a reboot, and it ends by itself after 5
minutes); then the log and iDrive's page say how far off it was. `echo off > /fs/ram3/nbt-aa-location-yaw` (or
`flip`) leaves the yaw rate out (or turns it round), to see what it does to the map. The offset only applies while the car stands (its speed known to be 0), at most 5000 m; the log and the status file say
`TEST`. Not with Waze reports: they would be 300 m off.

**A drive played back, parked** (car 2026-12-18: the iPhone takes our position): while `/fs/ram3/nbt-aa-location-replay`
is there, nbt_carplay sends the iPhone that file's points instead of the car's position, in real time from when the file
appeared, GGA and RMC only (the car's own speed and yaw would say it stands); at its end the last point, standing. The
apps then guide as on the road: Apple Maps' guidance into the cluster, Waze's arrows and speed signs off its picture.
`scripts/fake_drive.py --to LAT,LON` makes one from where the car stands with OSRM's public router (it is sent the start
and the destination), at OSRM's speeds slowed before bends, and puts it on the car; `--stop` removes it. Should the car
move, the playback stops at once. The log: `location: REPLAY: a drive of N points`, its progress every 30 s, the road's
limit at each change where known, `the end of the drive`, `REPLAY over (...)`; never a position. With "Use the car's
GPS" ticked only (the feed is off without it). The web page's Route tab ([REMOTE.md](REMOTE.md)) does the same with a
map; `nbt-aa-location-replay-factor` (0.1 to 20) makes the drive go on that much faster at once, and
`nbt-aa-location-replay-status` has where it is, once a second, for the page (RAM only). An Android phone gets the same
drive from the Android Auto session (`src/android_auto/aa_replay.hpp`, [REMOTE.md](REMOTE.md)).

## The car's authentication chip

`dev-i2c` (`/opt/sys/etc/i2c-conf_x86.cfg`) has it on I2C bus 0 as slave `acp`, address 0x20, node
`/dev/i2c/i2c_0/acp`. Registers from 0: `03 01 02 00 00 00 02 00`: device version 0x03 = **authentication chip 2.0B**,
firmware 1, protocol 2.0 (RSA-1024 with SHA-1). Its certificate (908 bytes, PKCS#7) was issued by "Apple iPod
Accessories Certification Authority" and expired in 2021. The iPhone accepts both the old chip and the expired
certificate for CarPlay. A signature takes about 1.5 s. The chip answers when its register number is written first
and the read follows after a pause. nbt_carplay reads the version at its start and the certificate only at the
iPhone's first request (aa00): at the start BMW's iPod driver may be reading the chip too, and the two mixed up the
certificate once (JayJay #165, 2026-12-15: aa04; host test `test_acp_host.c`).

## Parts of nbt_carplay

native_service starts it when an Apple device is plugged in; the picture goes into `annexb.fifo` for nbt_decoder and
the keys come from nbt_knob's `input.fifo`, as for Android Auto. One run = one iPhone session.

| Part | What it does |
| --- | --- |
| `cp_usb.c` | The CarPlay configuration (vendor request 0x52 if needed), the multiplexor's pipes, the NCM function's data interface (alternate 1) and its MAC address. If the USB stack does not report the new interfaces within 3 s, it connects again. An iPhone plugged in at boot is taken by the car's iPod handlers (`io-fs-media` / `io-audio -dipod`, started by `vdev-medialaunch`); when an interface is held ("Resource busy"), the handlers of the device that said so are ended. An iPhone that keeps re-connecting is waited for (2 s without a change) and its removed instances are skipped, so a gone device number no longer counts as held (reported in PR #5, bench NBT_L15184A; not car-tested); the same wait after the vendor request when it came back more than once (JayJay3071/nbt-android-auto #82, a bench, and #21, cars: all 26 such requests failed; not car-tested) |
| `cp_lockdown.c` | Multiplexor, lockdown, pairing (the record is kept; an iPhone that forgot it is paired again), TLS session (its contexts freed after a failed handshake, before a session is started again and at the end), `com.apple.carkit.service` |
| `cp_iap2.c`, `cp_acp.c` | iAP2 link, identification, authentication with the chip, power, subscriptions, HID media remote, CarPlayStartSession for each CarPlayAvailability; NowPlaying -> `/fs/ram3/nbt-aa-media`; CallStateUpdate -> the call state (an update with an empty or unknown status is ignored, the state stays: 2026-12-03, not car-tested) |
| `cp_location.c`, `cp_dr.c`, `cp_loc_feed.c` | The car's position for the iPhone ([above](#the-cars-gps)): the sentences and the state, dead reckoning, the files and the log. Host tests `test_location_host.c`, `test_iap2_location_host.c` |
| `cp_wifi.c`, `cp_bt.c`, `cp_mdns.c`, `cp_mdns_msg.c` | Local wireless mode (`--wireless-local`, [WIRELESS-LOCAL-WIFI.md](WIRELESS-LOCAL-WIFI.md)): the lwIP interface over nbt_wifi's socket (192.168.105.1/24), iAP2 over the car's Bluetooth (`/dev/IAP1`), mDNS and the connect request. Host tests `test_mdns_host.c`, `test_wifi_link_host.c`; car-tested 2026-12-15 (needs `BTAS_IAP` coded) |
| `cp_ncm.c`, `cp_net_lwip.c`, `lwip_port/` | NTB16 blocks <-> Ethernet frames <-> lwIP 2.2.1 inside the process (the car's network is not touched), IPv6 link-local address from the MAC. Frames out go through a queue of 128 and a sender thread of their own, so a slow USB write never holds lwIP's thread (a full queue drops the frame, TCP sends it again; 2026-12-03, host-tested with `test_ncm_host.c`, not car-tested) |
| `cp_airplay.c`, `cp_bplist.c`, `cp_crypto.c` | AirPlay: /info (1280x480, knob, no touch), pair-setup (SRP, PIN 3939, Ed25519 with Monocypher; the iPhone's proof compared in constant time, the SRP secrets and the session's keys wiped after use), pair-verify (X25519), encrypted control connection, auth-setup (the chip), SETUP, event connection, timing, feedback. The screen, sound and microphone belong to the last connection that finished pair-verify: an older one's SETUP of streams is refused (403), its TEARDOWN and its end leave them alone (2026-12-03, not car-tested). The event connection (the knob's and keys' HID reports, Siri, requestUI, the wireless iAP2 link) is sent on outside the session lock, under a lock of its own, and a message the iPhone has not taken in 20 s shuts the connection down (3 s until 2026-12-19 cut a stall a throttled iPhone, at 19 pictures a second, would have come out of); while it has more than 8 messages unanswered the car's position is held back (`cp_iap2.c` location_send, logged once each time) (`airplay: event connection: a message not taken in N ms ... shut down`) instead of waiting for ever; from 20 messages not answered the backlog is logged (`airplay: event connection: N messages not answered yet`, at most once in 5 s). Until 2026-12-19 a send waited for ever holding the session lock: with the knob turned fast the iPhone stopped its picture and the session ended, its end hanging (car 2026-12-19) |
| `cp_screen.c` | Screen stream (type 110) decrypted, AVCC -> Annex B with an access unit delimiter after each frame. On a still screen the iPhone sends no frames, only an empty message every second: each goes on to nbt_decoder as a keep-alive (`CP_ALIVE`, a header-only filler NAL unit, `nbt_sn_readback.h`) and keeps its last picture shown (it hides its window after 5 s without a picture or a keep-alive). Until 2026-12-19 a key frame was asked for instead, and the picture blinked off whenever it took over 5 s |
| `cp_alt.c`, `cp_alt_card.h`, `cp_alt_pub.h` | The iPhone's second screen (AltScreen, type 111) with the navigation app's turn card, for the cluster ([CLUSTER-GUIDANCE.md](CLUSTER-GUIDANCE.md)): declared in /info with the Waze arrows on (1280 x 200, 292 x 46 mm, `initialURL maps:/car/instrumentcluster/instructioncard`, `altScreen` enabled in SETUP, as ChairPlay does), decrypted as the screen stream, every frame decoded with FFmpeg 2.8 (linked in when nbt_decoder's libraries are built), a changed frame read against recorded templates (`cp_alt_tpl.h`, `scripts/alt_card_templates.py`), the reading into `nav.state` (src=screen) once it stood 300 ms, never over the iPhone's own route guidance. Waze's "Rerouting" and "Proceed to route" (no distance: read with the distance's and the street's templates, a few letters off allowed) keep the card shown for as long as they stand, kept fresh; only an empty AltScreen clears it (owner 2026-12-19: the cluster went blank at each recalculation). An icon that matches none of ours (Waze's destination flag) still gives the card, as type -1: its distance and street with no arrow; when two readings in a row have one, the picture's luma is kept as `snapshots/alt-NN.pgm` (1280 x 200) in the package folder, the first free of 16 as nbt_decoder's `sn-NN.pgm`, to be made a known icon (owner 2026-12-19). Host tests `test_alt_card_host.c`, `test_alt_stream_host.c`; not car-tested |
| `cp_audio.c`, `cp_mic.c` | LPCM streams -> 48 kHz stereo -> media `input_multich_0` as source `f3` (8 channels, 44.1 kHz, since 2026-12-06; `input_stereo_1` / `f6` before); prompts on it too or, while another source plays, `input_stereo_3` over b8 (as for Android Auto); microphone `/output_multich_0` -> the iPhone |
| `cp_input.c` | Knob turns -> knob wheel, tilts -> knob x / y, push -> select, BACK -> back, media keys -> media HID, voice -> Siri, the steering wheel phone button (79) -> the telephony HID: hook switch while a call rings or is held, drop while one is dialled or active (`call ringing` / `call active` lines from the iPhone's CallStateUpdate in the log). `NBT_KNOB_INVERT=1` turns the wheel around. The turns go out as one report of their steps added up (at most 127 a report) and one rest report; while the iPhone has more than 4 event messages unanswered (`airplay_event_backlog`) they are held and added up, and sent once it has caught up or after 1 s (car 2026-12-19, build 906cf52: one report and one rest a step left the iPhone 129 messages behind in 7 s of fast turning, it stopped reading and ended the session); a key after turns sends the turns first (2026-12-19: one report and one rest a step before; host test `test_input_host.c`) |

## Debugging

Run by hand with native_service stopped (or `carplay.off`) and the iPhone plugged in:

```
LD_LIBRARY_PATH=/opt/sys/lib:/lib:/usr/lib ./nbt_carplay --stop-after STEP [--seconds N] [--pcap F] [--dump F] [--audio-dump D]
```

`--stop-after usb` (configuration, pipes, NCM interface up), `iap2` (CarPlayStartSession sent), `net` (the iPhone
connected to port 7000 over NCM), `airplay` (pairing done, screen stream set up), `video` (60 frames written); it ends
N seconds (default 15) later. `--pcap` writes every NCM frame (Wireshark), `--dump` the H.264 (ffplay), `--audio-dump`
one WAV per audio stream. `--fifo none` writes no picture; also `--no-audio`, `--no-mic`, `--knob-invert`.

`nbt_carplay_probe` (`src/carplay/nbt_carplay_probe.c`) tests single steps without a session: `acp` (the chip's
version, certificate and a test signature), `usb` (the iPhone's USB configurations), `usb carplay` (the same after
the vendor request), `lockdown`, `carkit`.

On a PC: `src/carplay/test_ncm_host.c` (two lwIP stacks over NTB16 in random pieces: neighbour discovery, 2 MB TCP
echo, UDP) and `src/carplay/test_airplay_host.c` with `scripts/carplay_test.py` (the iPhone's side of /info, pairing,
encrypted control, auth-setup, SETUP, screen frames, audio packets, event connection, timing, feedback, TEARDOWN).
`src/carplay/test_callplan_host.c` runs the call plan through the iPhone's call sequences (72 checks).
`src/carplay/test_bplist_host.c` checks the binary property lists alone (strings with emoji both ways, a count larger
than the data, references that expand without end); the build line is in its header.
`src/carplay/test_input_host.c` checks the knob reports made from the key lines (a tilt: the end of the axis, rest
80 ms later, nothing on the release; turns, push and BACK as before; the turns read together as one report, a key
after them sending them first, inverted); the build line is in its header. In `local/ht/run.sh` as `input`.
`src/carplay/test_location_host.c` checks the car's position: the files, every sentence and its checksum, the states, the
timing, dead reckoning on simulated drives. `src/carplay/test_iap2_location_host.c` plays the iPhone on each kind of iAP2
link: with the setting off every byte as before the feature, with it on the identification, requests, stops, one link
apart from the other, rejected identifications. `src/carplay/test_loc_feed_host.c` drives the files with a simulated car and counts the writes to the storage.
`src/carplay/test_usb_host.c` runs `cp_usb.c`'s transfers against a pretend usbdi (`test_usb_stub/`): the reads of a
full-speed link, a read that times out staying with the stack, odd completion statuses logged, `usb_close()`.
`src/carplay/test_tcpseq_host.c` checks which part of a multiplexor TCP segment is new (repeats, overlaps, gaps, wrap).
`src/idrive/test_dr_page_host.cpp` checks the page's lines. `src/idrive/test_vehicle_feed_host.cpp` and
`src/android_auto/knob/test_motion_feed_host.cpp` check the two files' writers.

## Notes

- Pairing keys: two RSA-2048, made once and kept (`carplay/pair-root-key.pem`, `pair-host-key.pem`). When one is missing,
  the plugin starts `nbt_keygen` as iDrive starts, on a new version before its 20 s on the splash screen; it makes both at
  once in the background, in about 11 s (car 2026-12-17; 59 s with Mbed TLS as it is, `scripts/mbedtls_fast_primes.py`).
  An iPhone plugged in sooner waits, not opened yet (`nbt_carplay`: `keys: waited ...`). Without `nbt_keygen`, or if it
  fails, `nbt_carplay` makes them while pairing, as before. Log: `/fs/ram3/nbt-keygen.log`.
- Full speed: when the iPhone does not start at high speed on the car's USB (slog: `EHCI - Error on Control Transfer`,
  `Get device descriptor failed 5`, then `CLASS_EnumerateDevice: bus 1, ... speed 0`), it runs at 12 Mbit/s on the
  companion controller. `nbt_carplay` says so (`usb: interface 1 is on a full-speed link ...`) and reads at most 4096
  bytes at a time there (see `usb_fs_read` in `cp_usb.h`). Whether the picture and sound keep up at that speed was not
  seen yet; high speed is what the iPhone should get. A cause outside the software (cable, the car's USB socket and
  its wiring, a hub) is the first thing to check when it keeps happening.
- The iPhone 15 Pro Max offers 4 USB configurations normally and 6 after the vendor request; 5 and 6 are the CarPlay
  ones.
- No AAC is offered to the iPhone (audio type 102 is left out): the sound comes as LPCM.
- `primaryInputDevice` is 3 (knob); xcertplay uses 1 (touch).
- Corners: unticked "Prefer rounded corners" (the default) sends `cornerMasks` true in the display's description and
  no safe area in its view area (the screen masks its own corners, the iPhone draws none: square corners); ticked,
  neither, with a full-screen safe area (the iPhone's rounded default, as before). The keys as ChairPlay (GPL-3.0,
  `display.corners`) sends them, written here again. The CarPlay log's `/info corners:` line says which.
  Unticked, nothing is added, as before. CarPlay only: Android Auto's service discovery here has no such field.
- `rightHandDrive` in /info follows the car's driving side (2026-12-03, not car-tested; before, always false): the
  dock goes to the driver's side. native_service decides the side before every session (`NBT_DRIVE_SIDE`, the package
  file `drive-side` with `left` / `right`, the car once its source is known, else left: see
  [CAR_INPUTS.md](CAR_INPUTS.md#drive-side-source)) and passes it as `NBT_DRIVE_SIDE`; the CarPlay log's `/info` line
  says which.
- AirPlay's timing clock (the NTP-like time in the timing answers and `/feedback`) runs on `CLOCK_MONOTONIC`, started
  at the wall clock's value, and so do the timed waits (USB transfers, lwIP, the wireless iAP2 tunnel): the car sets its
  wall clock while running (2026-12-03, not car-tested; before, `CLOCK_REALTIME`; as the GPL fork of this code did).
