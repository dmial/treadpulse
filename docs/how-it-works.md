# How it works inside

## Walks

A walk starts when the belt starts moving. It ends a few seconds after you press stop on the treadmill, if the treadmill reports it over Bluetooth (the Fitness Machine Status characteristic; the Merach W50 does). Otherwise it ends when the belt has stood still (or the treadmill has been out of reach) for more than 5 minutes. The treadmill's pause button, or any shorter stop, is a pause within the same walk. Starting again after a reported stop is a new walk, just as the treadmill starts a new workout.

A walk with less than a minute of walking (pauses don't count) is not kept: an accidental start or a quick try of the buttons leaves no trace in the board's memory, the cloud or the day's total, and the screen goes back to the previous walk.

Each walk is a folder in the board's memory:

```
/walks/0042_2026-11-10T0815Z/samples.csv    one line per second
/walks/0042_2026-11-10T0815Z/segments.csv   stretches at constant speed and incline
/walks/0042_2026-11-10T0815Z/summary.csv    written when the walk ends
/walks/0042_2026-11-10T0815Z/strap.bin      everything the heart rate strap sent
```

The folder name is the walk number and its start time in UTC. The number keeps growing across uploads and reflashes. If the board didn't know the time when the walk started, the date is replaced by `nodate` and a random tail: `0042_nodate_9f3a1c2e`. Such a walk waits for the clock before it uploads: once the board sets its clock, it works out the walk's times from the time since power-on, fills them into the three CSV files and renames the folder after the start, so the walk reaches the cloud dated. The time since power-on only dates a walk until the power goes: a walk from a power-on that never got the clock stays `nodate`, and uploads as it is after the next start.

**All times in the files are UTC**, e.g. `2026-11-10T08:15:23Z`. Only the clock on the screen uses the local time zone.

- **`summary.csv`**: number, start, end, walking time, distance, steps, average and top speed, top incline, elevation gain, average and top pulse, number of segments. The pulse counts only seconds when the belt moved; without a strap these columns are empty. The last column, `recovered`, is `yes` for a walk closed after a power loss.
- **`samples.csv`**: every second: time, state (`walk` / `pause` / `no_data`), walking time, speed, incline, distance, the treadmill's own counters, the pulse and the steps so far.
- **`segments.csv`**: how long you walked at each speed and incline, with average and top pulse. A new segment opens once speed or incline has held a new value for 3 seconds, so stepping 3.5 → 3.6 → 3.7 → 3.8 km/h with the buttons is one segment, not four.
- **`strap.bin`**: the strap's raw data, see [The strap's data](#the-straps-data).

The CSV files open in Numbers, Excel or anything that reads CSV.

## The remote

A tap on speed or incline opens the remote: a drawer over the ring and the chart, under the top row (the numbers it changes stay in view) and above the day strip. It holds the four walking modes, speed and incline up and down by the treadmill's own step (0.1 km/h and 1 % on the Merach W50), start (pause while walking, resume while paused) and stop. It closes by another tap on the numbers, a swipe down, a mode, start, resume or stop, and by itself 6 seconds after the last touch on it. A mode or start that wakes the treadmill leaves it open until the treadmill takes commands ([Waking the treadmill](#waking-the-treadmill)). A sideways swipe still switches the page, and a button sends its command only on a tap, never on a swipe that started on it.

Between walks the same four modes are start keys in the chart's place: a tap works as a mode in the drawer with the belt standing, and the key stays lit while that start is on its way (the treadmill waking or counting down), until the belt moves and the chart comes back. The chart stays after a walk while the pulse coming down is recorded, so the start keys show only once the walk is fully over.

The four modes start as `kWalkModes` in `src/user_config.h`. The settings page changes them: a tap picks one, its plus and minus move its speed by 0.1 km/h and its incline by 1 % to a whole one, within the ranges the treadmill reports. They are kept in flash (`modes` in the board's settings) 3 seconds after the last change, and the log shows them then: `[modes] 3.7 km/h 1 %, 4.7 km/h 11 %, ...`.

The commands go to the treadmill's Fitness Machine Control Point, one at a time, each after the treadmill answered the one before (`lib/ftms/ftms_control.*`):

- Before the first command the board asks for control; if the treadmill later answers "not permitted", it asks again and repeats the command.
- A mode with the belt standing (or paused) sends start, then waits for the belt to move (the W50 counts down about 3 seconds and starts at 1.0 km/h), then sets the mode's speed and incline. With the belt moving it only sets them. Stop works during the countdown too, and cancels the mode.
- Start with the belt standing sends start only: the treadmill sets off at its slowest (1.0 km/h on the W50) at the incline it has, 0 after a stop or pause.
- After a pause or stop the W50 ignores a start for 5–6 seconds, though it answers it "success" (measured from 1 % and 12 % incline: the incline barely matters). So from the tap on pause or stop until the treadmill is ready again, the modes, + and −, start and resume are dark; only stop stays lit. After a pause the treadmill says when it is ready (its training state turns to "manual mode"); after a stop it says nothing, and the board waits 7 seconds.
- A treadmill that reports its state shows a start it took within 1.2 seconds ("pre-workout" or "started"; the W50 in 0.2). A start answered without that is sent again, and one held back while the treadmill isn't ready waits, but only for 10 seconds after the tap: the belt never sets off long after it.
- Resume after a pause sends start, then brings back the speed and incline from before the pause (where the belt was heading, not the values it passed through while slowing down): the treadmill itself starts again at its slowest. This works for a pause from the treadmill's own remote too.
- One target at a time: an incline waits until the treadmill shows the speed sent before it (6 seconds at most), and the other way round. The W50 drops a new speed when an incline command follows at once.
- + and − count from what the treadmill shows. Only quick taps add up: a tap within 2 seconds of the last one counts from the target that tap sent, which the treadmill may not show yet.
- A command without an answer, and a refused stop, are sent again; after three failures in a row everything waiting is dropped. Control granted again after "not permitted" does not end the run, so a treadmill that keeps refusing is given up on too.

On connect the board reads which targets the treadmill accepts and its speed and incline ranges (Fitness Machine Feature, Supported Speed Range, Supported Inclination Range); targets it doesn't take stay dark, and values stay within its range. A treadmill without a control point shows the drawer all dark.

The remote was tested on the Merach W50 only, told by its Bluetooth name (`MRK-T25-...`); there it is on by itself. On any other treadmill the drawer stays dark unless `kRemoteOnOtherTreadmills` in `src/user_config.h` is `true`: the commands are standard FTMS, so they may well work, but that treadmill's quirks are unknown. The workarounds above for the W50 are harmless elsewhere, at most a little slower; the one exception, sending an unconfirmed start again, applies only to a treadmill that has already confirmed a start (the W50 always does). A stop from the screen is a stop like the treadmill's own: the walk ends once the treadmill reports it (see [Walks](#walks)). The board's log has a line for every command sent (`[ble] -> set speed 3.70 km/h`), for every refusal, and for what the treadmill reports back: its status (`[ble] status: target speed 3.70 km/h`) and its training state (`[ble] training: manual mode`).

### Waking the treadmill

The Merach W50 turns its Bluetooth off when it falls asleep, about 10 minutes after the last walk, so the commands above can't reach it. Its own radio remote still wakes it, and the board does it the remote's way (`lib/wake/`):

- With the treadmill asleep, start and the modes stay lit. A tap on one sends the remote's Play, which wakes the treadmill, and 2.5 seconds later Play again, which starts the belt: two presses on the remote do the same.
- Meanwhile the board searches for the treadmill without its usual pauses, and connects once the radio start is out: connecting holds the board up for about 2 seconds, and the start would wait behind it. Once the treadmill is connected and takes commands, about 6 seconds after the tap, a mode gets its speed and incline over Bluetooth. If the belt still stands 6 seconds after the radio start, that start did not take, and the board starts the belt over Bluetooth, as when the treadmill is awake.
- Until then the drawer stays open with the key tapped lit (a mode as the one the belt runs in, start framed). Another start or mode replaces it: the last tap counts. Stop calls it all off, and sends the remote's Stop if its start has gone out. The tap is dropped if the treadmill takes no commands within 40 seconds.
- Asleep means silent: neither connected nor advertising for 15 seconds. Out of touch for less (the board just restarted, the link just dropped), the treadmill may be awake with its belt moving, and Play would pause it; so start and the modes stay dark until it is back.

The remote doesn't connect to anything. Each press sends a burst of Bluetooth LE advertisements (non-connectable, company 0xFFFF) with 15 bytes: the button, a press counter, and a constant part rotated by a number sent along (`lib/radio_remote/`, recorded from the W50's remote with a Mac on 2026-12-06). The treadmill wakes only to the remote's own address (C6:A6:A5:A4:A3:A2 on that remote): sent from the board's own address it stayed asleep.

So the board first learns the remote: while it searches for the treadmill it hears every advertisement around, and one press of the remote nearby (the morning Play that wakes the treadmill is enough) gives it the remote's address, its advertisement and the counter. That is kept in flash (`radio` in the board's settings), so the board wakes the treadmill on its own from then on, across restarts; until then start and the modes stay dark while it sleeps. To wake it the board stops its search for a moment (the radio won't take another address while searching), takes the remote's address, and sends Play for 0.4 seconds with the next counter. What it sends is the remote press after which the treadmill came up, once it has seen one, with only the counter changed: a remote whose codes differ from the recorded ones (another batch) works too. Until then, and after such a press failed to wake it, it sends Play as recorded. The log shows every press heard (`[radio] heard Play/Pause #45 from c6:a6:a5:a4:a3:a2 ...`) and every press sent (`[radio] wake: Play/Pause #54 from the remote's address ...`, then `[radio] start: ...`); what the tap became shows as `[remote]` lines: `waking it for mode 3.7 km/h, 1 %`, `starting the belt by radio, 2500 ms after the tap`, `the treadmill takes commands 9 s after the tap, its belt moving: the radio start took`.

Tested on one W50 and its remote, 2026-12-06: the belt was moving 6 seconds after the tap, and the treadmill showed the mode's speed and incline 2–3 seconds later. Over Bluetooth alone, before the radio start, the belt took 12 seconds: the treadmill, just awake, answered its first command only on the second try and ignored the first start.

## Steps

The treadmill doesn't count steps, so the board estimates them from the belt speed: each second of walking adds a second's worth of steps at the current speed. Steps per minute follow a straight line in speed, set in `src/user_config.h`:

> steps per minute = `kStepsPerMinuteBase` + `kStepsPerMinutePerKmh` × speed in km/h

The walk's steps show under its timer, today's inside the ring, and each walk's go to `summary.csv` and `samples.csv`. If the treadmill link drops mid-walk, the gap is filled at the speed the treadmill shows once it is back.

The example values, 57 + 11.4 × speed, were measured on one walker, 187 cm tall: 99 steps a minute at 3.7 km/h, 111 at 4.7. Over 3.0–5.0 km/h the line was within 2 steps a minute of every count, and incline from 1 to 11 % made no difference. Your steps will differ (taller people take fewer, longer ones), so measure your own:

1. Fill in a table like this one, with the speeds and inclines you actually walk at. Leave out the cells you never use.

   | Incline \ speed, km/h | 3.0 | 3.5 | 4.0 | 4.5 | 5.0 |
   |---|---|---|---|---|---|
   | the lowest you use | | | | | |
   | in between | | | | | |
   | the steepest you use | | | | | |

2. After changing speed or incline, walk 30 seconds before counting, so the step settles.
3. Count for exactly one minute by a timer. Counting one foot and doubling is easier than counting every step.
4. Count the cells you walk at most three times, on different walks, and take the average: one count by hand is off by 2–3 steps.
5. If the rows come out alike, incline doesn't matter: fit one straight line through all the counts. Any spreadsheet does it (`INTERCEPT` and `SLOPE`, or a trend line on a chart): the intercept is `kStepsPerMinuteBase`, the slope is `kStepsPerMinutePerKmh`. If the rows differ by more than a few steps, fit the line to the incline you walk at most; the formula has no incline term.

Outside the measured speeds, such as the seconds of speeding up and slowing down, the estimate is rougher, but those seconds barely move a walk's total.

## The strap's data

Besides the pulse on screen, the board keeps everything the strap sends, as it arrives, in the walk's `strap.bin`:

- **Every heart rate notification:** the pulse, whether the strap touches the skin, and the beat-to-beat (RR) intervals, to the millisecond. Any Bluetooth strap sends these.
- **Polar's own measurements**, asked for on every connect (Polar H10): the **ECG**, 130 samples a second in microvolts, and the **accelerometer**, 50 samples a second on three axes, ±8 g. The board pairs with the strap first ("just works", no bond kept): over a plain link the H10 took the commands and stayed silent. A stream that stops for 15 seconds is started again, at most once a minute; the board never stands still waiting for the strap's answer.

The file starts a minute before the belt moves (between walks the board keeps the last minute in memory). Once the belt stops, by pause or by stop, it goes on for two minutes to catch the pulse coming down, and the status line says "recording pulse" with the time left: how long to stand still. Then it stops. In a pause that lasts longer it waits until the belt moves again and then takes up the minute before that too; after the walk it closes, sooner if the strap is off (no pulse for 10 seconds). Until then a finished walk is not complete: it is neither waiting for upload nor uploaded. The file notes when the belt stopped and moved again. For a clean recovery curve, keep the strap on and stand still on the belt until the countdown ends; the accelerometer shows whether you did.

Nothing is worked out of it on the board: the file holds the bytes as the strap sent them, so a better decoder later can still read all of it. `tools/strap_decode.py` turns it into CSV:

```
python3 tools/strap_decode.py walks/0042_2026-11-10T0815Z/strap.bin
```

It writes `pulse.csv`, `rr.csv`, `ecg.csv`, `acc.csv` and `notes.csv` next to the file and prints a summary: how many samples, their rate by the strap's clock, records lost. Every row has `uptime_ms`, the board's clock when the data arrived; `samples.csv` has the same clock in `uptime_s`, next to UTC time, which lines the two up. ECG and accelerometer rows also have `strap_ns`, the strap's own clock for each sample.

With a Polar H10 the file grows by about 2.7 MB an hour, nearly all of it ECG and accelerometer; the pulse and beat intervals take about 50 KB an hour. The per-second log keeps room for a 12-hour walk that `strap.bin` never takes, so on an empty board a walk gets about 2 hours of ECG and accelerometer. Past that they stop, with a note in the file, while the pulse, the beat intervals and the CSV files go on for the rest of the walk, 12 hours included.

The format (`lib/strap/strap_file.h`): the 8 bytes `STRAP`, 0, format version (1), 0; then one record after another, each a type (1 byte), the board's uptime in ms (4 bytes), the payload's length (2 bytes) and the payload, all little-endian. Types: 1 heart rate notification, 2 Polar data frame, 3 Polar control point reply, 16 the board's note (text: walk started, walk ended, strap connected with its battery level), 17 records lost because the board fell behind. A power loss can leave the last record cut short.

## History

Walk folders leave the board once they are uploaded, so the board also keeps a short line for every walk it has kept, in `/history.csv`, and never deletes it. It works without the cloud, and making room for a new walk deletes only walk folders, never the history. About 100 bytes a walk: years of walking take less than a megabyte.

Each line: start, end, walking time, steps, distance, elevation gain, walking seconds with a pulse, the same seconds by heart rate zone (below zone 1, then zones 1 to 5), average and top pulse, the daily goal at the time. The zones are counted with the borders in `src/user_config.h` on the day of the walk and stay as counted: after a new test moves the borders, older walks still show the zones they were walked in. The goal stays too: after you raise it, past days stay on goal or off it as they were. Without a strap the pulse columns are 0 and empty. Lines from before the goal column get the goal of the day the new firmware first starts, once.

A walk that ends before the board knows the time gets its line once the clock is set; if the power goes before that, it has none (just as it is missing from the day ring). A walk recovered after a power loss gets its line at the next power-on.

**The statistics page** (a sideways swipe on the dashboard) shows the 14 days before today from this history. A walk counts on the day it started, as on the day ring. Every number on top counts the same days, the full ones: the 14 before today, or fewer while the history is younger. Today, with the walk in progress, is on the dashboard instead: it splits the day ring by pulse, the way a bar is split here (without the strap, then zone by zone, each part's minutes outside the ring, none while there is only one part: it would repeat the centre). It joins the page once it is over, so a morning without a walk yet does not pull the numbers down. Before the clock is set there is no history for today, and the ring stays plain white. They are the average day (minutes and steps), its minutes by pulse zone and the days on goal ("7/14"); a day is on goal by the goal it was walked under, its last walk's. Under them, the days in a row on goal up to yesterday: over the whole history, not just these two weeks, so it can pass 14. Before the first full day the page says so instead of showing totals. Days before the history show no bar, a day without walking shows a dash. The dashboard comes back when the belt starts.

**Walks from before the history.** Their per-second logs are in the cloud, and a computer-side tool turns them into history lines with the same code the board runs:

1. Download each walk's `samples.csv` from the bucket into a folder per walk: `<dir>/0042_2026-11-10T0815Z/samples.csv`.
2. `pio run -e backfill && .pio/build/backfill/program history <dir> src/history_seed.h`
3. Flash the firmware. At power-on it adds the walks its history lacks (a walk starting within a minute of one already there is the same walk), so flashing it again changes nothing.

`src/history_seed.h` holds your walks, so git ignores it. Distance and walking time come from the replay, not from the log, so the lines match what the board would write today.

**Walk files written by an older firmware.** The same tool rewrites them as today's firmware would: `program rewrite <dir> <out dir>` replays each `samples.csv`, puts the replayed walking time, distance and steps into its columns (time, pulse, speed and incline stay as logged) and rebuilds `segments.csv` and `summary.csv`; walks with under a minute of walking are left out. The receiver never overwrites a file, so the rewritten files go to the bucket with `wrangler r2 object put`. This is how the walks of 2026-11-11 and 12 were fixed: the firmware before then counted the distance twice and wrote no steps.

## Uploads

Wi-Fi shares the radio with Bluetooth, so it stays off while you walk. The board goes online:

- at power-on, before it looks for the treadmill (at most 30 seconds of uploading; the rest waits until after the walk);
- after a walk, once it is complete (its after-walk pulse recorded) and at least a minute after it ended, so that starting again right away isn't held up by Wi-Fi;
- after a failed attempt, while no walk is going on: every minute while the clock is not set yet (without it the daily ring shows only walks since power-on), otherwise every 10 minutes.

Each time it tries to join the network twice, 10 seconds each, and writes to its log why the network refused. Meanwhile the screen says "Connecting to Wi-Fi…". When the attempt fails, the status line turns red while walks wait: `to upload: 1 · no Wi-Fi, retry 18:15` (or `upload failed` when the network was there but the receiver didn't take the files). Without a clock the time reads `in 1 min`; during a walk the retry time is left out, since the board waits for the walk to end.

A walk goes up file by file, the summary last. Once the receiver has confirmed all its files, the board deletes the walk. In the bucket, files keep the same paths: `walks/<walk>/<file>`. After the walks, the board sends its log (below).

About 9.9 MB of the board's memory is set aside for walks; an hour of walking takes about 250 KB of CSV, so roughly 40 hours fit, but only about 3 hours of a Polar strap's `strap.bin`. When memory runs short, starting a new walk first deletes the `strap.bin` of the oldest walks not uploaded yet, so that the new walk's per-second log has its room; those walks keep their CSV files and still upload. Only if even that is not enough does it delete the oldest walk that is not uploaded yet.

The receiver (`cloud/`) only accepts writes: nothing can be read back through it. It never overwrites a stored walk file: the same file again answers "already stored" (a retried upload), a different file under the same name is refused (409). The log is the one exception: each upload replaces `logs/board.txt`.

## The board's log

The board writes what happens to it, one line per event: power-on and what caused it, Wi-Fi attempts with the reason for a refusal and the signal strength, what Bluetooth was busy with when Wi-Fi went on, uploads, walks started and finished, treadmill and strap connections. Each line goes to the USB port, as before, and to `/log.txt` in the board's memory, starting with the time (UTC once the clock is set, time since power-on before that):

```
2026-11-13T12:14:31Z [net] going online (after a walk), 1 walk(s) to upload; Bluetooth: treadmill connected, strap not connected, scanning
2026-11-13T12:14:35Z [wifi] connected in 3850 ms, signal -71 dBm
```

So a failure is still there to read after the fact, without a computer listening at the time. Every time the board is online it sends the whole log to the bucket as `logs/board.txt`; a failed attempt shows up there after the next one that works. At 32 KB `/log.txt` becomes `/log.old`, so the log keeps the last 32–64 KB, a few weeks of events.

Reading it from the bucket: `npx wrangler r2 object get treadmill-walks/logs/board.txt --remote --file board.txt` (from `cloud/`).

## When things go wrong

**The treadmill link drops.** The treadmill reports running totals: distance and its own workout time. After reconnecting, the board fills the gap from those totals. Only the per-second detail of the gap is lost.

**The treadmill's totals read zero.** They do during a pause (and come back where they were when you resume) and after a stop (a new workout counts up from zero). The board takes a zero as "no reading", not as a reset, so distance never counts twice. The Merach W50 also sends, about once a walk, a single reading with speed, distance and time all at zero while the belt keeps moving; the board drops it. A real stop looks different: the speed drops to zero first, while distance and time still hold.

**The board loses power.** The per-second log and `strap.bin` are flushed every 10 seconds (the board's own notes in `strap.bin` at once), so at most 10 seconds are lost. At the next power-on the board finds walks without a summary and closes them: it replays the per-second log, rewrites the segments and writes a summary with `recovered` = `yes`. The walk ends at the last moment the belt moved, as if the board had waited out the 5 minutes; one with less than a minute of walking is deleted instead. A line cut in half by the power loss is skipped. The recovered walk is added to the history.

If the board restarts mid-walk while the treadmill keeps going, you get two walks: the recovered one and a new one.

## Code map

| Path | What it does |
|---|---|
| `lib/ftms/` | Parses treadmill data (FTMS); the remote's commands to the treadmill, one at a time. No Arduino dependencies |
| `lib/radio_remote/` | The Merach W50 radio remote's packets: which button, the press counter, building one. No Arduino dependencies |
| `lib/wake/` | A start or mode tapped while the treadmill sleeps: wake by radio, start by radio, finish over Bluetooth. No Arduino dependencies |
| `lib/heart_rate/` | Parses heart rate strap data (Heart Rate Measurement). No Arduino dependencies |
| `lib/strap/` | The strap's raw data: the `strap.bin` format, the queue in front of it, Polar's measurement commands (PMD). No Arduino dependencies |
| `lib/walk/` | Walking time, walks, segments, distance, elevation gain, pulse stats; the per-second log format and power-loss recovery. No Arduino dependencies |
| `lib/pulse/` | Heart rate zones, the hint to the next threshold, threshold beeps |
| `lib/day/` | Today's total and the walks on the day strip |
| `lib/archive/` | The history: one line per kept walk, read back and merged. No Arduino dependencies |
| `lib/stats/` | The last two weeks for the statistics page: days from the history, totals over them. No Arduino dependencies |
| `lib/screen/` | The dashboard (LVGL): layout, pulse chart, ring, day strip, the remote drawer; Geologica fonts (`tools/make_fonts.sh`). No Arduino dependencies: the same code renders on a computer (`pio run -e sim`) |
| `src/ble_link.*` | Bluetooth: scanning, connecting, subscribing, reconnecting (NimBLE) |
| `src/treadmill_link.*` | Treadmill link on top of `ble_link`; sends the remote's commands |
| `src/radio_remote_link.*` | The treadmill's own radio remote: learns it from one press, sends its Play to wake the treadmill and start the belt, and its Stop |
| `src/heart_rate_link.*` | Heart rate strap link on top of `ble_link`; starts a Polar strap's ECG and accelerometer and queues everything for `strap.bin` |
| `src/display.*` | The board's RGB panel and its link to LVGL |
| `src/touch.*` | The touch controller (GT911), polled over I2C, as LVGL's pointer |
| `src/storage.*` | The board's memory (LittleFS): walk logs, upload queue, day log, history |
| `src/backfill/` | Computer-side tool for walk logs downloaded from the cloud: history lines for the board, walk files rewritten as today's firmware writes them (`pio run -e backfill`) |
| `src/net.*` | Wi-Fi on for a session, then off |
| `src/uploader.*` | Uploads walks and the log over HTTPS |
| `src/board_log.*` | The board's log: to the USB port and to `/log.txt` in its memory |
| `src/clock_sync.*` | Time from NTP |
| `src/beeper.*` | Beeps through the speaker (I2S) |
| `src/board.h` | Board pins, from Freenove's examples |
| `src/secrets.example.h` | Template for `src/secrets.h`: Wi-Fi, receiver address and key |
| `src/user_config.example.h` | Template for `src/user_config.h`: daily goal, zones, thresholds, time zone, step formula |
| `partitions.csv` | Memory layout: two 3 MB firmware slots, ~9.9 MB for walks |
| `cloud/` | The receiver: a Cloudflare Worker that stores files in R2 |
| `tools/strap_decode.py` | Turns a walk's `strap.bin` into CSV files, on a computer |
| `test/` | Tests for `lib/`, run on a computer: `pio test -e native` |

Pinned versions: ESP32 Arduino core 3.2.0 (the one Freenove tests its examples with), Arduino_GFX 1.6.5, NimBLE-Arduino 2, LVGL 9.5.

The first firmware build recompiles the Arduino core with the options in `custom_sdkconfig` (`platformio.ini`): code runs from PSRAM, so writing walk logs doesn't make the screen flicker. PlatformIO shares core packages between projects: building another project without these options brings back the stock core, and the next build here recompiles it again.
