# TreadPulse

### Work while you walk? You need this.

Shows and records your treadmill walks and heart rate without a single tap: no squinting at the treadmill's own display, often tucked under the desk, and no phone app to open and connect to a heart rate strap. Step on and walk.

A big, glanceable second screen for your treadmill: walking time, a daily goal ring and live heart rate zones that beep when you cross your thresholds, and the belt started in one of your walking modes with a single tap. Works with any treadmill that speaks the standard Bluetooth fitness machine protocol (FTMS).

![TreadPulse during a walk](docs/images/walk.png)

## Features

- **This walk, in big digits.** Walking time runs only while the belt moves, with the steps under it ([estimated from the speed](docs/how-it-works.md#steps)). Speed and incline next to it.
- **Start in one tap.** Between walks the chart's place holds four keys, one per walking mode, its speed over its incline: a tap starts the belt in that mode (a sleeping treadmill is woken first), and the key stays lit until the belt moves. You set the four modes on the settings page.
- **A remote on the screen.** Tap speed or incline: a drawer opens over the chart with your four walking modes (one tap starts the belt in a mode, or switches to it mid-walk), speed and incline up and down, start, pause and stop. Resume brings back the speed and incline from before the pause. Asleep, the treadmill is woken and its belt started the way its own radio remote does it, so start and the modes work then too: the key you tapped stays lit in the open drawer until the treadmill is up, a few seconds (the board learns the remote from one press nearby). The numbers you change stay in view, and the drawer closes by itself a few seconds after your last tap. Tested on the Merach W50 only, where it is on by itself; on another treadmill that takes FTMS commands, turn it on with `kRemoteOnOtherTreadmills` in `src/user_config.h`.
- **Daily goal ring.** Minutes walked today out of your goal, and today's steps. The ring is split by pulse, like a day's bar on the two-week page: walking without the strap striped, then the pulse under zone 1 in dark teal (the stripes share it: without the strap the pulse is almost always that low), then each zone in its color, with its minutes outside the ring (a day with only one of them leaves it to the count in the centre). The gray remainder, still to walk to the goal, has its minutes outside too. Past the goal the ring holds the whole day, and each lap over the goal is a thin white arc inside it. Tap the ring to count in hours and minutes ("1h 23m") instead.
- **Heart rate zones.** The pulse is colored by zone, with how far you are from the next threshold.
- **Pulse chart of the walk** over the five zones as bands, the zone you are in now brighter, with your two thresholds named and the other zone borders dashed. The chart spans zones 1 to 5 only: a pulse under or over them runs as dots along the edge. Beside the bands, this walk's time in zone 1 and in each zone above it that the walk has reached. Plus where your pulse sat over the last 5 minutes. After a walk its chart and zone times stay, grey, while the pulse coming down is recorded, then give way to the start keys; the walk's time and steps stay until the next walk, after a restart too, while the pulse number still follows the strap.
- **Beeps** when the pulse crosses a threshold, and when the treadmill link drops mid-walk.
- **Celebrations:** a greeting at the day's first walk and a party with a tune when you reach the goal, over the whole screen. Either a garden of the last two weeks, a flower for each day on goal, where the morning's seed blooms at the goal, or a pixel game, a level a day; by default they take turns day by day. A tap ends one early.
- **Day strip:** when you walked today, with each walk's minutes over it.
- **The last two weeks:** swipe sideways for a bar per day before today, split by pulse (striped where you walked without the strap, dark teal under zone 1), with weeks set apart, your average day in minutes and steps, the days on goal and in a row, and the average day's minutes in zones 1 to 5. The history stays on the board, so this works without the cloud; the dashboard comes back when the belt starts.
- **Every walk logged:** per-second data, segments at constant speed and incline, a summary. Uploaded to your own cloud storage as CSV; one line per walk also stays on the board for good. A walk under a minute (an accidental start) leaves no trace.
- **Everything the strap sends, kept raw:** every beat-to-beat interval, and from a Polar H10 its ECG and accelerometer too, from a minute before the walk until the strap comes off after it (two minutes at most), while the pulse comes down. Nothing is worked out of it on the board; a script turns the file into CSV for whatever analysis comes later.
- **No stale numbers:** grey means no fresh data from the treadmill or the strap.

| Above the interval threshold | Daily goal met, in hours and minutes | After the walk |
|---|---|---|
| ![Pulse above the interval threshold](docs/images/interval.png) | ![Daily goal met: the whole day split by pulse, a white arc for the minutes over, today's total as 2h 31m](docs/images/goal-met.png) | ![After the walk with the treadmill off: the start keys dark, two walks waiting for upload](docs/images/after-walk.png) |

**Between walks, the start keys.** One tap starts the belt in that mode; the key stays lit until the belt moves.

![Between walks: four start keys in the chart's place, each with its speed over its incline](docs/images/start.png)

**Tap speed or incline for the remote.** The mode the belt runs in is framed; buttons that do nothing right now (speed and incline with the belt standing) are dark. Apart from the start keys the dashboard sends no command: a tap there only opens the drawer, and a swipe never presses a button.

![The remote drawer over a walk: four walking modes, speed and incline up and down, pause and stop](docs/images/remote.png)

**Swipe sideways for the last two weeks.** One bar for each of the 14 days before today: the striped part is walking without the strap, the dark teal above it a pulse under zone 1 (measured, but not yet a training load), then the pulse zones, with the minutes of each zone inside when they fit. Today is on the ring and joins the page tomorrow. On top, over the same 14 days: your average day in minutes and steps, how many of them reached the goal and how many in a row up to yesterday, and how many minutes of the average day fall into zones 1 to 5, the whole training load.

![The last two weeks: a bar per day split by pulse zone, the average day and the days on goal](docs/images/two-weeks.png)

**Swipe once more for the settings.** On the left your four walking modes: tap one, then change its speed by 0.1 km/h and its incline by 1 % with the plus and minus under them. They stay on the board, and the start keys and the remote follow at once. On the right the celebrations: a greeting at the day's first walk and a party at the goal, as a garden or a pixel game (taking turns day by day, or always one), and two keys that play them now.

![The settings page: four walking modes with plus and minus for the one picked, and the celebrations' theme](docs/images/settings.png)

<sub>Screens rendered by the built-in simulator with the example settings and made-up walks.</sub>

## Hardware

| Part | What to get |
|---|---|
| Display board | [Freenove ESP32-S3 Display 5″](https://store.freenove.com/products/fnk0115) (FNK0115, [docs](https://docs.freenove.com/projects/fnk0115/en/latest/)): 800×480 screen, ESP32-S3, speaker. |
| Treadmill | Any with Bluetooth [FTMS](https://www.bluetooth.com/specifications/specs/fitness-machine-service-1-0/). Look for it in the specs; treadmills that work with apps like Zwift or Kinomap usually have it. Tested on the [Merach W50](https://merachfit.eu/products/merach-w50-treadmill). |
| Heart rate strap (optional) | Any Bluetooth chest strap, e.g. [Polar H10](https://www.polar.com/en/sensors/h10-heart-rate-sensor), which also streams its ECG and accelerometer. |
| Power | Any USB-C phone charger. |
| Desk stand (optional) | Print it: two parts, about 95 g of PLA, plus four 3 × 14 mm screws. [See it in 3D](https://dmial.github.io/treadpulse/enclosure/viewer.html); files, print settings and assembly in [enclosure](enclosure/). |

![The desk stand: the display in a printed frame, tilted back on a wedge](docs/images/stand-front.png)

<sub>The desk stand, rendered from its [3D model](https://dmial.github.io/treadpulse/enclosure/viewer.html).</sub>

## How it works

- **Bluetooth in.** The board connects to the first treadmill and the first heart rate strap it finds. Nothing to pair.
- **No SD card.** Walks are written to the board's own memory: about 40 hours of walking fit, which is plenty when walks upload after each one. A Polar strap's ECG and accelerometer take more: about 2 hours of them per walk, while its pulse and the walk's own log go on for the whole of even a 12-hour walk.
- **Wi-Fi only between walks**, because it shares the radio with Bluetooth: at power-on and after each walk, to set the clock and upload walks.
- **Your own cloud, optional.** A tiny Cloudflare Worker stores walk files in your R2 bucket. The free tier (10 GB) is plenty: a year of hour-long daily walks is about 90 MB, or about 1.1 GB with a Polar strap's full data.

| Without | You lose |
|---|---|
| Heart rate strap | Pulse, zones, chart and beeps. Time, speed and incline still work. |
| Wi-Fi | The clock. The daily ring counts only walks since power-on, and the day strip stays empty. |
| Cloud receiver | Your walk logs. They stay on the board, where the oldest is dropped when memory runs out. |

## Build your own

1. Install [PlatformIO](https://platformio.org/install/ide?install=vscode): the VS Code extension, or `brew install platformio` for the command line.
2. Get the code:

   ```bash
   git clone https://github.com/dmial/treadpulse.git && cd treadpulse
   ```

3. Make your two personal files from the templates. Git ignores them, so your data stays on your computer.

   ```bash
   cp src/secrets.example.h src/secrets.h
   cp src/user_config.example.h src/user_config.h
   ```

   - `src/secrets.h`: Wi-Fi name and password (2.4 GHz networks only), plus the cloud receiver's address and key (leave them empty for now).
   - `src/user_config.h`: your heart rate zones and two thresholds, daily goal, time zone, step formula, and the four walking modes to start with.

4. Connect the board by USB-C and flash it:

   ```bash
   pio run -e freenove_s3_5in -t upload
   ```

   The first build takes several minutes: PlatformIO downloads ESP-IDF and recompiles the Arduino core, which keeps the screen from flickering while walks are written. If the computer doesn't see the board, install the [CH340 driver](https://github.com/Freenove/Freenove_ESP32_S3_Display_FNK0115/tree/main/CH340).

5. Close the treadmill's phone app (a treadmill takes one Bluetooth connection at a time), put on the strap and start walking.

To change a setting, edit the file and flash again. Flashing keeps the walks that are not uploaded yet. The walking modes and the celebrations change on the screen's settings page instead, no flashing; what you set there stays on the board.

### Cloud receiver (optional)

Needs [Node.js](https://nodejs.org/) and a free Cloudflare account. In the `cloud` folder:

```bash
cd cloud && npm install
```

```bash
npx wrangler login
```

```bash
npx wrangler r2 bucket create treadmill-walks
```

```bash
npx wrangler deploy
```

`deploy` prints the receiver's address, like `https://treadmill-upload.<you>.workers.dev`. Make up a key (`openssl rand -hex 32`) and give it to the receiver; it asks for the value:

```bash
npx wrangler secret put UPLOAD_TOKEN
```

Put the address and the same key into `src/secrets.h` (`kUploadUrl`, `kUploadToken`) and flash again. Walks show up in the Cloudflare dashboard under R2 → `treadmill-walks`. The receiver can only write, so the key inside the firmware can't read your data back.

### Without a board

```bash
pio run -e sim && mkdir -p screens && .pio/build/sim/program screens
```

renders the screens above into BMP files in `screens/` (needs `src/user_config.h`). `pio test -e native` runs the tests.

## Troubleshooting

- **Time, speed and incline are grey.** The board doesn't see the treadmill. Close the treadmill's app on your phone.
- **Dashes instead of the pulse.** The strap only wakes up when worn: wet the electrodes and put it on.
- **`to upload` doesn't go down.** In red it says why: `no Wi-Fi` or `upload failed`, and when the board tries again. Check the Wi-Fi (2.4 GHz) and the receiver's address and key in `src/secrets.h`. The board keeps its own log and sends it to the bucket as `logs/board.txt` whenever it gets online; look for `[wifi]` and `[upload]` lines. Live, over USB: `pio device monitor -e freenove_s3_5in`. Opening it restarts the board, so don't do it mid-walk.
- **No clock.** The board hasn't reached the internet since power-on.

More on walk files, uploads, power loss and the code: [how it works inside](docs/how-it-works.md).

## License

[MIT](LICENSE). The Geologica font in `lib/screen/fonts/` is under the [SIL Open Font License 1.1](lib/screen/fonts/OFL.txt).
