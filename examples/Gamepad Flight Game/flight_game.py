#!/usr/bin/env python3
"""
Gamepad Flight Game for Serial Studio

An arcade flight game in orbit whose screen, instruments, sound and controls are a
Serial Studio dashboard. This script is the "device": it runs the game,
renders the view out of the cockpit, synthesizes the sound and reports the
aircraft's state. Serial Studio shows the picture in an Image View, the state
in gauges and a Canvas radar, plays the sound through an Audio source, and
sends the gamepad back through an Output Panel.

Everything the game sends goes to 127.0.0.1:9000 over UDP as one byte stream:
  - JPEG frames (raw bytes, autodetected by the Image View widget)
  - Telemetry frames: A5 5A C3 3C + 26 comma-separated fields + 3C C3 5A A5

The last telemetry field carries the sound: 22050 Hz mono, 12 bits a sample,
two text characters per sample. The project's frame parser unpacks it, doubles
the rate to 44100 Hz and writes it to the Audio source.

Commands arrive on UDP port 9001 as text lines, one per output control:
  ROLL -100..100     PITCH -100..100    YAW -100..100
  THR 0..100         BOOST 0..100       BRAKE 0..100
  FIRE 0|1           RESET

Usage:
  python3 flight_game.py                 # 960x540 at 30 FPS
  python3 flight_game.py --width 640 --height 360
  python3 flight_game.py --fps 24 --quality 70
  python3 flight_game.py --seed 7        # another planet
  python3 flight_game.py --no-audio
  python3 flight_game.py --sound-rate 24000   # for a 48 kHz audio output
  python3 flight_game.py --snapshot out.png   # render one frame, no network

Dependencies:
  pip install numpy pillow
"""

import sys

# Force UTF-8 console output: Windows defaults to cp1252.
for _stream in (sys.stdout, sys.stderr):
    try:
        _stream.reconfigure(encoding="utf-8")
    except (AttributeError, ValueError):
        pass

import argparse
import io
import math
import os
import socket
import time
from concurrent.futures import ThreadPoolExecutor

try:
    import numpy as np
    from PIL import Image, ImageDraw, ImageFont
except ImportError:
    print("This game needs numpy and Pillow:  pip install numpy pillow")
    sys.exit(1)

# ------------------------------------------------------------------------------
# Wire format
# ------------------------------------------------------------------------------

FRAME_START = bytes.fromhex("A55AC33C")
FRAME_END = bytes.fromhex("3CC35AA5")
CHUNK_SIZE = 8192

# The first pass of the loop times no frame at all, so the frame rate is sent
# empty until this many frames have been timed, and starts from their average.
FPS_SETTLE_FRAMES = 15

# 64 symbols for the sound field. No "B", "M" or "R": the Image View would take
# "BM" or "RIFF" in the stream for the start of a bitmap or a WebP picture.
SOUND_ALPHABET = "0123456789abcdefghijklmnopqrstuvwxyzACDEFGHIJKLNOPQSTUVWXYZ!#$%&"
SOUND_RATE = 22050

# ------------------------------------------------------------------------------
# World
# ------------------------------------------------------------------------------

MAP_SIZE = 2048
CELL = 4.0
PEAK = 1000.0
SEA = 0.24
CEILING = 1600.0
FLOOR = 150.0

# The planet is the height map seen from far above, bent over a sphere. Its
# edge is drawn as a circle PLANET_DISC focal lengths in radius.
PLANET_SHRINK = 10.0
PLANET_RADIUS = 9400.0
PLANET_RELIEF = 0.18
PLANET_DISC = 2.0

# ------------------------------------------------------------------------------
# Game rules
# ------------------------------------------------------------------------------

MENU, FLYING, GAME_OVER = 0, 1, 2
STATE_NAMES = ("MENU", "FLYING", "GAME OVER")

START_TIME = 60.0
GATE_RADIUS = 46.0
DRONE_RADIUS = 13.0
GUN_RANGE = 1200.0
BOLT_SPEED = 300.0
BOLT_REACH = 11.0

AMBER = (255, 214, 64)
CYAN = (80, 200, 235)
RED = (224, 54, 46)
GREEN = (120, 255, 150)
WHITE = (255, 255, 255)


def clamp(v, lo, hi):
    return lo if v < lo else hi if v > hi else v


def wrap180(deg):
    return (deg + 180.0) % 360.0 - 180.0


# ------------------------------------------------------------------------------
# Terrain
# ------------------------------------------------------------------------------


class Terrain:
    """A tileable height map and the colour of the planet it makes, clouds included."""

    def __init__(self, seed):
        n = MAP_SIZE
        rng = np.random.default_rng(seed)

        base = self._noise(rng, n, 2.35)
        crest = 1.0 - np.abs(2.0 * self._noise(rng, n, 2.05) - 1.0)
        h = base**1.25 * (0.35 + 0.65 * crest**1.4)
        h = (h - h.min()) / (h.max() - h.min())
        land = np.maximum(h, SEA)

        self.water = h < SEA
        self.height = (land * PEAK).astype(np.float32)
        near = self._bake_colors(h, land, rng)
        far = near.reshape(n // 4, 4, n // 4, 4, 3).mean(axis=(1, 3))
        far = far.repeat(4, axis=0).repeat(4, axis=1)

        cover = np.clip((self._noise(rng, n, 2.0) - 0.52) / 0.16, 0.0, 1.0)[..., None]
        planet = far * (1.0 - 0.9 * cover) + np.array([246, 248, 252]) * 0.9 * cover
        self.color = planet.astype(np.uint8)

    @staticmethod
    def _noise(rng, n, falloff):
        """Tileable fractal noise in 0..1, from a filtered random spectrum."""
        fx = np.fft.fftfreq(n)[:, None]
        fy = np.fft.fftfreq(n)[None, :]
        freq = np.hypot(fx, fy)
        freq[0, 0] = 1.0
        spectrum = rng.normal(size=(n, n)) + 1j * rng.normal(size=(n, n))
        spectrum /= freq**falloff
        spectrum[0, 0] = 0.0
        field = np.fft.ifft2(spectrum).real
        return (field - field.min()) / (field.max() - field.min())

    def _bake_colors(self, h, land, rng):
        stops = np.array([SEA, SEA + 0.02, 0.34, 0.48, 0.60, 0.72, 1.0])
        ramp = np.array(
            [
                [206, 190, 140],
                [140, 164, 84],
                [88, 142, 60],
                [52, 104, 54],
                [104, 112, 76],
                [176, 174, 170],
                [250, 251, 255],
            ],
            dtype=np.float32,
        )
        rgb = np.stack([np.interp(land, stops, ramp[:, c]) for c in range(3)], axis=-1)

        dzdx = (
            (np.roll(land, -1, axis=1) - np.roll(land, 1, axis=1)) * PEAK / (2 * CELL)
        )
        dzdy = (
            (np.roll(land, -1, axis=0) - np.roll(land, 1, axis=0)) * PEAK / (2 * CELL)
        )
        slope = np.sqrt(dzdx**2 + dzdy**2)
        cliff = np.clip((slope - 0.55) / 0.5, 0.0, 1.0)[..., None]
        rgb = rgb * (1 - cliff) + np.array([122, 108, 96], dtype=np.float32) * cliff

        sun = np.array([-0.55, 0.45, 0.70])
        sun /= np.linalg.norm(sun)
        light = (-dzdx * sun[0] - dzdy * sun[1] + sun[2]) / np.sqrt(slope**2 + 1.0)
        shade = np.clip(0.30 + 1.0 * light, 0.28, 1.35)

        grain = 1.0 + rng.uniform(-0.07, 0.07, size=land.shape)
        rgb *= (shade * grain)[..., None]

        depth = np.clip((SEA - h) / SEA, 0.0, 1.0)
        sea = np.stack([30 - 14 * depth, 104 - 50 * depth, 158 - 50 * depth], axis=-1)
        sea *= (1.0 + rng.uniform(-0.04, 0.04, size=land.shape))[..., None]
        rgb = np.where(self.water[..., None], sea, rgb)
        return np.clip(rgb, 0, 255).astype(np.uint8)


# ------------------------------------------------------------------------------
# Renderer
# ------------------------------------------------------------------------------


class Renderer:
    """
    Voxel-space renderer.

    Each screen column casts one ray across the height map and keeps the
    nearest ground that covers each pixel. The ground falls away with the
    square of the distance, faster toward the sides of the picture, so the
    horizon is the circular edge of a planet. Hills flatten out before they
    reach that edge, which keeps it smooth.
    The view is drawn level, a little larger than the picture, then rotated by
    the bank angle and cropped, so the corners never show. Columns are
    independent, so the picture is drawn in vertical strips on a few threads.
    """

    DEPTHS = 240
    NEAR = 7.0
    FAR = 5200.0
    AIRGLOW = np.array([96, 160, 255], dtype=np.float32)
    SUN_BEARING = math.radians(128.0)
    SUN_HEIGHT = 0.42

    def __init__(self, terrain, width, height):
        self.terrain = terrain
        self.w = width
        self.h = height
        self.ui = height / 270.0
        self.fw = width
        self.fh = height

        k = np.arange(self.DEPTHS) / (self.DEPTHS - 1)
        self.z = (self.NEAR * (self.FAR / self.NEAR) ** k).astype(np.float32)
        haze = np.clip((self.z - 700.0) / 2900.0, 0.0, 1.0) * 0.82
        self.haze = (haze * 256).astype(np.uint16)

        rng = np.random.default_rng(11)
        v = rng.normal(size=(1100, 3))
        self.stars = (v / np.linalg.norm(v, axis=1)[:, None]).astype(np.float32)
        glow = (rng.uniform(size=1100) ** 3 * 190 + 60)[:, None]
        tint = 1.0 + rng.uniform(-0.12, 0.12, size=(1100, 3))
        self.star_rgb = np.clip(glow * tint, 0, 255).astype(np.uint8)
        self.puffs = self._puff_textures(rng)
        self.rock_tex = self._rock_textures(rng)

        workers = max(1, min(4, os.cpu_count() or 1))
        self.pool = ThreadPoolExecutor(max_workers=workers)
        self.strips = workers
        self.fonts = {}
        self.labels = {}
        self.focal = 1.0
        self.horizon = 0.0
        self.frame = None
        self.zbuf = None
        self.sky = None
        self.cam = None

    @staticmethod
    def _puff_textures(rng):
        """Soft, lumpy blobs: the brush every flame and smoke particle is painted with."""
        size = 64
        ax = (np.arange(size) - (size - 1) / 2) / (size / 2)
        falloff = np.clip(1.0 - np.hypot(ax[:, None], ax[None, :]), 0.0, 1.0) ** 0.8
        puffs = []
        for _ in range(6):
            coarse = Image.fromarray((rng.uniform(size=(7, 7)) * 255).astype(np.uint8))
            lumps = (
                np.asarray(coarse.resize((size, size), Image.BICUBIC), dtype=np.float32)
                / 255
            )
            puffs.append(
                (falloff * (0.35 + 0.95 * lumps)).clip(0, 1).astype(np.float32)
            )

        return puffs

    @staticmethod
    def _rock_textures(rng):
        """
        Asteroid bodies as height fields: an uneven outline, a lumpy dome and a
        few craters. Each one is kept as a surface normal per pixel, how light
        the dust is there, and where the body ends, so the sun can light it from
        any side while it tumbles.
        """
        size = 96
        ax = (np.arange(size) - (size - 1) / 2) / (size / 2)
        xx, yy = np.meshgrid(ax, ax)
        rad = np.hypot(xx, yy)
        ang = np.arctan2(yy, xx)

        def noise(cells):
            coarse = Image.fromarray(
                (rng.uniform(size=(cells, cells)) * 255).astype(np.uint8)
            )
            grid = coarse.resize((size, size), Image.BICUBIC)
            return np.asarray(grid, dtype=np.float32) / 255 - 0.5

        rocks = []
        for _ in range(8):
            edge = np.full_like(rad, 0.76)
            for k in range(2, 7):
                wave = np.cos(k * ang + rng.uniform(0, 2 * math.pi))
                edge += rng.uniform(0.03, 0.12) / (k - 1) * wave

            body = np.clip(1.0 - (rad / edge) ** 2, 0.0, None)
            height = np.sqrt(body) * edge + 0.26 * noise(6) + 0.09 * noise(20)
            for _ in range(int(rng.integers(4, 10))):
                cx, cy = rng.uniform(-0.5, 0.5, size=2)
                cr = rng.uniform(0.07, 0.24)
                d = np.hypot(xx - cx, yy - cy) / cr
                height -= 0.55 * cr * np.clip(1.0 - d * d, 0.0, 1.0)
                height += 0.16 * cr * np.exp(-(((d - 1.0) / 0.2) ** 2))

            gy, gx = np.gradient(height, ax[1] - ax[0])
            normal = np.dstack((-gx, -gy, np.ones_like(gx)))
            normal /= np.linalg.norm(normal, axis=2, keepdims=True)
            dust = 0.82 + 0.5 * noise(12) + 0.25 * noise(30)
            rocks.append(
                (normal.astype(np.float32), dust.astype(np.float32), rad < edge)
            )

        return rocks

    def font(self, size):
        size = max(8, int(round(size * self.ui)))
        if size not in self.fonts:
            try:
                self.fonts[size] = ImageFont.load_default(size=size)
            except TypeError:
                self.fonts[size] = ImageFont.load_default()

        return self.fonts[size]

    def label(self, img, pos, text, fill, size=13, anchor="la"):
        """Outlined text. Rendered once per string, because outlining is the slow part."""
        key = (text, fill, size)
        tile = self.labels.get(key)
        if tile is None:
            if len(self.labels) > 400:
                self.labels.clear()

            font = self.font(size)
            stroke = max(1, int(round(1.6 * self.ui)))
            pad = stroke + 1
            box = font.getbbox(text, stroke_width=stroke)
            tile = Image.new(
                "RGBA", (box[2] - box[0] + 2 * pad, box[3] - box[1] + 2 * pad)
            )
            ImageDraw.Draw(tile).text(
                (pad - box[0], pad - box[1]),
                text,
                fill=fill,
                font=font,
                stroke_width=stroke,
                stroke_fill=(0, 0, 0),
            )
            self.labels[key] = tile

        x, y = pos
        if anchor[0] == "m":
            x -= tile.width / 2
        elif anchor[0] == "r":
            x -= tile.width

        if anchor[1] == "m":
            y -= tile.height / 2

        img.paste(tile, (int(x), int(y)), tile)

    # -- terrain ---------------------------------------------------------------

    def planet_pass(self, cam, fov_deg, roll):
        """Draws the part of the level view that survives the bank rotation and the crop."""
        x, y, alt, heading, pitch = cam
        cr, sr = abs(math.cos(roll)), abs(math.sin(roll))
        fw = self.fw = (int(math.ceil(self.w * cr + self.h * sr)) + 5) & ~1
        fh = self.fh = (int(math.ceil(self.w * sr + self.h * cr)) + 5) & ~1
        focal = (self.w * 0.5) / math.tan(math.radians(fov_deg) * 0.5)
        horizon = fh * 0.5 + focal * math.tan(pitch)
        fwd = (math.sin(heading), math.cos(heading))
        right = (math.cos(heading), -math.sin(heading))

        self.frame = np.empty((fh, fw, 3), dtype=np.uint8)
        self.zbuf = np.empty((fh, fw), dtype=np.float32)
        self.sky = np.empty((fh, fw), dtype=bool)
        self.focal = focal
        self.horizon = horizon
        self.cam = (x, y, alt, fwd, right)

        eye = (x / PLANET_SHRINK, y / PLANET_SHRINK, 640.0 + alt * 0.1)
        edges = np.linspace(0, fw, self.strips + 1).astype(int)
        jobs = [(int(a), int(b), eye) for a, b in zip(edges[:-1], edges[1:])]
        list(self.pool.map(self._strip, jobs))
        self._stars()
        self._sun()
        return self.frame

    def _strip(self, job):
        c0, c1, eye = job
        n = MAP_SIZE
        d = self.DEPTHS
        fw, fh = self.fw, self.fh
        focal, horizon = self.focal, self.horizon
        fwd, right = self.cam[3], self.cam[4]
        z = self.z
        cols = np.arange(c0, c1)
        width = c1 - c0
        local = np.arange(width)

        u = ((cols - fw * 0.5 + 0.5) / focal).astype(np.float32)
        dir_x = fwd[0] + u * right[0]
        dir_y = fwd[1] + u * right[1]
        gx = (eye[0] + z[:, None] * dir_x[None, :]) / CELL
        gy = (eye[1] + z[:, None] * dir_y[None, :]) / CELL
        ix = np.floor(gx).astype(np.int32) & (n - 1)
        iy = np.floor(gy).astype(np.int32) & (n - 1)

        dip = math.sqrt(2.0 * eye[2] / PLANET_RADIUS)
        side = np.minimum(u * u, 0.96 * PLANET_DISC**2)
        edge = dip + PLANET_DISC - np.sqrt(PLANET_DISC**2 - side)
        bend = (edge / dip) ** 2
        reach = math.sqrt(2.0 * eye[2] * PLANET_RADIUS) / np.sqrt(bend)
        relief = np.clip(2.0 - 2.5 * z[:, None] / reach[None, :], 0.0, 1.0)
        ground = self.terrain.height[iy, ix] * (PLANET_RELIEF * relief)
        ground -= (z * z)[:, None] * bend[None, :] / (2.0 * PLANET_RADIUS)

        ys = horizon + (eye[2] - ground) * (focal / z)[:, None]
        yi = np.clip(ys, 0, fh).astype(np.int32)
        hmin = np.minimum.accumulate(yi, axis=0)

        flat = (hmin * width + local[None, :]).ravel()
        hist = np.bincount(flat, minlength=(fh + 1) * width).reshape(fh + 1, width)
        count = np.cumsum(hist, axis=0, dtype=np.int32)[:fh]
        sky = count == 0
        kk = np.minimum(d - count, d - 1)

        f = self.haze[:, None, None]
        rays = self.terrain.color[iy, ix].astype(np.uint16)
        rays = ((rays * (256 - f) + self.AIRGLOW.astype(np.uint16) * f) >> 8).astype(
            np.uint8
        )
        out = rays.reshape(-1, 3)[(kk * width + local[None, :]).ravel()].reshape(
            fh, width, 3
        )

        rows = np.arange(fh, dtype=np.float32)
        limb = sky.sum(axis=0).astype(np.float32)
        glow = np.clip(
            1.0 - (limb[None, :] - rows[:, None]) / (26.0 * self.ui), 0.0, 1.0
        )
        above = ((glow**2.4)[..., None] * self.AIRGLOW).astype(np.uint8)
        np.copyto(out, above, where=sky[..., None])
        self.frame[:, c0:c1] = out
        self.sky[:, c0:c1] = sky
        self.zbuf[:, c0:c1] = 1e9

    def _sky_point(self, east, north, up):
        """Where a direction in the sky lands on the level view, or None behind the camera."""
        fwd, right = self.cam[3], self.cam[4]
        depth = east * fwd[0] + north * fwd[1]
        side = east * right[0] + north * right[1]
        ahead = depth > 0.08
        safe = np.where(ahead, depth, 1.0)
        sx = self.fw * 0.5 + self.focal * side / safe
        sy = self.horizon - self.focal * up / safe
        return ahead, sx, sy

    def _stars(self):
        s = self.stars
        ahead, sx, sy = self._sky_point(s[:, 0], s[:, 1], s[:, 2])
        px = np.clip(sx, -1, self.fw).astype(np.int32)
        py = np.clip(sy, -1, self.fh).astype(np.int32)
        ok = ahead & (px >= 0) & (px < self.fw - 1) & (py >= 0) & (py < self.fh - 1)
        px, py, rgb = px[ok], py[ok], self.star_rgb[ok]
        lit = self.sky[py, px]
        px, py, rgb = px[lit], py[lit], rgb[lit]
        self.frame[py, px] = np.maximum(self.frame[py, px], rgb)
        if self.ui > 1.5:
            bright = rgb[:, 1] > 150
            px, py, rgb = px[bright], py[bright], rgb[bright]
            self.frame[py, px + 1] = np.maximum(self.frame[py, px + 1], rgb // 2)
            self.frame[py + 1, px] = np.maximum(self.frame[py + 1, px], rgb // 2)

    def _sun(self):
        east, north = math.sin(self.SUN_BEARING), math.cos(self.SUN_BEARING)
        ahead, sx, sy = self._sky_point(
            np.float32(east), np.float32(north), self.SUN_HEIGHT
        )
        if not bool(ahead):
            return

        r = 150.0 * self.ui
        win = self._window(float(sx), float(sy), r, r)
        if win is None:
            return

        box, dx, dy = win
        dist = np.sqrt(dx * dx + dy * dy) / r
        halo = np.clip(1.0 - dist, 0.0, 1.0) ** 3 * 0.75
        disc = np.clip((0.1 - dist) / 0.02, 0.0, 1.0)
        power = np.maximum(halo, disc) * self.sky[box]
        region = self.frame[box].astype(np.float32)
        region += power[..., None] * np.array([255, 244, 214], dtype=np.float32)
        self.frame[box] = np.clip(region, 0, 255).astype(np.uint8)

    # -- sprites ---------------------------------------------------------------

    def project(self, px, py, pz):
        """World point to ((x, y, pixels per metre), side, depth) in the level view."""
        x, y, alt, fwd, right = self.cam
        rx = px - x
        ry = py - y
        depth = rx * fwd[0] + ry * fwd[1]
        side = rx * right[0] + ry * right[1]
        if depth < 1.0:
            return None, side, depth

        scale = self.focal / depth
        sx = self.fw * 0.5 + side * scale
        sy = self.horizon + (alt - pz) * scale
        return (sx, sy, scale), side, depth

    def _window(self, sx, sy, rx, ry):
        x0 = max(int(sx - rx - 2), 0)
        x1 = min(int(sx + rx + 3), self.fw)
        y0 = max(int(sy - ry - 2), 0)
        y1 = min(int(sy + ry + 3), self.fh)
        if x0 >= x1 or y0 >= y1:
            return None

        yy, xx = np.mgrid[y0:y1, x0:x1]
        return (slice(y0, y1), slice(x0, x1)), xx - sx, yy - sy

    def draw_ring(self, frame, gate, color):
        hit, _, depth = self.project(gate["x"], gate["y"], gate["z"])
        if hit is None or depth > self.FAR:
            return

        sx, sy, scale = hit
        x, y = self.cam[0], self.cam[1]
        vx, vy = gate["x"] - x, gate["y"] - y
        facing = abs(vx * gate["nx"] + vy * gate["ny"]) / max(math.hypot(vx, vy), 1e-6)
        ry = gate["r"] * scale
        rx = ry * max(facing, 0.16)
        if ry < 1.5:
            return

        win = self._window(sx, sy, rx, ry)
        if win is None:
            return

        box, dx, dy = win
        e = np.sqrt((dx / rx) ** 2 + (dy / ry) ** 2)
        band = max(0.085, 2.2 * self.ui / ry)
        mask = (np.abs(e - 1.0) < band) & (self.zbuf[box] > depth)
        core = mask & (np.abs(e - 1.0) < band * 0.4)
        region = frame[box]
        region[mask] = color
        region[core] = WHITE

    def draw_ball(self, frame, item, radius, color):
        hit, _, depth = self.project(item["x"], item["y"], item["z"])
        if hit is None or depth > self.FAR:
            return

        sx, sy, scale = hit
        r = max(radius * scale, 1.2)
        win = self._window(sx, sy, r, r)
        if win is None:
            return

        box, dx, dy = win
        rr = (dx * dx + dy * dy) / (r * r)
        mask = (rr < 1.0) & (self.zbuf[box] > depth)
        if not mask.any():
            return

        lit = np.clip(
            1.0 - ((dx + r * 0.35) ** 2 + (dy + r * 0.35) ** 2) / (r * r * 0.5), 0, 1
        )
        shade = (0.45 + 0.5 * (1.0 - rr) + 0.55 * lit)[..., None]
        tint = np.clip(np.asarray(color, dtype=np.float32) * shade, 0, 255)
        region = frame[box]
        region[mask] = tint[mask].astype(np.uint8)

    def draw_rock(self, frame, rock):
        """An asteroid: its texture turned by the tumble angle and lit by the sun."""
        hit, _, depth = self.project(rock["x"], rock["y"], rock["z"])
        if hit is None or depth > self.FAR:
            return

        sx, sy, scale = hit
        r = rock["r"] * scale / 0.76
        if r < 2.5:
            self.draw_ball(frame, rock, rock["r"], rock["tint"])
            return

        r = min(r, self.fh * 1.5)
        x0 = max(int(sx - r), 0)
        x1 = min(int(sx + r) + 1, self.fw)
        y0 = max(int(sy - r), 0)
        y1 = min(int(sy + r) + 1, self.fh)
        if x0 >= x1 or y0 >= y1:
            return

        normal, dust, body = self.rock_tex[rock["tex"]]
        last = body.shape[0] - 1
        ca, sa = math.cos(rock["spin"]), math.sin(rock["spin"])
        u = ((np.arange(x0, x1) - sx) / r)[None, :]
        v = ((np.arange(y0, y1) - sy) / r)[:, None]
        tx = ((u * ca + v * sa) * 0.5 + 0.5) * last
        ty = ((v * ca - u * sa) * 0.5 + 0.5) * last
        inside = (tx >= 0) & (tx <= last) & (ty >= 0) & (ty <= last)
        ix = np.clip(tx, 0, last).astype(np.intp)
        iy = np.clip(ty, 0, last).astype(np.intp)
        cover = inside & body[iy, ix] & (self.zbuf[y0:y1, x0:x1] > depth)
        if not cover.any():
            return

        fwd, right = self.cam[3], self.cam[4]
        east, north = math.sin(self.SUN_BEARING), math.cos(self.SUN_BEARING)
        sun = np.array(
            [
                east * right[0] + north * right[1],
                -self.SUN_HEIGHT,
                -(east * fwd[0] + north * fwd[1]),
            ]
        )
        sun /= np.linalg.norm(sun)
        n = normal[iy, ix]
        lit = (
            (n[..., 0] * ca - n[..., 1] * sa) * sun[0]
            + (n[..., 0] * sa + n[..., 1] * ca) * sun[1]
            + n[..., 2] * sun[2]
        )
        shade = (0.11 + 1.2 * np.clip(lit, 0.0, 1.0)) * dust[iy, ix]
        tint = np.asarray(rock["tint"], dtype=np.float32)
        rgb = np.clip(shade[..., None] * tint, 0, 255).astype(np.uint8)
        region = frame[y0:y1, x0:x1]
        region[cover] = rgb[cover]

    def draw_puff(self, frame, p, radius, color, alpha, glow, least=0.0):
        """One particle. glow 1 adds light, as fire does; glow 0 covers, as smoke does."""
        hit, _, depth = self.project(p["x"], p["y"], p["z"])
        if hit is None or depth > self.FAR:
            return

        sx, sy, scale = hit
        r = min(max(radius * scale, least * self.ui), self.fh * 1.5)
        if r < 0.6:
            return

        x0 = max(int(sx - r), 0)
        x1 = min(int(sx + r) + 1, self.fw)
        y0 = max(int(sy - r), 0)
        y1 = min(int(sy + r) + 1, self.fh)
        if x0 >= x1 or y0 >= y1:
            return

        tex = self.puffs[p["tex"]]
        last = tex.shape[0] - 1
        tx = np.clip(((np.arange(x0, x1) - sx) / r * 0.5 + 0.5) * last, 0, last).astype(
            np.intp
        )
        ty = np.clip(((np.arange(y0, y1) - sy) / r * 0.5 + 0.5) * last, 0, last).astype(
            np.intp
        )
        a = tex[ty[:, None], tx[None, :]] * alpha
        a = a * (self.zbuf[y0:y1, x0:x1] > depth)
        region = frame[y0:y1, x0:x1].astype(np.float32)
        region *= (1.0 - a * (1.0 - glow))[..., None]
        region += a[..., None] * np.asarray(color, dtype=np.float32)
        frame[y0:y1, x0:x1] = np.clip(region, 0, 255).astype(np.uint8)

    # -- final picture ---------------------------------------------------------

    def finish(self, frame, roll):
        """Rotate by the bank angle and crop to the picture size."""
        w, h = self.w, self.h
        img = Image.fromarray(frame)
        if abs(roll) > 1e-4:
            img = img.rotate(math.degrees(roll), resample=Image.BILINEAR)

        left = (self.fw - w) // 2
        top = (self.fh - h) // 2
        return img.crop((left, top, left + w, top + h))

    def to_screen(self, sx, sy, roll):
        """A level-view point after the bank rotation and the crop."""
        dx = sx - self.fw * 0.5
        dy = sy - self.fh * 0.5
        cr = math.cos(roll)
        sr = math.sin(roll)
        return (
            dx * cr + dy * sr + self.w * 0.5,
            -dx * sr + dy * cr + self.h * 0.5,
        )


# ------------------------------------------------------------------------------
# Explosions
# ------------------------------------------------------------------------------

FIRE_AGE = np.array([0.0, 0.18, 0.45, 0.75, 1.0])
FIRE_RGB = np.array(
    [[255, 250, 225], [255, 200, 80], [236, 104, 24], [120, 40, 16], [44, 34, 30]],
    dtype=np.float32,
)


class Particles:
    """Fireballs made of many small parts: a flash, flame, sparks, then smoke that lingers."""

    LIMIT = 420

    def __init__(self, seed):
        self.rng = np.random.default_rng(seed)
        self.items = []

    def _add(self, kind, x, y, z, vel, life, size, delay=0.0):
        if len(self.items) >= self.LIMIT:
            return

        self.items.append(
            {
                "kind": kind,
                "x": x,
                "y": y,
                "z": z,
                "vx": vel[0],
                "vy": vel[1],
                "vz": vel[2],
                "age": -delay,
                "life": life,
                "size": size,
                "tex": int(self.rng.integers(0, 6)),
            }
        )

    def burst(self, x, y, z, size, smoke=1.0):
        rng = self.rng
        self._add("flash", x, y, z, (0.0, 0.0, 0.0), 0.14, size * 1.6)
        for _ in range(11):
            off = rng.normal(size=3) * size * 0.22
            vel = rng.normal(size=3) * size * 0.9
            life = float(rng.uniform(0.45, 0.95))
            self._add(
                "fire", x + off[0], y + off[1], z + off[2], vel, life, size * 0.75
            )

        for _ in range(16):
            vel = rng.normal(size=3) * size * 3.2
            vel[2] += size * 1.5
            self._add("spark", x, y, z, vel, float(rng.uniform(0.5, 1.1)), size * 0.035)

        for _ in range(int(8 * smoke)):
            off = rng.normal(size=3) * size * 0.3
            vel = rng.normal(size=3) * size * 0.35
            life = float(rng.uniform(1.6, 3.0))
            delay = float(rng.uniform(0.05, 0.4))
            self._add(
                "smoke",
                x + off[0],
                y + off[1],
                z + off[2],
                vel,
                life,
                size * 0.9,
                delay,
            )

    def sparks(self, x, y, z, size):
        self._add("flash", x, y, z, (0.0, 0.0, 0.0), 0.08, size)
        for _ in range(7):
            vel = self.rng.normal(size=3) * size * 5.0
            self._add(
                "spark", x, y, z, vel, float(self.rng.uniform(0.2, 0.5)), size * 0.06
            )

    def step(self, dt, gravity):
        alive = []
        for p in self.items:
            p["age"] += dt
            if p["age"] >= p["life"]:
                continue

            alive.append(p)
            if p["age"] < 0.0:
                continue

            p["x"] += p["vx"] * dt
            p["y"] += p["vy"] * dt
            p["z"] += p["vz"] * dt
            if p["kind"] == "spark":
                p["vz"] -= gravity * dt
                continue

            drag = max(0.0, 1.0 - 2.2 * dt)
            p["vx"] *= drag
            p["vy"] *= drag
            p["vz"] = p["vz"] * drag + (
                0.3 * gravity * dt if p["kind"] == "smoke" else 0.0
            )

        self.items = alive

    @staticmethod
    def look(p):
        """(radius in metres, colour, opacity, glow, least pixels) for a particle right now."""
        t = clamp(p["age"] / p["life"], 0.0, 1.0)
        size = p["size"]
        if p["kind"] == "flash":
            return size * (1.0 + 2.0 * t), (255, 246, 214), 1.0 - t, 1.0, 0.0

        if p["kind"] == "fire":
            color = [float(np.interp(t, FIRE_AGE, FIRE_RGB[:, c])) for c in range(3)]
            return size * (0.4 + 0.9 * t**0.6), color, (1.0 - t) ** 0.7, 1.0 - t, 0.0

        if p["kind"] == "spark":
            return size, (255, 226 - 120 * t, 130 - 110 * t), 1.0 - t * t, 1.0, 1.4

        gray = 34.0 + 84.0 * t
        opacity = 0.6 * (1.0 - t) * min(1.0, t * 7.0)
        return (
            size * (0.5 + 1.3 * t),
            (gray, gray * 0.97, gray * 0.94),
            opacity,
            0.0,
            0.0,
        )


# ------------------------------------------------------------------------------
# Sound
# ------------------------------------------------------------------------------


class Sound:
    """
    The game's sound, synthesized a frame at a time.

    The engine and the afterburner are continuous and follow the
    aircraft. Shots, explosions and chimes are made once at start-up and mixed
    in when they happen.
    """

    LEAD = 0.2

    def __init__(self, seed, rate=SOUND_RATE):
        self.rng = np.random.default_rng(seed + 7)
        self.rate = rate
        self.queue = np.zeros(self.rate * 4, dtype=np.float32)
        self.phase = 0.0
        self.freq = 60.0
        self.gains = np.zeros(2, dtype=np.float32)
        self.roar = self._loop(6.0, 45.0, 420.0)
        self.at = 0
        self.made = 0
        self.started = None
        self.lut = np.frombuffer(SOUND_ALPHABET.encode("ascii"), dtype=np.uint8)
        self.bank = self._bank()

    def _noise(self, n, step):
        """Low-passed noise: random points every few samples, joined by straight lines."""
        m = n // step + 2
        points = self.rng.uniform(-1.0, 1.0, size=m).astype(np.float32)
        return np.interp(np.arange(n) / step, np.arange(m), points).astype(np.float32)

    def _loop(self, seconds, low, high):
        """A seamless loop of noise between two frequencies: the afterburner's roar."""
        n = int(self.rate * seconds)
        freq = np.fft.rfftfreq(n, 1.0 / self.rate)
        shape = np.exp(
            -0.5 * (np.log(np.maximum(freq, 1.0) / math.sqrt(low * high)) / 0.7) ** 2
        )
        shape[(freq < low * 0.5) | (freq > high * 2.0)] = 0.0
        spectrum = shape * np.exp(2j * np.pi * self.rng.uniform(size=len(freq)))
        loop = np.fft.irfft(spectrum, n)
        return (loop / np.abs(loop).max()).astype(np.float32)

    def _tone(self, freq, seconds, gain, decay):
        t = np.arange(int(self.rate * seconds)) / self.rate
        return (np.sin(2 * np.pi * freq * t) * np.exp(-t * decay) * gain).astype(
            np.float32
        )

    def _boom(self, seconds, gain):
        n = int(self.rate * seconds)
        t = np.arange(n) / self.rate
        rumble = self._noise(n, 14) * np.exp(-t * 3.0)
        crackle = self._noise(n, 3) * np.exp(-t * 9.0) * 0.7
        sweep = 95.0 * np.exp(-t * 2.2) + 34.0
        thump = (
            np.sin(2 * np.pi * np.cumsum(sweep) / self.rate) * np.exp(-t * 3.6) * 1.1
        )
        crack = self._noise(n, 1) * np.exp(-t * 60.0) * 0.6
        return ((rumble + crackle + thump + crack) * gain).astype(np.float32)

    def _bank(self):
        r = self.rate
        t = np.arange(int(r * 0.08)) / r
        zap = np.sin(2 * np.pi * np.cumsum(900.0 * np.exp(-t * 28.0) + 160.0) / r)
        shot = (
            self._noise(len(t), 1) * np.exp(-t * 70.0) * 0.38
            + zap * np.exp(-t * 46.0) * 0.26
        )
        clang = sum(self._tone(f, 0.5, 0.11, 9.0) for f in (523.0, 811.0, 1307.0))
        buzz = np.sign(self._tone(150.0, 0.24, 1.0, 0.0)) * 0.13
        chime = [
            self._tone(988.0, 0.09, 0.22, 6.0),
            self._tone(1319.0, 0.30, 0.22, 9.0),
        ]
        go = [self._tone(660.0, 0.08, 0.2, 5.0), self._tone(990.0, 0.25, 0.2, 9.0)]
        fall = [self._tone(f, 0.20, 0.2, 5.0) for f in (392.0, 330.0, 262.0, 196.0)]
        tb = np.arange(int(r * 0.22)) / r
        bolt = np.sin(2 * np.pi * np.cumsum(1500.0 * np.exp(-tb * 13.0) + 240.0) / r)
        heal = [self._tone(784.0, 0.08, 0.2, 5.0), self._tone(1175.0, 0.28, 0.2, 8.0)]
        return {
            "shot": shot.astype(np.float32),
            "hit": self._tone(2400.0, 0.06, 0.22, 80.0),
            "boom": self._boom(1.5, 0.62),
            "thud": self._boom(0.8, 0.5)[: len(clang)] + clang,
            "gate": np.concatenate(chime),
            "miss": buzz.astype(np.float32),
            "blip": self._tone(700.0, 0.05, 0.16, 30.0),
            "start": np.concatenate(go),
            "beep": self._tone(1200.0, 0.07, 0.17, 20.0),
            "over": np.concatenate(fall),
            "bolt": (bolt * np.exp(-tb * 15.0) * 0.24).astype(np.float32),
            "heal": np.concatenate(heal),
        }

    def play(self, name, gain):
        clip = self.bank[name]
        self.queue[: len(clip)] += clip * gain

    def block(self, game, now):
        """The samples due since the last call, packed as text for the telemetry frame."""
        if self.started is None:
            self.started = now

        due = int((now - self.started + self.LEAD) * self.rate) - self.made
        n = int(clamp(due, 0, self.rate // 4))
        if n < 8:
            return b""

        self.made += n
        flying = game.state in (MENU, FLYING)
        hush = 0.45 if game.state == MENU else 1.0
        engine = (0.035 + 0.035 * game.throttle / 100.0) * hush if flying else 0.0
        roar = 0.2 * game.boosting if flying else 0.0
        gains = np.array([engine, roar], dtype=np.float32)
        ramp = np.linspace(0.0, 1.0, n, dtype=np.float32)
        g = self.gains[:, None] + (gains - self.gains)[:, None] * ramp[None, :]
        self.gains = gains

        freq = 46.0 + 0.2 * game.speed + 14.0 * game.boosting
        f = self.freq + (freq - self.freq) * ramp
        self.freq = freq
        p = self.phase + 2 * np.pi * np.cumsum(f) / self.rate
        self.phase = float(p[-1] % (2 * np.pi * 64))
        hum = (
            0.7 * np.sin(p)
            + 0.6 * np.sin(2 * p)
            + 0.3 * np.sin(3 * p)
            + 0.12 * np.sin(4 * p)
        )
        spot = (self.at + np.arange(n)) % len(self.roar)
        self.at = int((self.at + n) % len(self.roar))
        out = hum * g[0] + self.roar[spot] * g[1] * 1.8
        out += self.queue[:n]
        self.queue[:-n] = self.queue[n:]
        self.queue[-n:] = 0.0

        level = np.tanh(out * 1.3) * 0.9
        code = np.clip((level * 0.5 + 0.5) * 4095.0, 0, 4095).astype(np.uint16)
        text = np.empty(n * 2, dtype=np.uint8)
        text[0::2] = self.lut[code >> 6]
        text[1::2] = self.lut[code & 63]
        return text.tobytes()


# ------------------------------------------------------------------------------
# Game
# ------------------------------------------------------------------------------


class Game:
    def __init__(self, seed):
        self.rng = np.random.default_rng(seed + 1)
        self.fx = Particles(seed + 2)
        self.best = 0
        self.inputs = {
            "ROLL": 0.0,
            "PITCH": 0.0,
            "YAW": 0.0,
            "THR": 60.0,
            "BOOST": 0.0,
            "BRAKE": 0.0,
        }
        self.fire = False
        self.sounds = []
        self.gates_passed = 0
        self.level = 1
        self.rumble = (0.0, 0)
        self.start_course(MENU)

    # -- course ----------------------------------------------------------------

    def start_course(self, state):
        self.state = state
        self.x = MAP_SIZE * CELL * 0.5
        self.y = MAP_SIZE * CELL * 0.5
        self.heading = float(self.rng.uniform(0, 2 * math.pi))
        self.alt = 800.0
        self.prev = (self.x, self.y, self.alt)
        self.roll = 0.0
        self.pitch = 0.0
        self.speed = 120.0
        self.vspeed = 0.0
        self.throttle = 55.0
        self.g_load = 1.0
        self.boosting = 0.0
        self.hull = 100.0
        self.score = 0
        self.gates_passed = 0
        self.level = 1
        self.rumble = (0.0, 0)
        self.combo = 1
        self.time_left = START_TIME
        self.state_clock = 0.0
        self.clock = 0.0
        self.gun_cooldown = 0.0
        self.tracer = 0.0
        self.shake = 0.0
        self.shield = 0.0
        self.message = ""
        self.message_clock = 0.0
        self.gates = []
        self.drones = []
        self.rocks = []
        self.bolts = []
        self.cells = []
        self.fx.items = []
        self.gate_heading = self.heading
        self.last_gate = {"x": self.x, "y": self.y, "z": self.alt}
        while len(self.gates) < 4:
            self.add_gate()

    def add_gate(self):
        rng = self.rng
        prev = self.last_gate
        level = self.level
        radius = max(30.0, GATE_RADIUS - 0.5 * self.gates_passed)
        base = prev.get("z0", prev["z"])
        best = None
        for _ in range(8):
            heading = self.gate_heading + math.radians(float(rng.uniform(-38, 38)))
            dist = float(rng.uniform(600, 900))
            gx = prev["x"] + math.sin(heading) * dist
            gy = prev["y"] + math.cos(heading) * dist
            gz = clamp(base + float(rng.uniform(-130, 130)), 350.0, 1250.0)
            cand = (abs(gz - base) / dist, heading, gx, gy, gz)
            if best is None or cand[0] < best[0]:
                best = cand

            if cand[0] < 0.22:
                break

        _, heading, gx, gy, gz = best
        gate = {
            "x": gx,
            "y": gy,
            "z": gz,
            "z0": gz,
            "bob": 0.0 if level < 3 else min(16.0 + 9.0 * (level - 2), 60.0),
            "phase": float(rng.uniform(0, 2 * math.pi)),
            "r": radius,
            "nx": math.sin(heading),
            "ny": math.cos(heading),
        }
        self.gates.append(gate)

        def beside(along, side, lift):
            px = prev["x"] + (gx - prev["x"]) * along + math.cos(heading) * side
            py = prev["y"] + (gy - prev["y"]) * along - math.sin(heading) * side
            pz = base + (gz - base) * along + lift
            return px, py, pz

        if rng.uniform() < min(0.6 + 0.08 * level, 0.95) and len(self.drones) < 6:
            side = float(rng.choice([-1.0, 1.0]) * rng.uniform(70, 190))
            along = float(rng.uniform(0.35, 0.75))
            dx, dy, dz = beside(along, side, float(rng.uniform(-25, 55)))
            self.drones.append(
                {
                    "x": dx,
                    "y": dy,
                    "z": dz,
                    "z0": dz,
                    "hp": 3,
                    "phase": along * 9,
                    "cool": float(rng.uniform(0.8, 2.2)),
                }
            )

        for _ in range(3 + min(level - 1, 4)):
            side = float(rng.choice([-1.0, 1.0]) * rng.uniform(25, 380))
            along = float(rng.uniform(0.15, 0.85))
            rx, ry, rz = beside(along, side, float(rng.uniform(-150, 150)))
            size = 12.0 + 40.0 * float(rng.uniform()) ** 1.7
            drift = rng.normal(size=3) * (3.0 + 2.5 * level)
            self.rocks.append(self.new_rock(rx, ry, rz, size, drift))

        if rng.uniform() < 0.22 and len(self.cells) < 2:
            side = float(rng.choice([-1.0, 1.0]) * rng.uniform(35, 120))
            cx, cy, cz = beside(float(rng.uniform(0.4, 0.7)), side, 0.0)
            self.cells.append({"x": cx, "y": cy, "z": cz})

        self.gate_heading = heading
        self.last_gate = gate

    def new_rock(self, x, y, z, size, drift):
        """An asteroid: which body it is, how it tumbles and what its dust looks like."""
        rng = self.rng
        shade = float(rng.uniform(0.7, 1.2))
        warm = float(rng.uniform(-0.07, 0.12))
        return {
            "x": x,
            "y": y,
            "z": z,
            "r": size,
            "v": drift,
            "hp": 1 if size < 20.0 else 2 if size < 34.0 else 3,
            "tex": int(rng.integers(0, 8)),
            "spin": float(rng.uniform(0, 2 * math.pi)),
            "turn": float(rng.uniform(-0.8, 0.8)),
            "tint": (150 * shade * (1 + warm), 136 * shade, 120 * shade * (1 - warm)),
        }

    def shatter(self, rock):
        """A big asteroid breaks into pieces that fly apart, and each can still hit."""
        rng = self.rng
        for _ in range(3 if rock["r"] > 40.0 else 2):
            way = rng.normal(size=3)
            way /= np.linalg.norm(way)
            size = rock["r"] * float(rng.uniform(0.42, 0.58))
            drift = rock["v"] + way * float(rng.uniform(18, 36))
            self.rocks.append(
                self.new_rock(
                    rock["x"] + way[0] * size,
                    rock["y"] + way[1] * size,
                    rock["z"] + way[2] * size,
                    size,
                    drift,
                )
            )

    # -- input -----------------------------------------------------------------

    def command(self, key, value):
        if key in self.inputs:
            self.inputs[key] = value
            return

        if key == "FIRE":
            pressed = value > 0.5
            if pressed and not self.fire:
                self.confirm()

            self.fire = pressed
            return

        if key == "RESET":
            if self.state == MENU:
                self.confirm()
                return

            self.start_course(MENU)
            self.sounds.append(("blip", 1.0))

    def confirm(self):
        if self.state == MENU or (self.state == GAME_OVER and self.state_clock > 1.0):
            self.start_course(FLYING)
            self.sounds.append(("start", 1.0))

    def say(self, text):
        self.message = text
        self.message_clock = 1.6

    def buzz(self, strength, ms):
        """Asks for a gamepad rumble with the next frame; the strongest request wins."""
        if self.state != MENU and strength >= self.rumble[0]:
            self.rumble = (clamp(strength, 0.0, 1.0), ms)

    def explode(self, x, y, z, size, sound):
        self.fx.burst(x, y, z, size, smoke=0.3)
        dist = math.sqrt((x - self.x) ** 2 + (y - self.y) ** 2 + (z - self.alt) ** 2)
        near = clamp(220.0 / (dist + 1.0), 0.12, 1.0)
        self.sounds.append((sound, near))
        self.buzz(0.25 + 0.55 * near, 220)
        self.shake = max(self.shake, clamp(size * 9.0 / (dist + 30.0), 0.0, 1.0))

    # -- simulation ------------------------------------------------------------

    def step(self, dt):
        self.clock += dt
        self.state_clock += dt
        self.message_clock = max(0.0, self.message_clock - dt)
        self.tracer = max(0.0, self.tracer - dt)
        self.shake = max(0.0, self.shake - 2.5 * dt)
        self.shield = max(0.0, self.shield - dt)
        self.fx.step(dt, 0.0)
        for drone in self.drones:
            drone["z"] = drone["z0"] + 9.0 * math.sin(self.clock * 1.3 + drone["phase"])

        for rock in self.rocks:
            rock["x"] += rock["v"][0] * dt
            rock["y"] += rock["v"][1] * dt
            rock["z"] += rock["v"][2] * dt
            rock["spin"] += rock["turn"] * dt

        for gate in self.gates:
            gate["z"] = gate["z0"] + gate["bob"] * math.sin(
                self.clock * 0.9 + gate["phase"]
            )

        for bolt in self.bolts:
            bolt["life"] -= dt
            bolt["px"], bolt["py"], bolt["pz"] = bolt["x"], bolt["y"], bolt["z"]
            bolt["x"] += bolt["v"][0] * dt
            bolt["y"] += bolt["v"][1] * dt
            bolt["z"] += bolt["v"][2] * dt

        self.bolts = [b for b in self.bolts if b["life"] > 0.0]

        if self.state == GAME_OVER:
            self.heading = (self.heading + 0.25 * dt) % (2 * math.pi)
            self.roll -= self.roll * min(1.0, 2.0 * dt)
            self.pitch -= self.pitch * min(1.0, 2.0 * dt)
            if self.state_clock > 12.0:
                self.start_course(MENU)

            return

        if self.state == MENU:
            controls = self.autopilot()
        else:
            i = self.inputs
            controls = (
                i["ROLL"] / 100.0,
                i["PITCH"] / 100.0,
                i["YAW"] / 100.0,
                i["THR"],
                i["BOOST"] / 100.0,
                i["BRAKE"] / 100.0,
                self.fire,
            )

        self.fly(dt, *controls)
        self.check_gates()
        self.check_rocks()
        if self.state != FLYING:
            return

        self.drones_fire(dt)
        self.check_bolts()
        self.check_cells()
        if self.state != FLYING:
            return

        before = self.time_left
        self.time_left = max(0.0, self.time_left - dt)
        if self.time_left < 10.0 and math.ceil(self.time_left) < math.ceil(before):
            self.sounds.append(("beep", 1.0))

        if self.time_left <= 0.0:
            self.game_over()

    def fly(
        self, dt, roll_cmd, pitch_cmd, yaw_cmd, throttle, boost_cmd, brake_cmd, fire
    ):
        self.prev = (self.x, self.y, self.alt)
        self.throttle = throttle

        self.roll += roll_cmd * math.radians(150.0) * dt
        if abs(roll_cmd) < 0.05:
            self.roll -= self.roll * min(1.0, 1.6 * dt)

        self.roll = clamp(self.roll, math.radians(-85), math.radians(85))

        q = pitch_cmd * math.radians(55.0)
        self.pitch += q * math.cos(self.roll) * dt
        if abs(pitch_cmd) < 0.05:
            self.pitch -= self.pitch * min(1.0, 0.5 * dt)

        self.pitch = clamp(self.pitch, math.radians(-40), math.radians(40))

        turn = math.radians(40.0) * math.sin(self.roll)
        turn += q * math.sin(self.roll) / max(math.cos(self.pitch), 0.4)
        turn += yaw_cmd * math.radians(28.0)
        self.heading = (self.heading + turn * dt) % (2 * math.pi)
        pull = 1.0 / max(math.cos(self.roll), 0.3) + q * self.speed / 40.0
        self.g_load = clamp(pull, -2.0, 9.0)

        self.boosting += (boost_cmd - self.boosting) * min(1.0, 4.0 * dt)

        target = 70.0 + 1.1 * throttle + 120.0 * boost_cmd - 55.0 * brake_cmd
        self.speed += (target - self.speed) * 0.9 * dt
        self.speed = clamp(self.speed, 45.0, 320.0)

        level = self.speed * math.cos(self.pitch)
        self.vspeed = self.speed * math.sin(self.pitch)
        self.x += math.sin(self.heading) * level * dt
        self.y += math.cos(self.heading) * level * dt
        self.alt += self.vspeed * dt
        if self.alt > CEILING or self.alt < FLOOR:
            self.alt = clamp(self.alt, FLOOR, CEILING)
            self.pitch *= 0.8

        self.gun_cooldown -= dt
        if fire and self.gun_cooldown <= 0.0:
            self.gun_cooldown = 0.11
            self.shoot()

    def aim_error(self, target):
        """Distance along the nose and off it, in metres, to a world point."""
        cp = math.cos(self.pitch)
        fwd = (
            math.sin(self.heading) * cp,
            math.cos(self.heading) * cp,
            math.sin(self.pitch),
        )
        rel = (target["x"] - self.x, target["y"] - self.y, target["z"] - self.alt)
        along = rel[0] * fwd[0] + rel[1] * fwd[1] + rel[2] * fwd[2]
        off = math.sqrt(
            max(rel[0] ** 2 + rel[1] ** 2 + rel[2] ** 2 - along * along, 0.0)
        )
        return along, off

    def shoot(self):
        self.tracer = 0.09
        self.sounds.append(("shot", 0.8 if self.state == FLYING else 0.3))
        targets = [(d, DRONE_RADIUS, True) for d in self.drones]
        targets += [(r, r["r"], False) for r in self.rocks]
        nearest = None
        for item, radius, is_drone in targets:
            along, off = self.aim_error(item)
            if not 0.0 < along < GUN_RANGE or off > radius + 0.035 * along:
                continue

            if nearest is None or along < nearest[0]:
                nearest = (along, item, radius, is_drone)

        if nearest is None:
            return

        _, item, radius, is_drone = nearest
        item["hp"] -= 1
        self.sounds.append(("hit", 0.7))
        if item["hp"] > 0:
            self.fx.sparks(item["x"], item["y"], item["z"], radius * 0.5)
            self.buzz(0.15, 50)
            return

        self.explode(item["x"], item["y"], item["z"], radius * 2.0, "boom")
        (self.drones if is_drone else self.rocks).remove(item)
        if not is_drone and radius >= 24.0:
            self.shatter(item)

        if self.state != FLYING:
            return

        gained = (150 if is_drone else 25 if radius < 20.0 else 50) * self.combo
        self.score += gained
        if is_drone:
            self.time_left += 3.0

        self.say("%s  +%d" % ("DRONE DOWN" if is_drone else "ASTEROID", gained))

    def check_gates(self):
        gate = self.gates[0]
        px, py, pz = self.prev
        before = (px - gate["x"]) * gate["nx"] + (py - gate["y"]) * gate["ny"]
        after = (self.x - gate["x"]) * gate["nx"] + (self.y - gate["y"]) * gate["ny"]
        if before < 0.0 <= after:
            f = before / (before - after)
            cx = px + (self.x - px) * f - gate["x"]
            cy = py + (self.y - py) * f - gate["y"]
            cz = pz + (self.alt - pz) * f - gate["z"]
            self.gate_done(math.sqrt(cx * cx + cy * cy + cz * cz) < gate["r"] * 1.08)
            return

        if after > 350.0 or math.hypot(self.x - gate["x"], self.y - gate["y"]) > 3000.0:
            self.gate_done(False)

    def gate_done(self, passed):
        self.gates.pop(0)
        self.add_gate()
        self.drones = [d for d in self.drones if self.aim_error(d)[0] > -900.0]
        self.rocks = [r for r in self.rocks if self.aim_error(r)[0] > -900.0]
        self.cells = [c for c in self.cells if self.aim_error(c)[0] > -200.0]
        if self.state != FLYING:
            return

        if not passed:
            self.combo = 1
            self.say("GATE MISSED")
            self.sounds.append(("miss", 1.0))
            return

        gained = 100 * self.combo
        self.score += gained
        self.gates_passed += 1
        self.time_left = min(
            self.time_left + max(4.0, 7.0 - 0.1 * self.gates_passed), 99.0
        )
        if self.combo == 1:
            self.say("GATE  +%d" % gained)
        else:
            self.say("GATE  +%d  x%d" % (gained, self.combo))

        self.sounds.append(("gate", 1.0))
        self.buzz(0.25, 70)
        self.combo = min(self.combo + 1, 8)
        level = 1 + self.gates_passed // 5
        if level > self.level:
            self.level = level
            self.score += 250 * level
            self.say("SECTOR %d  +%d" % (level, 250 * level))
            self.sounds.append(("start", 1.0))
            self.buzz(0.5, 220)

    def check_rocks(self):
        for rock in list(self.rocks):
            dx, dy, dz = rock["x"] - self.x, rock["y"] - self.y, rock["z"] - self.alt
            if dx * dx + dy * dy + dz * dz > (rock["r"] + 7.0) ** 2:
                continue

            self.rocks.remove(rock)
            if self.state != FLYING:
                continue

            self.explode(rock["x"], rock["y"], rock["z"], rock["r"] * 1.6, "thud")
            self.take_hit(clamp(8.0 + 0.45 * rock["r"], 12.0, 32.0), "ASTEROID STRIKE")

    def take_hit(self, damage, text):
        self.shake = 1.0
        if self.shield > 0.0 or self.state != FLYING:
            return

        self.shield = 1.2
        self.hull -= damage
        self.combo = 1
        self.say(text)
        self.buzz(1.0, 420)
        if self.hull <= 0.0:
            self.hull = 0.0
            self.game_over()

    def drones_fire(self, dt):
        """A drone that has the ship in front of it fires a bolt at where it will be."""
        cp = math.cos(self.pitch)
        vel = (
            math.sin(self.heading) * cp * self.speed,
            math.cos(self.heading) * cp * self.speed,
            self.vspeed,
        )
        for drone in self.drones:
            dx, dy, dz = self.x - drone["x"], self.y - drone["y"], self.alt - drone["z"]
            dist = math.sqrt(dx * dx + dy * dy + dz * dz)
            if not 70.0 < dist < 1000.0 or self.aim_error(drone)[0] < 0.0:
                continue

            drone["cool"] -= dt
            if drone["cool"] > 0.0:
                continue

            drone["cool"] = max(1.1, 3.3 - 0.35 * self.level)
            drone["cool"] += float(self.rng.uniform(0.0, 0.9))
            lead = 0.8 * dist / BOLT_SPEED
            aim = (dx + vel[0] * lead, dy + vel[1] * lead, dz + vel[2] * lead)
            norm = math.sqrt(aim[0] ** 2 + aim[1] ** 2 + aim[2] ** 2)
            self.bolts.append(
                {
                    "x": drone["x"],
                    "y": drone["y"],
                    "z": drone["z"],
                    "px": drone["x"],
                    "py": drone["y"],
                    "pz": drone["z"],
                    "v": tuple(a / norm * BOLT_SPEED for a in aim),
                    "life": 4.5,
                    "tex": 0,
                }
            )
            self.sounds.append(("bolt", clamp(300.0 / (dist + 1.0), 0.15, 0.7)))

    def check_bolts(self):
        """A bolt hits when it passed within reach of the ship during this step."""
        ox, oy, oz = self.prev
        for bolt in list(self.bolts):
            ax, ay, az = bolt["px"] - ox, bolt["py"] - oy, bolt["pz"] - oz
            bx = bolt["x"] - self.x - ax
            by = bolt["y"] - self.y - ay
            bz = bolt["z"] - self.alt - az
            span = bx * bx + by * by + bz * bz
            f = clamp(-(ax * bx + ay * by + az * bz) / span, 0.0, 1.0) if span else 0.0
            cx, cy, cz = ax + bx * f, ay + by * f, az + bz * f
            if cx * cx + cy * cy + cz * cz > BOLT_REACH**2:
                continue

            self.bolts.remove(bolt)
            self.sounds.append(("thud", 0.6))
            self.take_hit(12.0, "HIT BY A DRONE")

    def check_cells(self):
        for cell in list(self.cells):
            dx, dy, dz = cell["x"] - self.x, cell["y"] - self.y, cell["z"] - self.alt
            if dx * dx + dy * dy + dz * dz > 26.0**2:
                continue

            self.cells.remove(cell)
            self.hull = min(100.0, self.hull + 25.0)
            self.say("REPAIR CELL  HULL +25")
            self.sounds.append(("heal", 1.0))
            self.buzz(0.3, 120)

    def game_over(self):
        self.best = max(self.best, self.score)
        self.state = GAME_OVER
        self.state_clock = 0.0
        self.sounds.append(("over", 1.0))
        self.buzz(1.0, 900)

    # -- autopilot -------------------------------------------------------------

    def gate_geometry(self):
        gate = self.gates[0]
        dx = gate["x"] - self.x
        dy = gate["y"] - self.y
        dist = math.hypot(dx, dy)
        bearing = wrap180(math.degrees(math.atan2(dx, dy) - self.heading))
        return gate, dist, bearing

    def autopilot(self):
        gate, dist, bearing = self.gate_geometry()
        aim_x = gate["x"] - gate["nx"] * min(dist * 0.5, 260.0)
        aim_y = gate["y"] - gate["ny"] * min(dist * 0.5, 260.0)
        error = wrap180(
            math.degrees(math.atan2(aim_x - self.x, aim_y - self.y) - self.heading)
        )
        want_roll = clamp(error * 2.0, -52.0, 52.0)
        roll_cmd = clamp((want_roll - math.degrees(self.roll)) / 18.0, -1.0, 1.0)

        want_pitch = clamp(
            (gate["z"] - self.alt) / max(dist, 160.0) * 75.0, -22.0, 28.0
        )
        pitch_cmd = clamp((want_pitch - math.degrees(self.pitch)) / 8.0, -1.0, 1.0)

        fire = False
        for item in self.drones + self.rocks:
            along, off = self.aim_error(item)
            reach = item.get("r", DRONE_RADIUS)
            fire = fire or (0.0 < along < 900.0 and off < reach + 0.03 * along)

        return roll_cmd, pitch_cmd, 0.0, 55.0, 0.0, 0.0, fire

    # -- telemetry -------------------------------------------------------------

    def contacts(self):
        parts = []
        for i, gate in enumerate(self.gates[:3]):
            parts.append("g%d:%d:%d" % (i, gate["x"] - self.x, gate["y"] - self.y))

        for drone in self.drones:
            parts.append("d:%d:%d" % (drone["x"] - self.x, drone["y"] - self.y))

        for cell in self.cells:
            parts.append("p:%d:%d" % (cell["x"] - self.x, cell["y"] - self.y))

        for bolt in self.bolts[:4]:
            parts.append("b:%d:%d" % (bolt["x"] - self.x, bolt["y"] - self.y))

        for rock in self.rocks[:8]:
            parts.append("a:%d:%d" % (rock["x"] - self.x, rock["y"] - self.y))

        return "|".join(parts)

    def telemetry(self, fps, sound):
        gate, dist, bearing = self.gate_geometry()
        fields = [
            "%.1f" % math.degrees(self.roll),
            "%.1f" % math.degrees(self.pitch),
            "%.1f" % math.degrees(self.heading),
            "%.0f" % self.alt,
            "%.0f" % self.alt,
            "%.0f" % (self.speed * 3.6),
            "%.1f" % self.vspeed,
            "%.0f" % self.throttle,
            "%.0f" % (self.boosting * 100.0),
            "%.2f" % self.g_load,
            "%.0f" % self.hull,
            "%d" % self.score,
            "%d" % self.gates_passed,
            "%d" % self.combo,
            "%.1f" % self.time_left,
            "%d" % self.state,
            "%.1f" % bearing,
            "%.0f" % dist,
            "%.0f" % (gate["z"] - self.alt),
            "%.0f" % self.x,
            "%.0f" % self.y,
            "" if fps is None else "%.1f" % fps,
            self.contacts(),
            STATE_NAMES[self.state],
            "%d" % self.best,
            "%.2f:%d" % self.rumble,
        ]
        self.rumble = (0.0, 0)
        head = ",".join(fields).encode("ascii")
        return FRAME_START + head + b"," + sound + FRAME_END


# ------------------------------------------------------------------------------
# Picture
# ------------------------------------------------------------------------------


def draw_world(renderer, game):
    jolt = game.shake * game.shake
    fov = 78.0 + 16.0 * game.boosting
    pitch = game.pitch + jolt * 0.03 * math.sin(game.clock * 71.0)
    roll = game.roll + jolt * 0.04 * math.sin(game.clock * 53.0)
    frame = renderer.planet_pass(
        (game.x, game.y, game.alt, game.heading, pitch), fov, roll
    )

    sprites = []
    pulse = 0.5 + 0.5 * math.sin(game.clock * 7.0)
    for i, gate in enumerate(game.gates[:4]):
        color = (255, 196 + 50 * pulse, 40) if i == 0 else CYAN
        sprites.append(
            (renderer.project(gate["x"], gate["y"], gate["z"])[2], 0, gate, color)
        )

    for drone in game.drones:
        sprites.append(
            (renderer.project(drone["x"], drone["y"], drone["z"])[2], 1, drone, RED)
        )

    for rock in game.rocks:
        depth = renderer.project(rock["x"], rock["y"], rock["z"])[2]
        sprites.append((depth, 2, rock, None))

    for bolt in game.bolts:
        depth = renderer.project(bolt["x"], bolt["y"], bolt["z"])[2]
        sprites.append((depth, 4, bolt, None))

    for cell in game.cells:
        depth = renderer.project(cell["x"], cell["y"], cell["z"])[2]
        sprites.append((depth, 5, cell, GREEN))

    for p in game.fx.items:
        if p["age"] >= 0.0:
            sprites.append(
                (renderer.project(p["x"], p["y"], p["z"])[2] - 3.0, 3, p, None)
            )

    for _, kind, item, color in sorted(sprites, key=lambda s: -s[0]):
        if kind == 0:
            renderer.draw_ring(frame, item, color)
        elif kind == 1:
            renderer.draw_ball(frame, item, DRONE_RADIUS, color)
        elif kind == 2:
            renderer.draw_rock(frame, item)
        elif kind == 4:
            renderer.draw_puff(frame, item, 9.0, (255, 70, 40), 0.9, 1.0, 5.0)
            renderer.draw_puff(frame, item, 3.5, (255, 230, 190), 1.0, 1.0, 2.0)
        elif kind == 5:
            renderer.draw_ball(frame, item, 7.0 + 2.5 * pulse, color)
        else:
            radius, tint, opacity, glow, least = Particles.look(item)
            renderer.draw_puff(frame, item, radius, tint, opacity, glow, least)

    return renderer.finish(frame, roll), roll


def draw_gate_cue(img, draw, renderer, game, roll):
    """Brackets around the next gate, or an arrow on the rim when it is out of view."""
    w, h, ui = renderer.w, renderer.h, renderer.ui
    gate, dist, bearing = game.gate_geometry()
    hit, side, depth = renderer.project(gate["x"], gate["y"], gate["z"])
    line = max(1, int(round(ui)))
    if hit is not None:
        gx, gy = renderer.to_screen(hit[0], hit[1], roll)
        if 8 < gx < w - 8 and 8 < gy < h - 8:
            r = clamp(gate["r"] * hit[2] + 6.0 * ui, 9.0 * ui, h * 0.45)
            c = r * 0.45
            for sx, sy in ((-1, -1), (1, -1), (-1, 1), (1, 1)):
                px, py = gx + sx * r, gy + sy * r
                draw.line([(px, py), (px - sx * c, py)], fill=AMBER, width=line)
                draw.line([(px, py), (px, py - sy * c)], fill=AMBER, width=line)

            text = "%d m" % (round(dist / 10) * 10)
            renderer.label(img, (gx + r + 2 * ui, gy), text, AMBER, anchor="lm")
            return

    dz = gate["z"] - game.alt
    ang = math.atan2(side, depth) if depth > 1.0 else math.copysign(math.pi / 2, side)
    vx = math.sin(ang)
    vy = -clamp(dz / max(dist, 1.0), -1.0, 1.0)
    cr, sr = math.cos(roll), math.sin(roll)
    vx, vy = vx * cr + vy * sr, -vx * sr + vy * cr
    n = math.hypot(vx, vy) or 1.0
    vx, vy = vx / n, vy / n
    edge = 16 * ui
    reach = min(
        (w * 0.5 - edge) / max(abs(vx), 1e-3), (h * 0.5 - edge) / max(abs(vy), 1e-3)
    )
    ax, ay = w * 0.5 + vx * reach, h * 0.5 + vy * reach
    tip = (ax + vx * 9 * ui, ay + vy * 9 * ui)
    left = (ax - vy * 7 * ui, ay + vx * 7 * ui)
    right = (ax + vy * 7 * ui, ay - vx * 7 * ui)
    draw.polygon([tip, left, right], fill=AMBER, outline=(0, 0, 0))


def draw_menu(img, renderer, game):
    w, h = renderer.w, renderer.h
    cx = w * 0.5
    img = Image.blend(img, Image.new("RGB", img.size, (6, 10, 20)), 0.42)
    renderer.label(img, (cx, h * 0.17), "GATE RUNNER", AMBER, size=34, anchor="mm")
    renderer.label(
        img, (cx, h * 0.28), "A Serial Studio Flight Game", WHITE, size=12, anchor="mm"
    )
    if int(game.clock * 2.5) % 2 == 0:
        renderer.label(
            img, (cx, h * 0.50), "PRESS FIRE TO START", AMBER, size=20, anchor="mm"
        )

    hint = "Fly through the gates. Shoot the drones. Mind the asteroids."
    renderer.label(img, (cx, h * 0.68), hint, CYAN, size=12, anchor="mm")
    renderer.label(
        img, (cx, h * 0.76), "Best  %d" % game.best, WHITE, size=12, anchor="mm"
    )
    keys = "Fire: Start      Menu: Back Here"
    renderer.label(img, (cx, h * 0.92), keys, GREEN, size=11, anchor="mm")
    return img


def draw_hud(img, renderer, game, roll):
    w, h, ui = renderer.w, renderer.h, renderer.ui
    cx, cy = w * 0.5, h * 0.5
    draw = ImageDraw.Draw(img)
    line = max(1, int(round(ui)))

    if game.tracer > 0.0:
        f = 1.0 - game.tracer / 0.09
        for gun_x in (w * 0.30, w * 0.70):
            x0 = gun_x + (cx - gun_x) * (0.25 + 0.6 * f)
            y0 = h + (cy - h) * (0.25 + 0.6 * f)
            x1 = gun_x + (cx - gun_x) * (0.45 + 0.6 * f)
            y1 = h + (cy - h) * (0.45 + 0.6 * f)
            draw.line([(x0, y0), (x1, y1)], fill=(255, 240, 150), width=2 * line)

    if game.state == FLYING:
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            ends = [
                (cx + dx * 5 * ui, cy + dy * 5 * ui),
                (cx + dx * 14 * ui, cy + dy * 14 * ui),
            ]
            draw.line(ends, fill=(0, 0, 0), width=3 * line)
            draw.line(ends, fill=GREEN, width=line)

        draw.ellipse([cx - ui, cy - ui, cx + ui, cy + ui], fill=GREEN)
        draw_gate_cue(img, draw, renderer, game, roll)

    edge = 6 * ui
    renderer.label(img, (edge, 4 * ui), "SCORE %d" % game.score, WHITE)
    if game.combo > 1:
        renderer.label(img, (edge, 22 * ui), "x%d" % game.combo, AMBER)

    if game.state == FLYING:
        renderer.label(img, (cx, 4 * ui), "SECTOR %d" % game.level, CYAN, anchor="ma")

    urgent = game.state == FLYING and game.time_left < 10.0
    clock = "TIME %.0f" % math.ceil(game.time_left)
    renderer.label(
        img, (w - edge, 4 * ui), clock, (255, 90, 70) if urgent else WHITE, anchor="ra"
    )
    hull = "HULL %d%%" % game.hull
    renderer.label(
        img, (w - edge, 22 * ui), hull, RED if game.hull < 40 else WHITE, anchor="ra"
    )

    banner = ""
    sub = ""
    if game.state == GAME_OVER:
        banner = "GAME OVER"
        sub = "Score %d   Best %d   Fire: Again   Menu: Title" % (game.score, game.best)
    elif game.message_clock > 0.0:
        sub = game.message

    if banner:
        renderer.label(img, (cx, h * 0.28), banner, WHITE, size=26, anchor="mm")

    if sub:
        renderer.label(img, (cx, h * 0.28 + 26 * ui), sub, (255, 226, 120), anchor="mm")

    return img


def render(renderer, game):
    img, roll = draw_world(renderer, game)
    if game.state == MENU:
        return draw_menu(img, renderer, game)

    if game.state == GAME_OVER:
        img = Image.blend(img, Image.new("RGB", img.size, (10, 12, 20)), 0.45)
    elif game.shield > 1.2:
        img = Image.blend(img, Image.new("RGB", img.size, (255, 80, 50)), 0.3)

    return draw_hud(img, renderer, game, roll)


# ------------------------------------------------------------------------------
# Link
# ------------------------------------------------------------------------------


class Link:
    def __init__(self, host, port, command_port):
        self.addr = (host, port)
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.sock.bind(("0.0.0.0", command_port))
        self.sock.setblocking(False)
        self.pending = b""

    def send(self, data):
        try:
            for offset in range(0, len(data), CHUNK_SIZE):
                self.sock.sendto(data[offset : offset + CHUNK_SIZE], self.addr)
        except OSError:
            pass

    def commands(self):
        """Every complete "KEY value" line received since the last call."""
        while True:
            try:
                data, _ = self.sock.recvfrom(4096)
            except OSError:
                break

            self.pending += data

        *lines, self.pending = self.pending.split(b"\n")
        self.pending = self.pending[-256:]
        for line in lines:
            parts = line.decode("ascii", "ignore").split()
            if not parts:
                continue

            try:
                value = float(parts[1]) if len(parts) > 1 else 1.0
            except ValueError:
                continue

            yield parts[0].upper(), value


# ------------------------------------------------------------------------------
# Main
# ------------------------------------------------------------------------------


def snapshot(renderer, game, args):
    """Flies the course with the autopilot's hands and saves the last frame."""
    dt = 1.0 / args.fps
    if not args.menu:
        game.start_course(FLYING)

    frames = int(args.seconds * args.fps)
    start = time.perf_counter()
    for _ in range(frames):
        if game.state == FLYING:
            c = game.autopilot()
            game.inputs.update(ROLL=c[0] * 100, PITCH=c[1] * 100, THR=70.0)
            game.fire = c[6]

        game.step(dt)
        img = render(renderer, game)

    elapsed = time.perf_counter() - start
    img.save(args.snapshot)
    rate = frames / elapsed
    print(
        "%d frames in %.2f s (%.1f FPS), wrote %s"
        % (frames, elapsed, rate, args.snapshot)
    )


def main():
    parser = argparse.ArgumentParser(
        description="Gamepad flight game for Serial Studio"
    )
    parser.add_argument("--host", default="127.0.0.1", help="Serial Studio host")
    parser.add_argument(
        "--port", type=int, default=9000, help="UDP port Serial Studio listens on"
    )
    parser.add_argument(
        "--command-port", type=int, default=9001, help="UDP port for commands"
    )
    parser.add_argument("--width", type=int, default=960, help="picture width")
    parser.add_argument("--height", type=int, default=540, help="picture height")
    parser.add_argument("--fps", type=float, default=30.0, help="target frame rate")
    parser.add_argument("--quality", type=int, default=82, help="JPEG quality (1-95)")
    parser.add_argument("--seed", type=int, default=3, help="planet seed")
    parser.add_argument("--no-audio", action="store_true", help="send no sound")
    parser.add_argument(
        "--sound-rate",
        type=int,
        default=SOUND_RATE,
        help="sound samples a second: half the rate of the audio output device",
    )
    parser.add_argument(
        "--snapshot", metavar="FILE", help="render to an image and exit"
    )
    parser.add_argument("--menu", action="store_true", help="snapshot the title")
    parser.add_argument(
        "--seconds", type=float, default=5.0, help="snapshot flight time"
    )
    args = parser.parse_args()

    print("Building the planet...")
    terrain = Terrain(args.seed)
    renderer = Renderer(terrain, args.width, args.height)
    game = Game(args.seed)
    sound = Sound(args.seed, args.sound_rate)

    if args.snapshot:
        snapshot(renderer, game, args)
        return

    link = Link(args.host, args.port, args.command_port)
    print(
        "Sending to %s:%d, commands on UDP %d."
        % (args.host, args.port, args.command_port)
    )
    print("Ctrl+C to stop.")

    period = 1.0 / args.fps
    last = time.perf_counter()
    deadline = last
    fps = None
    timed = 0
    settle_start = last
    try:
        while True:
            now = time.perf_counter()
            dt = min(now - last, 0.1)
            last = now
            timed += 1
            if timed == 1:
                settle_start = now
            elif timed == FPS_SETTLE_FRAMES:
                fps = (timed - 1) / max(now - settle_start, 1e-3)
            elif timed > FPS_SETTLE_FRAMES:
                fps += (1.0 / max(dt, 1e-3) - fps) * 0.1

            for key, value in link.commands():
                game.command(key, value)

            game.step(dt)
            for name, gain in game.sounds:
                sound.play(name, gain)

            game.sounds.clear()
            buf = io.BytesIO()
            render(renderer, game).save(buf, format="JPEG", quality=args.quality)
            link.send(buf.getvalue())
            samples = b"" if args.no_audio else sound.block(game, now)
            link.send(game.telemetry(fps, samples))

            deadline += period
            pause = deadline - time.perf_counter()
            if pause > 0.0:
                time.sleep(pause)
            else:
                deadline = time.perf_counter()
    except KeyboardInterrupt:
        print("\nStopped.")


if __name__ == "__main__":
    main()
