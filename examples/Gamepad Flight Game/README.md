# Gamepad flight game

**What you'll learn:** joystick bindings on output controls, an Image View fed by a script, a Canvas Widget drawn from a text dataset, sound played through a second Audio source, and a Control Loop that launches the script for you.

**Prerequisites:** Serial Studio Pro or the 14-day trial, Python 3 with `numpy` and `pillow`, and a gamepad. The game also plays with the mouse.

An arcade flight game in orbit whose screen, instruments, sound and controls are a Serial Studio dashboard. A Python script plays the part of the device: it runs the game, renders the view out of the cockpit, synthesizes the sound and reports the aircraft's state. Serial Studio shows the picture, draws the instruments, plays the sound and sends your gamepad back to the script.

![The game on the Serial Studio dashboard](doc/screenshot.png)

![A frame rendered by the game](doc/cockpit.png)

## How it fits together

```
Gamepad ──► Output Panel ──► transmit() ──► UDP 9001 ──► flight_game.py
                                                              │
Image View, gauges, Canvas radar ◄── UDP 9000 ◄── JPEG + telemetry + sound
                                         │
                       frame parser ──► deviceWrite() ──► Audio source ──► speakers
```

| Dashboard piece | What it shows | Where it comes from |
|-----------------|---------------|---------------------|
| Cockpit View (Image View) | The picture out of the cockpit | JPEG frames, found in the byte stream by autodetect |
| Radar (Canvas Widget) | Gates, drones and asteroids around you, nose up | One text dataset that lists every contact |
| Attitude (Gyroscope) | Pitch, roll and yaw | Telemetry |
| Flight Instruments | Speed, compass, height above the planet, afterburner, altitude plot | Telemetry |
| Mission (Data Grid) | Score, gates, combo, time left, hull | Telemetry |
| Flight Controls (Output Panel) | Six sliders and two buttons | You |
| Game Sound (Audio source) | Nothing on the dashboard; it plays the sound | Samples the frame parser writes to it |

The joystick never talks to the game. It moves the sliders and presses the buttons in the Output Panel, and each control's `transmit()` function writes the command, the same one it writes when you drag it with the mouse.

## Usage

1. Install the two packages the game needs:

   ```bash
   pip install numpy pillow
   ```

2. Open Serial Studio and load `Gamepad Flight Game.ssproj`.
3. Click **Connect**. The project's Control Loop starts `flight_game.py`; the first time, Serial Studio asks whether this project may launch it.
4. The game opens on its title, with an autopilot flying the course behind it, so the dashboard is alive straight away.
5. Plug in or pair the gamepad, click **Joysticks** in the toolbar, and turn on **Joystick Control** (or press **Ctrl+Shift+J**). You do this once: the project has **Joystick Control on Connect** set, so after you have confirmed the gamepad this way, every later **Connect** turns it on for you.
6. Press **Fire** to start. **Menu** brings you back to the title.

### Sound

The project has a second source, **Game Sound**, that uses the Audio driver. The output device is a setting of your computer and is not stored in the project, so choose it once: select **Game Sound** in the Setup panel, pick an **Output Device**, and set its format to one channel (mono) at 44100 Hz. Leave normalization on. Serial Studio opens the input device as well, so the operating system may ask for microphone access; nothing the microphone picks up is shown.

If the output device runs at 48000 Hz, start the game with `--sound-rate 24000`. The game sends half the device's rate and the frame parser doubles it. A wrong rate plays at the wrong pitch with gaps. With no output device the game plays silently: the frame parser stops writing sound after five refused writes.

To run the game by hand, start it before you connect:

```bash
python3 flight_game.py
```

### Options

```
python3 flight_game.py                            # 960x540 at 30 FPS
python3 flight_game.py --width 640 --height 360   # lighter on a slow computer
python3 flight_game.py --fps 24 --quality 70      # lighter still
python3 flight_game.py --seed 7                   # another planet
python3 flight_game.py --no-audio                 # send no sound
python3 flight_game.py --sound-rate 24000         # for a 48000 Hz output device
python3 flight_game.py --snapshot out.png         # render one frame, no network
```

## Controls

| Control | Gamepad | Joystick binding | Sends |
|---------|---------|------------------|-------|
| Roll | Left stick, left and right | Left stick X, Position | `ROLL -100..100` |
| Pitch | Left stick, pull back to climb | Left stick Y, Position | `PITCH -100..100` |
| Rudder | Right stick, left and right | Right stick X, Position | `YAW -100..100` |
| Throttle | Right stick, up and down | Right stick Y, Rate, inverted | `THR 0..100` |
| Airbrake | Left trigger | Left trigger, Position | `BRAKE 0..100` |
| Afterburner | Right trigger | Right trigger, Position | `BOOST 0..100` |
| Fire, and start from the title | A (bottom face button) | A, Hold | `FIRE 1` and `FIRE 0` |
| Menu | Start | Start | `RESET` |

Throttle is the one **Rate** binding: the stick pushes the value and it stays where you leave it. The others are **Position** bindings that follow the stick and go back to rest when you let go.

The bindings use the standard gamepad layout, so they name the same stick, trigger or button on every gamepad Serial Studio recognizes. On a joystick it does not recognize as a gamepad, open **Joysticks**, click **Learn** next to each control and move the input you want. To fly with push-forward-to-climb, turn on **Invert** for Pitch.

## The game

- Fly through the amber gate. The next ones are blue, and the radar draws the course as a dashed line.
- Each gate is worth 100 points times your combo, and adds a few seconds to the clock. A missed gate resets the combo.
- Red drones are worth 150 points times your combo and 3 seconds. Hold **Fire** with one near the crosshair.
- A drone that has you in front of it fires red bolts at where you are heading. A bolt costs 12 hull, so change course when you see one coming. The radar shows bolts as amber dots.
- The afterburner makes you faster for as long as you hold it.
- Asteroids tumble across the course. Hitting one costs 12 to 32 hull, more for a bigger one. Shooting one is worth 50 points times your combo, or 25 for a small one. A big asteroid breaks into pieces that fly apart, and each piece can still hit you.
- A green repair cell near the course gives back 25 hull.
- Every 5 gates you enter the next sector, for 250 points times its number. Each sector has more and faster asteroids and drones that fire more often, and from sector 3 the gates move up and down.
- The gamepad rumbles when you hit something, when something explodes near you, when you take damage and when the game ends. This needs Joystick Control to be on.
- The game ends when the hull or the clock reaches zero. **Fire** then flies again and **Menu** goes back to the title.

## Frame format

Everything the game sends is one UDP byte stream to `127.0.0.1:9000`: a JPEG picture, then a telemetry frame, 30 times a second.

A telemetry frame is 27 comma-separated fields between two 4-byte markers:

```
A5 5A C3 3C  roll,pitch,heading,altitude,agl,airspeed,vspeed,throttle,boost,g,hull,score,gates,combo,time,state,gate_bearing,gate_distance,gate_height,x,y,fps,contacts,status,best,rumble,sound  3C C3 5A A5
```

The picture and the telemetry share the stream without a wrapper around the JPEG. The Image View looks for the JPEG signature on its own, and the frame parser only sees what sits between the two markers. The markers are 4 bytes long so that picture data does not imitate them, and the parser keeps the last good frame when a frame has the wrong number of fields.

`contacts` is the field the radar draws. It lists each gate (`g`), drone (`d`), repair cell (`p`), bolt (`b`) and asteroid (`a`) as an east and north offset from the aircraft in metres:

```
g0:-218:71|g1:-511:-482|g2:-569:-1075|d:110:1124|a:-340:95
```

`rumble` is `strength:milliseconds`, or `0.00:0` when nothing happened since the last frame. The frame parser passes it to the `joysticks.rumble` command with `apiCall`, which shakes Joystick 1. Serial Studio refuses the command while Joystick Control is off, and the parser ignores the refusal.

`sound` holds the samples made since the last frame: mono, 22050 Hz, 12 bits each, written as two characters from a 64-character alphabet. The alphabet leaves out `B`, `M` and `R`, so the text never contains `BM` or `RIFF`, which the Image View would take for the start of a bitmap or a WebP picture. The frame parser turns each pair back into a number between -1 and 1, doubles the rate, and calls `deviceWrite(text, 1)` with one sample per line. The Audio source plays what is written to it. Only the first 25 fields reach the dashboard.

Commands travel the other way as text lines to UDP port 9001, one per control, in the form the table above shows. Serial Studio sends a command only when a control changes, at most 20 times a second per control, so the game keeps the last value of each one.

## How the picture is made

The planet is a 2048 x 2048 height map built from filtered random noise that tiles in both directions, coloured as land, sea and cloud. Each screen column casts one ray across it and keeps the nearest ground that covers each pixel, the method flight games used before 3D graphics cards. The ground drops away with the square of the distance, faster toward the sides of the picture, so the horizon is the circular edge of a planet, and hills flatten out before they reach it. `numpy` does this for a whole strip of columns at once, and a few threads share the strips. The view is drawn level, then rotated by the bank angle and cropped.

An explosion is a few dozen particles (a flash, flame, sparks, then a little smoke), each painted with a soft textured brush.

## Troubleshooting

**The dashboard stays empty after Connect.** The script failed to start. Run `python3 flight_game.py` in a terminal to see why; a missing `numpy` or `pillow` is the usual cause.

**The picture is slow or stutters.** Lower the load with `--fps 24`, or a smaller `--width` and `--height`. The Frame Rate row in the Mission grid shows what the game reaches.

**The sliders move but the aircraft does not answer.** Something else holds UDP port 9001, often a second copy of the game. Stop it and reconnect.

**There is no sound.** Select the **Game Sound** source in the Setup panel and check that an output device is chosen, with one channel. Reconnect after changing it.

**The sound crackles or has gaps.** The output device's sample rate does not match. Set it to 44100 Hz, or start the game with `--sound-rate` set to half the device's rate.

**The gamepad does nothing.** Joystick Control is off until you have turned it on once with this gamepad, and again after you plug in a different one. Turn it on, and check the **Status** column in the Joysticks window.

**The gamepad does not rumble.** Click **Test Rumble** in the Joysticks window. If that shakes it, check that Joystick Control is on and that the gamepad is Joystick 1. Some gamepads have no rumble motor.

## Requirements

- Serial Studio Pro, or the trial: Image View, Canvas Widget, output controls, joystick control and the Audio driver are Pro features.
- Python 3.8 or later with `numpy` and `pillow`.
