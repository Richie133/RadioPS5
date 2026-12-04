#!/usr/bin/env python3
# RadioPS5 - generates the launcher icon (icon0.png, 512x512) and the home
# screen backgrounds (pic0.dds / pic1.dds, 3840x2160 BC7) on Linux.
# The BC7 encoder below is a small mode-6 encoder (one subset, 4-bit indices),
# which is plenty for smooth artwork. SPDX-License-Identifier: GPL-3.0-or-later
import math
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

SANS_B = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
SANS = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"


def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(len(a)))


def vgrad(w, h, top, bottom):
    t = np.linspace(0, 1, h)[:, None, None]
    top = np.array(top, float)[None, None, :]
    bottom = np.array(bottom, float)[None, None, :]
    arr = top + (bottom - top) * t
    return np.repeat(arr, w, axis=1)


def rounded_mask(size, radius):
    m = Image.new("L", size, 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, size[0] - 1, size[1] - 1], radius, fill=255)
    return m


def draw_radio(d, cx, cy, s, body=(240, 244, 250), ink=(30, 60, 110)):
    """A chunky 2009 'web 2.0' transistor radio glyph."""
    w, h = s * 1.0, s * 0.62
    x0, y0 = cx - w / 2, cy - h / 2 + s * 0.08
    # antenna
    d.line([(x0 + w * 0.22, y0 + 4), (x0 + w * 0.62, y0 - s * 0.34)], fill=body, width=int(s * 0.045))
    d.ellipse([x0 + w * 0.62 - s * 0.04, y0 - s * 0.38, x0 + w * 0.62 + s * 0.04, y0 - s * 0.30], fill=body)
    d.rounded_rectangle([x0, y0, x0 + w, y0 + h], radius=int(s * 0.1), fill=body)
    # speaker
    r = h * 0.32
    scx, scy = x0 + w * 0.3, y0 + h * 0.55
    d.ellipse([scx - r, scy - r, scx + r, scy + r], fill=ink)
    for k in range(3):
        rr = r * (0.8 - k * 0.25)
        d.ellipse([scx - rr, scy - rr, scx + rr, scy + rr], outline=body, width=max(2, int(s * 0.012)))
    # dial window
    dx0, dy0 = x0 + w * 0.56, y0 + h * 0.2
    d.rounded_rectangle([dx0, dy0, dx0 + w * 0.36, dy0 + h * 0.28], radius=int(s * 0.03), fill=(255, 190, 70))
    for i in range(9):
        tx = dx0 + w * 0.03 + i * w * 0.036
        d.line([(tx, dy0 + h * 0.06), (tx, dy0 + h * (0.14 if i % 2 else 0.2))], fill=(90, 40, 0), width=2)
    d.line([(dx0 + w * 0.22, dy0 + 4), (dx0 + w * 0.22, dy0 + h * 0.28 - 4)], fill=(210, 30, 20), width=4)
    # knobs
    for i in range(2):
        kx = dx0 + w * (0.08 + i * 0.2)
        ky = y0 + h * 0.72
        d.ellipse([kx - s * 0.05, ky - s * 0.05, kx + s * 0.05, ky + s * 0.05], fill=ink)


def make_icon(path):
    S = 512
    base = vgrad(S, S, (78, 160, 245), (18, 70, 160))
    img = Image.fromarray(base.astype(np.uint8), "RGB").convert("RGBA")
    d = ImageDraw.Draw(img)
    # Soft aurora swoosh.
    sw = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    sd = ImageDraw.Draw(sw)
    for i in range(40):
        y = 330 + i * 2
        sd.arc([-200, y - 300, S + 200, y + 260], 200, 340, fill=(180, 240, 255, 6), width=3)
    img = Image.alpha_composite(img, sw)
    d = ImageDraw.Draw(img)
    # Sound waves.
    for k in range(3):
        r = 150 + k * 46
        d.arc([S / 2 - r, 250 - r, S / 2 + r, 250 + r], 300, 340, fill=(255, 255, 255, 150 - k * 35), width=14)
        d.arc([S / 2 - r, 250 - r, S / 2 + r, 250 + r], 200, 240, fill=(255, 255, 255, 150 - k * 35), width=14)
    draw_radio(d, S / 2, 260, 300)
    # Label.
    f = ImageFont.truetype(SANS_B, 66)
    t = "RadioPS5"
    tw = d.textlength(t, font=f)
    d.text(((S - tw) / 2 + 3, 418 + 3), t, font=f, fill=(0, 30, 80, 160))
    d.text(((S - tw) / 2, 418), t, font=f, fill=(255, 255, 255, 255))
    # Glass highlight across the top half (the 2009 look).
    gl = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    gd = ImageDraw.Draw(gl)
    gd.ellipse([-S * 0.4, -S * 0.75, S * 1.4, S * 0.48], fill=(255, 255, 255, 52))
    img = Image.alpha_composite(img, gl)
    # Full-bleed square: the PS5 home screen applies its own tile shape.
    img.convert("RGB").save(path)


def make_background(variant):
    W, H = 3840, 2160
    if variant == 0:
        top, bottom = (14, 22, 58), (120, 74, 126)  # dusk
    else:
        top, bottom = (6, 10, 28), (30, 40, 86)  # night
    arr = vgrad(W, H, top, bottom)
    img = Image.fromarray(arr.astype(np.uint8), "RGB").convert("RGBA")
    rng = np.random.default_rng(7)
    d = ImageDraw.Draw(img)
    for _ in range(900):
        x, y = rng.integers(0, W), rng.integers(0, int(H * 0.65))
        b = int(rng.integers(120, 255))
        r = 1 if rng.random() < 0.9 else 3
        d.ellipse([x - r, y - r, x + r, y + r], fill=(255, 255, 240, b))
    # Aurora swooshes.
    sw = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    sd = ImageDraw.Draw(sw)
    for band in range(3):
        pts = []
        for x in range(0, W + 40, 40):
            fx = x / W
            y = H * (0.56 + band * 0.07) + math.sin(fx * 3.1 + band * 1.7) * (140 + band * 60) - fx * 240
            pts.append((x, y))
        for k in range(26, 0, -2):
            sd.line(pts, fill=(160, 220, 255, 5 + band), width=k * 6)
    sw = sw.filter(ImageFilter.GaussianBlur(12))
    img = Image.alpha_composite(img, sw)
    d = ImageDraw.Draw(img)
    # Hills.
    hill = []
    for x in range(0, W + 20, 20):
        fx = x / W
        hill.append((x, H * 0.86 + math.sin(fx * 5 + 1) * 60 + math.sin(fx * 13) * 18))
    d.polygon(hill + [(W, H), (0, H)], fill=(8, 18, 16, 255))
    # FM dial strip.
    dx0, dy0, dw, dh = 360, 1180, W - 720, 300
    dial = Image.new("RGBA", (dw, dh), (0, 0, 0, 0))
    dd = ImageDraw.Draw(dial)
    dd.rounded_rectangle([0, 0, dw - 1, dh - 1], 30, fill=(255, 190, 80, 230), outline=(90, 50, 10, 255), width=6)
    f = ImageFont.truetype(SANS_B, 54)
    for i, mhz in enumerate(range(88, 110, 2)):
        x = 120 + i * (dw - 240) / 10
        dd.line([(x, 70), (x, 170)], fill=(60, 30, 0, 255), width=7)
        tw = dd.textlength(str(mhz), font=f)
        dd.text((x - tw / 2, 186), str(mhz), font=f, fill=(60, 30, 0, 255))
        for k in range(1, 5):
            xx = x + k * (dw - 240) / 50
            if i < 10:
                dd.line([(xx, 120), (xx, 170)], fill=(60, 30, 0, 255), width=3)
    nx = 120 + (101.3 - 88) / 20 * (dw - 240)
    dd.line([(nx, 24), (nx, dh - 24)], fill=(220, 30, 20, 255), width=10)
    img.alpha_composite(dial, (dx0, dy0))
    d = ImageDraw.Draw(img)
    # Title.
    f = ImageFont.truetype(SANS_B, 260)
    t = "RadioPS5"
    tw = d.textlength(t, font=f)
    d.text(((W - tw) / 2 + 8, 520 + 8), t, font=f, fill=(0, 0, 0, 120))
    d.text(((W - tw) / 2, 520), t, font=f, fill=(255, 255, 255, 255))
    f2 = ImageFont.truetype(SANS, 84)
    sub = "Internet radio  -  FM tuner  -  VLC visuals  -  Soulseek"
    sw2 = d.textlength(sub, font=f2)
    d.text(((W - sw2) / 2, 840), sub, font=f2, fill=(200, 225, 255, 255))
    return img.convert("RGB")


# ---------------------------------------------------------------- BC7 mode 6
WEIGHTS4 = np.array([0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64], dtype=np.int32)


def bc7_encode(img):
    a = np.asarray(img.convert("RGB"), dtype=np.int32)
    H, W, _ = a.shape
    blocks = a.reshape(H // 4, 4, W // 4, 4, 3).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 3)
    n = blocks.shape[0]
    lo = np.zeros(n, dtype=np.uint64)
    hi = np.zeros(n, dtype=np.uint64)

    def put(val, offset, width):
        nonlocal lo, hi
        val = val.astype(np.uint64) & np.uint64((1 << width) - 1)
        if offset + width <= 64:
            lo |= val << np.uint64(offset)
        elif offset >= 64:
            hi |= val << np.uint64(offset - 64)
        else:
            lw = 64 - offset
            lo |= (val & np.uint64((1 << lw) - 1)) << np.uint64(offset)
            hi |= val >> np.uint64(lw)

    chunk = 16384
    e0_all = np.zeros((n, 3), np.int32)
    e1_all = np.zeros((n, 3), np.int32)
    idx_all = np.zeros((n, 16), np.int32)
    for s in range(0, n, chunk):
        b = blocks[s:s + chunk]
        mn = b.min(axis=1)
        mx = b.max(axis=1)
        # p-bit = 1 on both endpoints (keeps alpha at exactly 255).
        q0 = np.clip(np.round((mn - 1) / 2), 0, 127).astype(np.int32)
        q1 = np.clip(np.round((mx - 1) / 2), 0, 127).astype(np.int32)
        c0 = q0 * 2 + 1
        c1 = q1 * 2 + 1
        pal = ((64 - WEIGHTS4)[None, :, None] * c0[:, None, :] + WEIGHTS4[None, :, None] * c1[:, None, :] + 32) >> 6
        err = ((b[:, :, None, :] - pal[:, None, :, :]) ** 2).sum(axis=3)
        idx = err.argmin(axis=2).astype(np.int32)
        flip = idx[:, 0] >= 8
        q0f = np.where(flip[:, None], q1, q0)
        q1f = np.where(flip[:, None], q0, q1)
        idx = np.where(flip[:, None], 15 - idx, idx)
        e0_all[s:s + chunk] = q0f
        e1_all[s:s + chunk] = q1f
        idx_all[s:s + chunk] = idx
    put(np.full(n, 1 << 6), 0, 7)  # mode 6
    off = 7
    for ch in range(3):
        put(e0_all[:, ch], off, 7)
        off += 7
        put(e1_all[:, ch], off, 7)
        off += 7
    put(np.full(n, 127), off, 7)
    off += 7
    put(np.full(n, 127), off, 7)
    off += 7
    put(np.ones(n), off, 1)
    off += 1
    put(np.ones(n), off, 1)
    off += 1
    put(idx_all[:, 0], off, 3)
    off += 3
    for i in range(1, 16):
        put(idx_all[:, i], off, 4)
        off += 4
    assert off == 128
    out = np.empty((n, 2), dtype="<u8")
    out[:, 0] = lo
    out[:, 1] = hi
    return out.tobytes(), W, H


def bc7_decode_check(data, W, H, ref):
    """Decodes our own mode-6 blocks to measure quality (PSNR)."""
    raw = np.frombuffer(data, dtype="<u8").reshape(-1, 2)
    lo, hi = raw[:, 0].astype(object), raw[:, 1].astype(object)
    sample = range(0, len(lo), max(1, len(lo) // 4000))
    errs = []
    refb = np.asarray(ref.convert("RGB"), np.int32).reshape(H // 4, 4, W // 4, 4, 3).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 3)
    for k in sample:
        v = int(lo[k]) | (int(hi[k]) << 64)
        assert v & 0x7F == 0x40
        pos = 7
        e = []
        for _ in range(8):
            e.append((v >> pos) & 0x7F)
            pos += 7
        p0 = (v >> pos) & 1
        p1 = (v >> (pos + 1)) & 1
        pos += 2
        c0 = [e[0] * 2 + p0, e[2] * 2 + p0, e[4] * 2 + p0]
        c1 = [e[1] * 2 + p1, e[3] * 2 + p1, e[5] * 2 + p1]
        for i in range(16):
            w = 3 if i == 0 else 4
            ix = (v >> pos) & ((1 << w) - 1)
            pos += w
            wt = WEIGHTS4[ix]
            px = [((64 - wt) * c0[c] + wt * c1[c] + 32) >> 6 for c in range(3)]
            errs.append(sum((px[c] - refb[k, i, c]) ** 2 for c in range(3)) / 3)
    mse = sum(errs) / len(errs)
    return 10 * math.log10(255 * 255 / max(mse, 1e-9))


def write_dds(path, data, W, H):
    hdr = bytearray(148)
    hdr[0:4] = b"DDS "
    struct.pack_into("<IIIIIII", hdr, 4, 124, 0xA1007, H, W, len(data), 0, 1)
    struct.pack_into("<II4s", hdr, 76, 32, 0x4, b"DX10")
    struct.pack_into("<I", hdr, 108, 0x1000)
    struct.pack_into("<IIIII", hdr, 128, 98, 3, 0, 1, 0)
    with open(path, "wb") as f:
        f.write(hdr)
        f.write(data)


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "sce_sys"
    make_icon(f"{out}/icon0.png")
    for i, name in enumerate(("pic0", "pic1")):
        img = make_background(i)
        img.save(f"{out}/{name}-source.png")
        data, W, H = bc7_encode(img)
        print(f"{name}: PSNR {bc7_decode_check(data, W, H, img):.1f} dB")
        write_dds(f"{out}/{name}.dds", data, W, H)
    print("assets written to", out)


if __name__ == "__main__":
    main()
