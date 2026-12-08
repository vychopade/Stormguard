#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Generates the hardware diagrams in docs/hardware/img/ (plain SVG).

The diagrams are drawn from the same numbers as the guides: the layout in
docs/hardware/BUILD_GUIDE.md section 4 and the pin tables in
docs/hardware/WIRING_GUIDE.md (which match firmware/pico/src/car.cpp and
rwu.cpp). Change those first, then re-run:

    python3 scripts/hw/make_diagrams.py
"""
from __future__ import annotations

import os
import sys
from xml.sax.saxutils import escape

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "docs", "hardware", "img")

FONT = "DejaVu Sans, Helvetica, Arial, sans-serif"
INK = "#1d2430"
MUTED = "#5b6573"
PAPER = "#ffffff"
COL = {
    "red": "#d22d2d",      # battery + / VBAT_SW
    "black": "#1b1b1b",    # ground
    "orange": "#ef7d12",   # 3V3
    "purple": "#8a3fc7",   # 5 V encoder supply
    "white": "#9aa3ad",    # Pico TX -> Pi RX (drawn light grey with outline)
    "grey": "#5f6b78",     # Pi TX -> Pico RX
    "blue": "#2165d1",     # SDA / encoder B
    "yellow": "#d8a400",   # SCL / L298N direction
    "green": "#1f9a4a",    # encoder A / analog
    "brown": "#8a5a2b",    # enable PWM
    "usb": "#444c56",
}


class Svg:
    def __init__(self, w: int, h: int, title: str, desc: str):
        self.w, self.h = w, h
        self.parts: list[str] = []
        self.title, self.desc = title, desc

    def add(self, s: str) -> None:
        self.parts.append(s)

    def rect(self, x, y, w, h, fill="#f4f6f8", stroke=INK, sw=1.5, rx=4, dash=None, opacity=None):
        d = f' stroke-dasharray="{dash}"' if dash else ""
        o = f' fill-opacity="{opacity}"' if opacity is not None else ""
        self.add(f'<rect x="{x:.1f}" y="{y:.1f}" width="{w:.1f}" height="{h:.1f}" rx="{rx}" '
                 f'fill="{fill}"{o} stroke="{stroke}" stroke-width="{sw}"{d}/>')

    def circle(self, cx, cy, r, fill="none", stroke=INK, sw=1.5, dash=None):
        d = f' stroke-dasharray="{dash}"' if dash else ""
        self.add(f'<circle cx="{cx:.1f}" cy="{cy:.1f}" r="{r:.1f}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}"{d}/>')

    def line(self, x1, y1, x2, y2, stroke=INK, sw=1.5, dash=None):
        d = f' stroke-dasharray="{dash}"' if dash else ""
        self.add(f'<line x1="{x1:.1f}" y1="{y1:.1f}" x2="{x2:.1f}" y2="{y2:.1f}" stroke="{stroke}" stroke-width="{sw}"{d} stroke-linecap="round"/>')

    def wire(self, pts, colour, sw=3.0, dash=None):
        """Polyline wire; 'white' wires get a dark outline so they show."""
        p = " ".join(f"{x:.1f},{y:.1f}" for x, y in pts)
        d = f' stroke-dasharray="{dash}"' if dash else ""
        if colour == "white":
            self.add(f'<polyline points="{p}" fill="none" stroke="{INK}" stroke-width="{sw + 2}" stroke-linejoin="round"/>')
            self.add(f'<polyline points="{p}" fill="none" stroke="#ffffff" stroke-width="{sw}" stroke-linejoin="round"/>')
        else:
            self.add(f'<polyline points="{p}" fill="none" stroke="{COL[colour]}" stroke-width="{sw}"{d} stroke-linejoin="round" stroke-linecap="round"/>')

    def text(self, x, y, s, size=12, anchor="start", weight="normal", fill=INK, italic=False):
        st = ' font-style="italic"' if italic else ""
        self.add(f'<text x="{x:.1f}" y="{y:.1f}" font-size="{size}" text-anchor="{anchor}" '
                 f'font-weight="{weight}" fill="{fill}"{st}>{escape(s)}</text>')

    def lines(self, x, y, rows, size=12, anchor="start", weight="normal", fill=INK, gap=None):
        g = gap or size * 1.3
        for i, r in enumerate(rows):
            self.text(x, y + i * g, r, size, anchor, weight, fill)

    def dot(self, x, y, colour=INK, r=3.5):
        self.add(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{r}" fill="{COL.get(colour, colour)}"/>')

    def resistor_h(self, x, y, length, label, colour=INK):
        """Horizontal resistor body centred on (x, y)."""
        self.rect(x - length / 2, y - 7, length, 14, fill="#fff7e6", stroke=colour, sw=1.5, rx=3)
        self.text(x, y + 4, label, 10, "middle", "bold")

    def resistor_v(self, x, y, length, label, colour=INK, label_side="right"):
        self.rect(x - 7, y - length / 2, 14, length, fill="#fff7e6", stroke=colour, sw=1.5, rx=3)
        if label_side == "right":
            self.text(x + 11, y + 4, label, 10, "start", "bold")
        else:
            self.text(x - 11, y + 4, label, 10, "end", "bold")

    def gnd(self, x, y, label="GND"):
        self.line(x, y, x, y + 8, COL["black"], 2)
        self.line(x - 9, y + 8, x + 9, y + 8, COL["black"], 2)
        self.line(x - 6, y + 12, x + 6, y + 12, COL["black"], 2)
        self.line(x - 3, y + 16, x + 3, y + 16, COL["black"], 2)
        if label:
            self.text(x, y + 29, label, 9, "middle", fill=MUTED)

    def save(self, name: str) -> str:
        head = (f'<svg xmlns="http://www.w3.org/2000/svg" width="{self.w}" height="{self.h}" '
                f'viewBox="0 0 {self.w} {self.h}" font-family="{FONT}" role="img">\n'
                f'<title>{escape(self.title)}</title>\n<desc>{escape(self.desc)}</desc>\n'
                f'<rect width="100%" height="100%" fill="{PAPER}"/>\n')
        body = "\n".join(self.parts)
        path = os.path.join(OUT, name)
        with open(path, "w", encoding="utf-8") as f:
            f.write(head + body + "\n</svg>\n")
        return path


def header(s: Svg, title: str, sub: str) -> None:
    s.text(24, 34, title, 20, weight="bold")
    s.text(24, 56, sub, 12, fill=MUTED)


# ---------------------------------------------------------------- car top
def car_top() -> str:
    S = 2.0  # px per mm
    s = Svg(1060, 760, "StormGuard car, top view of both decks",
            "Lower and upper plate, 250 x 150 mm, positions from BUILD_GUIDE.md section 4. Nose at the top.")
    header(s, "Car layout, top view (scale 2 px = 1 mm)",
           "Positions from BUILD_GUIDE.md §4: x from the centre line (left = seen from behind), y from the rear edge. Nose at the top.")

    def panel(ox, title):
        # ox = x of the plate centre line; plate top (nose, y=250) at oy
        oy = 120

        def P(x, y):
            return ox + x * S, oy + (250 - y) * S

        s.text(ox, 100, title, 15, "middle", "bold")
        x0, y0 = P(-75, 250)
        s.rect(x0, y0, 150 * S, 250 * S, fill="#f3e7d3", stroke="#8a6a3e", sw=2, rx=6)
        # centre line, NOSE/REAR
        s.line(ox, y0 + 4, ox, y0 + 250 * S - 4, "#b49a74", 1, "6 5")
        s.text(ox, y0 - 8, "NOSE ▲", 11, "middle", "bold", MUTED)
        s.text(ox, y0 + 250 * S + 18, "REAR", 11, "middle", "bold", MUTED)
        for px, py in [(-65, 10), (65, 10), (-65, 240), (65, 240)]:
            cx, cy = P(px, py)
            s.circle(cx, cy, 5, "#ffffff", "#8a6a3e", 1.5)
        return P

    # ---- lower plate
    P = panel(250, "Lower plate (1/4 in plywood)")
    # wheels and motors under the plate (dashed)
    for side in (-1, 1):
        wx, wy = P(side * 90, 30)
        s.rect(wx - 13 * S, wy - 32.5 * S, 26 * S, 65 * S, fill="#2b2f36", stroke=INK, sw=1.5, rx=6)
    lx, ly = P(-90, 30)
    s.text(lx, ly + 32.5 * S + 16, "65 mm wheel", 10, "middle")
    # batteries on top
    for x1, x2, lab in [(-68, -5, "3×AA holder A"), (5, 68, "3×AA holder B")]:
        p1 = P(x1, 75)
        p2 = P(x2, 15)
        s.rect(p1[0], p1[1], p2[0] - p1[0], p2[1] - p1[1], fill="#d9ecff", stroke=INK, sw=1.5)
        s.text((p1[0] + p2[0]) / 2, (p1[1] + p2[1]) / 2 + 4, lab, 10, "middle", "bold")
    for side in (-1, 1):
        mx1, my1 = P(side * 76, 100)
        mx2, my2 = P(side * 54, 20)
        s.rect(min(mx1, mx2), my1, abs(mx2 - mx1), my2 - my1, fill="none", stroke="#b07800", sw=1.8, dash="5 4")
    a1 = P(-75, 30)
    a2 = P(75, 30)
    s.line(a1[0] - 40, a1[1], a2[0] + 40, a2[1], "#c03030", 1, "3 3")
    s.text(a2[0] + 60, a2[1] - 6, "axle line", 10, "start", fill="#c03030")
    s.text(a2[0] + 60, a2[1] + 8, "y = 30", 10, "start", fill="#c03030")
    rx_, ry_ = P(0, 0)
    s.text(rx_, ry_ + 34, "FIT0450 motors (dashed) hang under the plate on corner braces, bodies pointing forward", 10, "middle", fill="#8a5a00")
    p1, p2 = P(-65, 150), P(65, 80)
    s.rect(p1[0], p1[1], p2[0] - p1[0], p2[1] - p1[1], fill="#e3e8ee", stroke=INK, sw=1.5)
    s.text((p1[0] + p2[0]) / 2, (p1[1] + p2[1]) / 2 + 4, "USB-C power bank (zip ties)", 11, "middle", "bold")
    # caster (under)
    ccx, ccy = P(0, 205)
    s.circle(ccx, ccy, 19 * S, "none", INK, 1.5, "5 4")
    s.text(ccx, ccy + 4, "caster", 10, "middle")
    s.text(ccx, ccy + 16, "(under)", 9, "middle", fill=MUTED)
    # L298N
    p1, p2 = P(-65, 205), P(-20, 160)
    s.rect(p1[0], p1[1], p2[0] - p1[0], p2[1] - p1[1], fill="#ffd2d2", stroke=INK, sw=1.5)
    s.lines((p1[0] + p2[0]) / 2, p1[1] + 34, ["L298N", "heatsink up"], 10, "middle", "bold")
    # Wago area
    p1, p2 = P(25, 230), P(70, 160)
    s.rect(p1[0], p1[1], p2[0] - p1[0], p2[1] - p1[1], fill="#e7f6e7", stroke=INK, sw=1.5)
    s.lines((p1[0] + p2[0]) / 2, p1[1] + 40, ["Wagos", "fuse holder", "C1, D1 (TVS)"], 10, "middle", "bold")
    # line sensors under the nose
    for x in (-24, 0, 24):
        p1 = P(x - 7, 252)
        s.rect(p1[0], p1[1], 14 * S, 16 * S, fill="#c9f0f0", stroke=INK, sw=1.2, dash="4 3", opacity=0.8)
    lsx, lsy = P(75, 245)
    s.lines(lsx + 10, lsy, ["3 × TCRT5000 under", "the nose, x = −24, 0,", "+24; face 4–6 mm", "above the floor"], 10)
    # cable hole
    hx, hy = P(-40, 155)
    s.circle(hx, hy, 9, "#ffffff", INK, 1.5)
    s.text(hx - 12, hy + 4, "cable hole", 9, "end")

    # ---- upper plate
    P = panel(790, "Upper plate (1/4 in), on ~40 mm pillars")
    # breadboard
    p1, p2 = P(-65, 235), P(-10, 70)
    s.rect(p1[0], p1[1], p2[0] - p1[0], p2[1] - p1[1], fill="#fbfbfb", stroke=INK, sw=1.5)
    s.lines((p1[0] + p2[0]) / 2, p1[1] + 130, ["830-point", "breadboard"], 10, "middle", "bold")
    # Pico at the rear end of the breadboard (51 x 21 mm)
    q1, q2 = P(-48, 122), P(-27, 72)
    s.rect(q1[0], q1[1], q2[0] - q1[0], q2[1] - q1[1], fill="#3b8f4d", stroke=INK, sw=1.5, rx=2)
    s.lines((q1[0] + q2[0]) / 2, q1[1] + 40, ["Pico 2", "#1"], 9, "middle", "bold", "#ffffff")
    # lamps at the front end
    for i, c in enumerate(("#2ea44f", "#e0a100", "#d22d2d")):
        lx, ly = P(-55 + i * 15, 222)
        s.circle(lx, ly, 7, c, INK, 1)
    lx, ly = P(-10, 222)
    s.text(lx + 4, ly - 14, "lamps", 9, "start", fill=MUTED)
    # ToF
    p1, p2 = P(-10, 250), P(10, 237)
    s.rect(p1[0], p1[1], p2[0] - p1[0], p2[1] - p1[1], fill="#cfe0ff", stroke=INK, sw=1.5)
    tx_, ty_ = P(75, 245)
    s.lines(tx_ + 10, ty_, ["VL53L1X ToF at the", "front edge, looking", "forward, nothing", "in its view"], 10)
    # Pi
    p1, p2 = P(5, 205), P(70, 110)
    s.rect(p1[0], p1[1], p2[0] - p1[0], p2[1] - p1[1], fill="#ffe0e8", stroke=INK, sw=1.5)
    s.lines((p1[0] + p2[0]) / 2, p1[1] + 80, ["Raspberry Pi 5", "in its case", "(header toward", "the breadboard)"], 10, "middle", "bold")
    # E-stop box
    p1, p2 = P(-5, 100), P(75, 20)
    s.rect(p1[0], p1[1], p2[0] - p1[0], p2[1] - p1[1], fill="#ffe94d", stroke=INK, sw=1.5)
    bx, by = (p1[0] + p2[0]) / 2, (p1[1] + p2[1]) / 2
    s.circle(bx, by, 20 * S, "#d22d2d", INK, 1.5)
    s.text(bx, by + 4, "E-STOP", 11, "middle", "bold", "#ffffff")
    # cable hole
    hx, hy = P(-40, 40)
    s.circle(hx, hy, 9, "#ffffff", INK, 1.5)
    s.text(hx, hy + 24, "cable hole", 9, "middle")
    # UART jumpers Pi -> breadboard (indicative)
    a = P(5, 190)
    b = P(-5, 190)
    s.wire([(a[0], a[1]), (b[0], b[1])], "grey", 2)

    # legend
    y = 690
    s.text(24, y, "Dashed = mounted under the plate. Pillar holes (○) at (±65, 10) and (±65, 240), drilled through both plates together.", 11, fill=MUTED)
    s.text(24, y + 18, "Not to scale in height. Wheel and motor outlines are approximate; check your parts against them before drilling (🔍).", 11, fill=MUTED)
    s.text(24, y + 36, "Generated by scripts/hw/make_diagrams.py from BUILD_GUIDE.md §4.", 11, fill=MUTED)
    return s.save("car-top.svg")


# ---------------------------------------------------------------- car side
def car_side() -> str:
    S = 2.0
    s = Svg(1000, 1190, "StormGuard car, side view and the test stand",
            "Side view from the left with heights, and the same car on the test stand with blocks.")
    header(s, "Car side view (from the left, nose to the right; scale 2 px = 1 mm)",
           "Heights marked ≈ are estimates: measure your ride height H (BUILD_GUIDE.md §5.3) and use it for the stand.")

    def car(ox, floor, H, title, stand=False):
        # ox = x of the rear edge, floor = y of the floor
        def P(y_mm, z_mm):
            return ox + y_mm * S, floor - z_mm * S

        s.text(24, floor - 450 - (40 if stand else 0), title, 15, "start", "bold")
        s.line(ox - 40, floor, ox + 300 * S, floor, INK, 2)
        for i in range(0, int(340 * S), 14):
            s.line(ox - 40 + i, floor, ox - 50 + i, floor + 10, "#9aa3ad", 1)
        lift = 0
        if stand:
            lift = 15 + 5  # wheels in the air by at least 10 mm plus margin
            for y1, y2 in ((-15, 23), (110, 150)):
                b1 = P(y1, H + lift)
                b2 = P(y2, 0)
                s.rect(b1[0], b1[1], b2[0] - b1[0], b2[1] - b1[1], fill="#c8a46a", stroke="#7a5a2a", sw=1.5, rx=2)
            b1 = P(150, H + lift)
            s.text(b1[0] + 30, b1[1] + 70, "blocks", 10, "start", "bold")
            s.text(b1[0] + 30, b1[1] + 84, "≥ H + 15 mm", 10, "start", "bold")
        z0 = H + lift  # underside of the lower plate
        # wheel and motor
        wcx, wcy = P(30, 32.5 + lift)
        s.circle(wcx, wcy, 32.5 * S, "#2b2f36", INK, 1.5)
        s.circle(wcx, wcy, 8, "#9aa3ad", INK, 1)
        m1 = P(20, z0)
        m2 = P(100, 32.5 + lift - 11)
        s.rect(m1[0], m1[1], m2[0] - m1[0], m2[1] - m1[1], fill="#ffe28a", stroke=INK, sw=1, opacity=0.6)
        # caster
        c1 = P(205, z0)
        s.line(c1[0], c1[1], c1[0], P(205, 9 + lift)[1], INK, 3)
        cc = P(205, 9 + lift)
        s.circle(cc[0], cc[1], 9 * S, "#6b7280", INK, 1.5)
        # line sensors
        for dy in (0,):
            l1 = P(232, z0)
            l2 = P(248, 5 + lift)
            s.line(l1[0] + 6, l1[1], l1[0] + 6, l2[1] - 12, "#9aa3ad", 3)
            s.rect(l1[0], l2[1] - 14, l2[0] - l1[0], 14, fill="#c9f0f0", stroke=INK, sw=1.2)
        # lower plate
        lp1 = P(0, z0 + 6)
        lp2 = P(250, z0)
        s.rect(lp1[0], lp1[1], lp2[0] - lp1[0], lp2[1] - lp1[1], fill="#d9b98a", stroke="#8a6a3e", sw=1.5, rx=1)
        # lower deck parts
        top = z0 + 6
        for y1, y2, h, lab, fill in ((15, 75, 16, "cells", "#d9ecff"), (80, 150, 25, "power bank", "#e3e8ee"),
                                      (160, 205, 27, "L298N", "#ffd2d2"), (208, 232, 12, "Wagos", "#e7f6e7")):
            r1 = P(y1, top + h)
            r2 = P(y2, top)
            s.rect(r1[0], r1[1], r2[0] - r1[0], r2[1] - r1[1], fill=fill, stroke=INK, sw=1.2, rx=2)
            s.text((r1[0] + r2[0]) / 2, r2[1] - 6, lab, 9, "middle", "bold")
        # pillars
        pil = 40
        for y in (10, 240):
            q1 = P(y - 2.5, top + pil)
            q2 = P(y + 2.5, top)
            s.rect(q1[0], q1[1], q2[0] - q1[0], q2[1] - q1[1], fill="#f5f5f5", stroke=INK, sw=1, rx=1)
        # upper plate
        ut = top + pil
        up1 = P(0, ut + 5)
        up2 = P(250, ut)
        s.rect(up1[0], up1[1], up2[0] - up1[0], up2[1] - up1[1], fill="#d9b98a", stroke="#8a6a3e", sw=1.5, rx=1)
        ut += 5
        for y1, y2, h, lab, fill in ((70, 235, 10, "breadboard + Pico", "#fbfbfb"), (110, 205, 30, "Pi 5 (case)", "#ffe0e8")):
            r1 = P(y1, ut + h)
            r2 = P(y2, ut)
            s.rect(r1[0], r1[1], r2[0] - r1[0], r2[1] - r1[1], fill=fill, stroke=INK, sw=1.2, rx=2, opacity=0.85)
        r = P(160, ut + 30)
        s.text(r[0], r[1] + 18, "Pi 5", 9, "middle", "bold")
        # E-stop box + button
        e1 = P(20, ut + 60)
        e2 = P(100, ut)
        s.rect(e1[0], e1[1], e2[0] - e1[0], e2[1] - e1[1], fill="#ffe94d", stroke=INK, sw=1.2, rx=2)
        b1 = P(40, ut + 75)
        b2 = P(80, ut + 60)
        s.rect(b1[0], b1[1], b2[0] - b1[0], b2[1] - b1[1], fill="#d22d2d", stroke=INK, sw=1.2, rx=8)
        s.text((e1[0] + e2[0]) / 2, (e1[1] + e2[1]) / 2 + 4, "E-stop", 10, "middle", "bold")
        # ToF
        t1 = P(240, ut + 22)
        t2 = P(250, ut)
        s.rect(t1[0], t1[1], t2[0] - t1[0], t2[1] - t1[1], fill="#cfe0ff", stroke=INK, sw=1.2, rx=1)
        tx, ty = P(250, ut + 14)
        s.wire([(tx, ty), (tx + 90, ty - 22)], "blue", 1.2, "4 3")
        s.wire([(tx, ty), (tx + 90, ty + 22)], "blue", 1.2, "4 3")
        s.text(tx + 4, ty - 26, "ToF cone 27°", 9, "start", fill=COL["blue"])
        return P, z0, top, ut

    # left: driving
    P, z0, top, ut = car(200, 540, 58, "On the floor (driving)")
    # dimension H
    d = P(110, 0)
    d2 = P(110, z0)
    s.line(d[0], d[1], d2[0], d2[1], "#c03030", 1.2)
    s.text(d[0] + 5, (d[1] + d2[1]) / 2 + 4, "H ≈ 50–65 mm", 10, "start", "bold", "#c03030")
    s.text(d[0] + 5, (d[1] + d2[1]) / 2 + 17, "(measure)", 9, "start", fill="#c03030")
    w = P(30, 0)
    s.text(w[0], w[1] + 26, "axle y = 30", 10, "middle")
    c = P(205, 0)
    s.text(c[0] + 8, c[1] + 26, "caster y ≈ 205", 10, "end")
    l = P(240, 0)
    s.text(l[0], l[1] + 26, "sensors 4–6 mm", 10, "middle")
    s.text(l[0], l[1] + 39, "above the floor", 10, "middle")
    pz = P(255, top)
    pz2 = P(255, top + 45)
    pz = P(-5, top)
    pz2 = P(-5, top + 40)
    s.line(pz[0] - 4, pz[1], pz2[0] - 4, pz2[1], MUTED, 1)
    s.text(pz[0] - 10, (pz[1] + pz2[1]) / 2 + 4, "pillars ≈ 40 mm", 10, "end", fill=MUTED)
    s.text(P(0, 0)[0] - 20, P(0, 0)[1] + 26, "REAR", 10, "middle", "bold", MUTED)
    s.text(P(250, 0)[0] + 10, P(250, 0)[1] - 6, "NOSE ►", 10, "start", "bold", MUTED)

    # right: on the stand
    P2, z02, _, _ = car(200, 1080, 58, "On the test stand (wheels in the air)", stand=True)
    w = P2(30, 0)
    s.line(w[0], w[1], w[0], P2(30, 20)[1], "#c03030", 1.2)
    s.text(w[0] - 70, w[1] - 30, "≥ 10 mm air", 10, "end", "bold", "#c03030")
    s.text(w[0] - 70, w[1] - 16, "under the tyre", 10, "end", "bold", "#c03030")
    s.text(24, 1130, "Upper deck: E-stop box, breadboard with the car Pico (the low strip), Pi 5, ToF. Blocks under the rear edge and at y ≈ 110–150, never under a motor or the caster.", 11, "start", fill=MUTED)
    s.text(24, 1160, "Generated by scripts/hw/make_diagrams.py. Heights of the parts are estimates for the drawing only.", 11, fill=MUTED)
    return s.save("car-side.svg")


# ---------------------------------------------------------------- Pico helper
class Pico:
    """A Pico 2 drawn USB-up. Pin 1 top-left, 1-20 down the left, 21-40 up the right."""

    def __init__(self, s: Svg, x: float, y: float, label: str, pitch: float = 24, w: float = 200, name_pin: int = 12):
        self.s, self.x, self.y, self.p = s, x, y, pitch
        self.w = w
        self.h = 19 * pitch + 40
        s.rect(x, y, self.w, self.h, fill="#3b8f4d", stroke=INK, sw=2, rx=6)
        s.rect(x + self.w / 2 - 18, y - 12, 36, 20, fill="#c0c6cc", stroke=INK, sw=1.5, rx=3)
        s.text(x + self.w / 2, y - 18, "USB", 10, "middle", "bold", MUTED)
        s.lines(x + self.w / 2, y + 20 + (name_pin - 1) * pitch + 4, label.split("\n"), 13, "middle", "bold", "#ffffff")

    def pin(self, n: int):
        if n <= 20:
            return self.x, self.y + 20 + (n - 1) * self.p
        return self.x + self.w, self.y + 20 + (40 - n) * self.p

    def label(self, n: int, name: str, colour=INK):
        px, py = self.pin(n)
        self.s.circle(px, py, 4, "#f2d16b", INK, 1)
        if n <= 20:
            self.s.text(px + 8, py + 4, f"{n} {name}", 10, "start", "bold", "#ffffff")
        else:
            self.s.text(px - 8, py + 4, f"{name} {n}", 10, "end", "bold", "#ffffff")


def block(s: Svg, x, y, w, h, title, rows=(), fill="#f4f6f8"):
    s.rect(x, y, w, h, fill=fill, stroke=INK, sw=1.5, rx=6)
    s.text(x + 10, y + 18, title, 12, "start", "bold")
    s.lines(x + 10, y + 34, list(rows), 10, fill=MUTED)


# ---------------------------------------------------------------- car logic
def wiring_car_logic() -> str:
    s = Svg(1240, 1000, "StormGuard car logic wiring",
            "Car Pico 2 pins to the Pi 5 UART, ToF, lamps, encoders with dividers, line sensors, PC817 sense and L298N control pins.")
    header(s, "Car logic wiring: Pico 2 #1 (env car, L298N)",
           "Physical pin number first, then the GPIO name. Rows U, T, L, E, M, S, K, P are the tables in WIRING_GUIDE.md. 3.3 V logic everywhere except the 5 V encoder supply.")
    pk = Pico(s, 600, 150, "Pico 2 #1 (CAR)\nUSB up, pin 1 top-left", name_pin=12)
    used = {1: "GP0 TX", 2: "GP1 RX", 3: "GND", 4: "GP2 SDA", 5: "GP3 SCL", 9: "GP6", 10: "GP7", 11: "GP8",
            14: "GP10", 15: "GP11", 16: "GP12", 17: "GP13", 18: "GND", 19: "GP14", 20: "GP15",
            21: "GP16", 22: "GP17", 24: "GP18", 25: "GP19", 26: "GP20", 31: "GP26", 32: "GP27",
            34: "GP28", 36: "3V3 OUT", 38: "GND", 40: "VBUS 5V"}
    for n, name in used.items():
        pk.label(n, name)
    L = pk.x
    R = pk.x + pk.w

    # Pi header (U1-U3)
    block(s, 60, 140, 200, 100, "Raspberry Pi 5 header", ["pin 10  GPIO15 RXD0", "pin 8   GPIO14 TXD0", "pin 6   GND", "🔍 do the UART check first"], "#ffe0e8")
    for n, (bx, by), col, lab in ((1, (260, 175), "white", "U1 TX→RX"), (2, (260, 191), "grey", "U2 RX←TX"), (3, (260, 207), "black", "U3 GND")):
        px, py = pk.pin(n)
        s.wire([(bx, by), (440, by), (440, py), (px, py)], col, 2.5)
        s.text(480, py - 5, lab, 10, "start", "bold")
    s.text(60, 258, "U4: Pi USB-A → Pico micro-USB (data cable): powers the Pico", 10, fill=MUTED)

    # ToF (T1-T4)
    block(s, 60, 280, 200, 72, "VL53L1X ToF (0x29)", ["STEMMA QT cable 4209", "red → 3V3 rail, black → GND rail"], "#cfe0ff")
    for n, by, col, lab in ((4, 310, "blue", "T3 SDA"), (5, 326, "yellow", "T4 SCL")):
        px, py = pk.pin(n)
        s.wire([(260, by), (420, by), (420, py), (px, py)], col, 2.5)
        s.text(480, py - 5, lab, 10, "start", "bold")

    # Lamps (L1-L3) with 330R
    block(s, 60, 368, 200, 80, "Status lamps", ["LED long leg to the resistor,", "short leg → GND rail", "green / yellow / red"], "#f4f6f8")
    for n, col, lab in ((9, "#2ea44f", "L1"), (10, "#e0a100", "L2"), (11, "#d22d2d", "L3")):
        px, py = pk.pin(n)
        s.add(f'<polyline points="260,{py:.1f} {px:.1f},{py:.1f}" fill="none" stroke="{col}" stroke-width="2.5"/>')
        s.resistor_h(360, py, 44, "330 Ω")
        s.text(480, py - 5, lab, 10, "start", "bold")

    # Encoders (E1-E6) with dividers
    block(s, 60, 470, 200, 130, "FIT0450 encoders", ["+ (pin 6) → 5 V row (VBUS 40)", "GND (pin 5) → GND rail", "🔍 measure the pinout first", "outputs are 5 V: always", "through the divider"], "#ffe28a")
    for n, col, lab in ((14, "green", "E1 left A"), (15, "blue", "E2 left B"), (16, "green", "E3 right A"), (17, "blue", "E4 right B")):
        px, py = pk.pin(n)
        s.wire([(260, py), (px, py)], col, 2.5)
        s.resistor_h(300, py, 46, "3.3 kΩ")
        nx = 350 + (n - 14) * 25
        s.dot(nx, py, col)
        s.wire([(nx, py), (nx, 640)], col, 1.6)
        s.text(480, py - 5, lab, 10, "start", "bold")
    for i in range(4):
        nx = 350 + i * 25
        s.resistor_v(nx, 662, 30, "", INK)
        s.wire([(nx, 677), (nx, 700)], "black", 1.6)
    s.line(350, 700, 425, 700, COL["black"], 2)
    s.gnd(387, 700, "")
    s.text(336, 662, "4.7 kΩ ×4", 10, "end", "bold")
    s.text(60, 715, "Crossing wires without a dot are not connected.", 10, fill=MUTED)
    s.text(60, 625, "Divider: 5 V × 4.7 / (3.3 + 4.7) ≈ 2.9 V at the pin.", 10, fill=MUTED)
    s.text(60, 640, "T6: 2.5–3.1 V pass; > 3.3 V unplug; < 2.2 V stop and ask.", 10, fill=MUTED)

    # L298N control (M1-M6)
    lx0, ly0 = 400, 800
    block(s, lx0, ly0, 620, 110, "",
          ["", "", "ENA/ENB jumper caps REMOVED; 5 V regulator jumper ON; the 5V screw terminal stays EMPTY.",
           "Header order on the module may differ: 🔍 read the print (often ENA IN1 IN2 IN3 IN4 ENB).",
           "OUT1/OUT2 left motor, OUT3/OUT4 right motor, power: wiring-power.svg"], "#ffd2d2")
    s.text(lx0 + 290, ly0 + 18, "L298N control header (F-M jumpers)", 12, "middle", "bold")
    hdr = {"ENA": 490, "IN1": 540, "IN2": 840, "ENB": 885, "IN3": 935, "IN4": 975}
    for nm, hx in hdr.items():
        s.rect(hx - 16, ly0 + 22, 32, 16, fill="#ffffff", stroke=INK, sw=1, rx=2)
        s.text(hx, ly0 + 34, nm, 9, "middle", "bold")
    routes = ((19, "ENA", "brown", "M1"), (20, "IN1", "yellow", "M2"), (21, "IN2", "yellow", "M3"),
              (22, "ENB", "brown", "M4"), (24, "IN3", "yellow", "M5"), (25, "IN4", "yellow", "M6"))
    for n, nm, col, lab in routes:
        px, py = pk.pin(n)
        hx = hdr[nm]
        s.wire([(px, py), (hx, py), (hx, ly0 + 22)], col, 2.5)
        if n <= 20:
            s.text(hx - 4, py - 6, lab, 10, "end", "bold")
        else:
            s.text(hx + 4, py - 6, lab, 10, "start", "bold")
    # pull-downs
    for nm, side in (("ENA", -1), ("ENB", 1)):
        hx = hdr[nm]
        ny = 740
        s.dot(hx, ny, "brown")
        bx = hx + side * 28
        s.wire([(hx, ny), (bx, ny)], "brown", 1.6)
        s.resistor_v(bx, ny + 18, 24, "10 kΩ", INK, "left" if side < 0 else "right")
        s.gnd(bx, ny + 30, "")
    s.text(hdr["ENA"] - 34, 735, "pull-down", 9, "end", fill=MUTED)
    s.text(hdr["ENB"] + 34, 735, "pull-down", 9, "start", fill=MUTED)

    # Right side: rails (P1-P3)
    for n, col, lab in ((40, "purple", "P3 → 5 V encoder row (NOT a rail)"), (38, "black", "P2 → breadboard GND rail"),
                        (36, "orange", "P1 → breadboard 3V3 rail")):
        px, py = pk.pin(n)
        s.wire([(px, py), (930, py)], col, 2.5)
        s.text(940, py + 4, lab, 11, "start", "bold")
    s.text(940, pk.pin(38)[1] + 18, "P4: one black wire GND rail → GND_M (b) Wago", 10, fill=MUTED)

    # Line sensors S1-S3
    block(s, 1010, 330, 220, 118, "3 × TCRT5000 (AO pin)", ["S1 left  → pin 31 GP26 ADC0", "S2 centre → pin 32 GP27 ADC1",
                                                          "S3 right → pin 34 GP28 ADC2", "VCC → 3V3 rail (never 5 V)",
                                                          "GND → GND rail; DO unused"], "#c9f0f0")
    for n, by, lab in ((34, 368, "S3"), (32, 384, "S2"), (31, 400, "S1")):
        px, py = pk.pin(n)
        rx = {34: 960, 32: 945, 31: 930}[n]
        s.wire([(px, py), (rx, py), (rx, by), (1010, by)], "green", 2.5)
        s.text(R + 60, py - 5, lab, 10, "start", "bold")

    # PC817 K1-K5
    block(s, 1010, 470, 220, 150, "PC817 E-stop sense", ["pin 4 collector → pin 26 GP20", "pin 3 emitter → GND rail",
                                                       "pin 1 anode ← 1 kΩ ← VBAT_SW", "pin 2 cathode → GND_M (b)",
                                                       "1N4148 across 1–2, band on 1", "GP20 LOW = motor power present",
                                                       "GP20 HIGH = E-stop pressed /", "fuse blown / battery flat"], "#e7f6e7")
    px, py = pk.pin(26)
    s.wire([(px, py), (1010, py)], "grey", 2.5)
    s.text(R + 60, py - 5, "K4 ESTOP", 10, "start", "bold")

    # unused
    s.text(R + 10, pk.pin(29)[1] + 4, "GP4/GP5 (6, 7) unconnected", 9, "start", fill=MUTED)

    s.text(24, 950, "Never: 5 V into any Pico or Pi pin (only the encoders are 5 V, always through dividers); a motor on a GPIO; VBUS or VSYS on the 3V3 rail.", 11, "start", "bold", "#c03030")
    s.text(24, 972, "Generated by scripts/hw/make_diagrams.py from WIRING_GUIDE.md §1–§4 (pins checked against firmware/pico/src/car.cpp).", 11, fill=MUTED)
    return s.save("wiring-car-logic.svg")


# ---------------------------------------------------------------- power
def wiring_power() -> str:
    s = Svg(1240, 880, "StormGuard power wiring",
            "Battery, fuse, E-stop, Wagos, TVS, capacitor, L298N power and motors, PC817 sense, grounding, and the logic supply.")
    header(s, "Power wiring: motor side (6 × AA NiMH) and logic side (power bank)",
           "Motor current flows only through Wagos, the fuse holder, the E-stop and screw terminals: never the breadboard. Wire with cells OUT and the E-stop PRESSED.")

    def wago(x, y, name, sub, ways, sub_dy=60):
        w = 26 * ways + 20
        s.rect(x, y, w, 44, fill="#f0f0f0", stroke=INK, sw=1.5, rx=4)
        for i in range(ways):
            s.rect(x + 10 + i * 26, y + 6, 18, 12, fill="#f28c28", stroke=INK, sw=1, rx=2)
        s.text(x + w / 2, y + 34, name, 11, "middle", "bold")
        if sub:
            s.text(x + w / 2, y + sub_dy, sub, 10, "middle", fill=MUTED)
        return w

    # ---- row 1: the series chain
    y = 120
    block(s, 40, y, 130, 60, "Holder A", ["3 × AA, 3.6–4.2 V"], "#d9ecff")
    wago(200, y + 8, "W1", "series join", 3)
    block(s, 330, y, 130, 60, "Holder B", ["3 × AA, 3.6–4.2 V"], "#d9ecff")
    wago(490, y + 8, "W2", "battery +", 3)
    s.rect(615, y + 15, 100, 30, fill="#fff7e6", stroke=INK, sw=1.5, rx=12)
    s.text(665, y + 35, "FUSE T3A", 11, "middle", "bold")
    s.text(665, y + 68, "5×20 time-lag,", 10, "middle", fill=MUTED)
    s.text(665, y + 81, "in-line holder", 10, "middle", fill=MUTED)
    wago(740, y + 8, "W3", "fuse → E-stop", 3)
    s.rect(865, y - 5, 110, 70, fill="#ffe94d", stroke=INK, sw=1.5, rx=6)
    s.circle(920, y + 18, 14, "#d22d2d", INK, 1.5)
    s.text(920, y + 55, "E-STOP 1 NC", 11, "middle", "bold")
    ym = y + 30
    s.wire([(170, ym), (200, ym)], "red", 3)
    s.text(172, ym - 8, "A+", 10, "start", "bold")
    s.wire([(298, ym), (330, ym)], "black", 3)
    s.text(328, ym - 8, "B−", 10, "end", "bold")
    s.wire([(460, ym), (490, ym)], "red", 3)
    s.text(462, ym - 8, "B+", 10, "start", "bold")
    s.wire([(588, ym), (615, ym)], "red", 3)
    s.wire([(715, ym), (740, ym)], "red", 3)
    s.wire([(838, ym), (865, ym)], "red", 3)
    s.text(1012, y + 10, "released = closed", 10, "start", fill=MUTED)
    s.text(1012, y + 24, "pressed = open", 10, "start", fill=MUTED)
    s.text(1012, y + 40, "in SERIES, never across", 10, "start", "bold", "#c03030")
    s.text(80, y + 100, "Across A− … B+: 7.2–8.4 V (≈ 4 V means one holder is reversed).", 10, fill=MUTED)

    # ---- VBAT_SW
    vx, vy = 990, 290
    vw = wago(vx, vy, "V = VBAT_SW", "", 5)
    s.wire([(975, ym), (1000, ym), (1000, 250), (1010, 250), (1010, vy)], "red", 3)
    s.text(1020, 270, "E-stop wire 2", 10, "start", fill=MUTED)

    # ---- L298N and motors
    block(s, 600, 270, 230, 130, "L298N (power side)", ["+12V (VS) ← VBAT_SW (M7)", "GND ← GND_M (a) (M8)", "5V terminal: leave EMPTY",
                                                        "OUT1/OUT2 → left motor", "OUT3/OUT4 → right motor"], "#ffd2d2")
    s.wire([(vx, vy + 22), (830, vy + 22)], "red", 3)
    s.text(840, vy + 16, "M7 red", 10, "start", "bold")
    for i, (lab, yy) in enumerate((("Left FIT0450", 280), ("Right FIT0450", 350))):
        s.circle(420, yy + 20, 22, "#ffe28a", INK, 1.5)
        s.text(420, yy + 24, "M", 13, "middle", "bold")
        s.text(380, yy + 24, lab, 10, "end", "bold")
        s.wire([(442, yy + 12), (600, yy + 12)], "usb", 2)
        s.wire([(442, yy + 28), (600, yy + 28)], "usb", 2)
    s.text(520, 285, "OUT1/OUT2 (M10, M11)", 9, "middle", fill=MUTED)
    s.text(520, 355, "OUT3/OUT4 (M12, M13)", 9, "middle", fill=MUTED)
    s.text(420, 420, "motor cables only from OUT1–OUT4, never a GPIO", 10, "middle", "bold", "#c03030")

    # ---- C1, D1 between V and Ga
    gx, gy = 990, 520
    wago(gx, gy, "Ga = GND_M (a)", "", 5)
    s.wire([(1020, vy + 44), (1020, 395)], "red", 2)
    s.rect(1008, 395, 24, 44, fill="#2c4a7a", stroke=INK, sw=1, rx=4)
    s.wire([(1020, 439), (1020, gy)], "black", 2)
    s.text(1002, 408, "C1 100 µF 35 V", 10, "end", "bold")
    s.text(1002, 422, "long leg (+) to V,", 10, "end", fill=MUTED)
    s.text(1002, 436, "stripe (−) to Ga", 10, "end", fill=MUTED)
    s.wire([(1075, vy + 44), (1075, 400)], "red", 2)
    s.rect(1065, 400, 20, 34, fill="#222222", stroke=INK, sw=1, rx=2)
    s.rect(1065, 400, 20, 7, fill="#dddddd", stroke=INK, sw=0.5, rx=0)
    s.wire([(1075, 434), (1075, gy)], "black", 2)
    s.text(1090, 410, "D1 P6KE12A", 10, "start", "bold")
    s.text(1090, 424, "BAND to V", 10, "start", "bold", "#c03030")
    s.text(1090, 438, "(backwards = short)", 10, "start", fill=MUTED)

    # M8 and holder A− into Ga
    s.wire([(gx, gy + 14), (760, gy + 14), (760, 400)], "black", 3)
    s.text(770, gy + 8, "M8 black", 10, "start", "bold")
    s.wire([(gx, gy + 32), (60, gy + 32), (60, 180)], "black", 3)
    s.text(70, gy + 26, "holder A − → Ga", 10, "start", "bold")

    # ---- PC817 sense, K1 from V
    s.wire([(vx + vw, vy + 22), (1200, vy + 22), (1200, 640)], "red", 2)
    s.resistor_v(1200, 590, 34, "1 kΩ", INK, "left")
    s.text(1206, 560, "K1", 10, "start", "bold")
    block(s, 950, 640, 270, 140, "PC817 (on the breadboard)", ["K1: VBAT_SW → 1 kΩ → pin 1 (anode)", "K2: pin 2 (cathode) → GND_M (b)",
                                                               "K3: 1N4148 across 1–2, band on 1", "K4: pin 4 → Pico GP20 (pin 26)",
                                                               "K5: pin 3 → breadboard GND rail", "The only battery wire on the", "breadboard: use a row far from the Pico"], "#e7f6e7")

    # ---- Gb, link, P4, K2
    bx, by = 640, 640
    wago(bx, by, "Gb", "GND_M (b): the ONE logic↔motor joint", 3)
    s.wire([(1040, gy + 44), (1040, 610), (700, 610), (700, by)], "black", 3)
    s.text(870, 604, "link Ga → Gb", 10, "middle", "bold")
    s.wire([(950, 670), (738, 670)], "black", 2)
    s.text(845, 664, "K2", 10, "middle", "bold")
    s.wire([(640, 662), (520, 662)], "black", 3)
    s.text(512, 658, "P4: one black wire", 11, "end", "bold")
    s.text(512, 673, "to the breadboard GND rail", 11, "end", "bold")

    # ---- logic side
    block(s, 40, 720, 560, 100, "Logic side (separate supply)", [
        "5 V 3 A power bank → USB-C → Raspberry Pi 5",
        "Pi USB-A → micro-USB data cable → car Pico 2 (Pico + encoders, < 200 mA est.)",
        "Pico 3V3 OUT (pin 36) → 3V3 rail: ToF, line sensors (~80–110 mA est.)",
        "Logic and motor grounds meet only through P4 at Gb."], "#f4f6f8")

    s.text(24, 860, "Generated by scripts/hw/make_diagrams.py from WIRING_GUIDE.md §4.2, §5, §6 and POWER_GUIDE.md.", 11, fill=MUTED)
    return s.save("wiring-power.svg")


# ---------------------------------------------------------------- RWU
def wiring_rwu() -> str:
    s = Svg(1120, 730, "Roadside Weather Unit wiring",
            "RWU Pico 2 with BME280 on I2C0, DS18B20 on GP22 with a 4.7 k pull-up, YL-69 powered from GP21 and read on GP26.")
    header(s, "Roadside Weather Unit: Pico 2 #2 (env rwu), second breadboard",
           "USB to the laptop gives power and data. Rows R1–R14 in WIRING_GUIDE.md §7 (pins checked against firmware/pico/src/rwu.cpp).")
    pk = Pico(s, 430, 140, "Pico 2 #2 (RWU)\nUSB up, pin 1 top-left", name_pin=16)
    used = {6: "GP4 SDA", 7: "GP5 SCL", 27: "GP21", 29: "GP22", 31: "GP26", 36: "3V3 OUT", 38: "GND"}
    for n, name in used.items():
        pk.label(n, name)
    R = pk.x + pk.w
    s.text(pk.x + pk.w / 2, 112, "R14: micro-USB data cable → laptop", 11, "middle", "bold")

    # BME280
    block(s, 60, 230, 230, 110, "Adafruit BME280 (0x77)", ["STEMMA QT cable 4209", "R3 red → 3V3 rail", "R4 black → GND rail",
                                                         "on a card ~10 cm above the tile,", "out of the spray"], "#cfe0ff")
    for n, by, col, lab in ((6, 300, "blue", "R5 SDA"), (7, 316, "yellow", "R6 SCL")):
        px, py = pk.pin(n)
        s.wire([(290, by), (380, by), (380, py), (px, py)], col, 2.5)
        s.text(390, py - 5, lab, 10, "start", "bold")

    # rails
    for n, col, lab in ((38, "black", "R2 → GND rail"), (36, "orange", "R1 → 3V3 rail")):
        px, py = pk.pin(n)
        s.wire([(px, py), (720, py)], col, 2.5)
        s.text(730, py + 4, lab, 11, "start", "bold")

    # YL-69
    block(s, 790, 280, 270, 120, "YL-69 fork + comparator board", ["R10 VCC ← GP21 (switched, NOT the rail)", "R11 GND → GND rail",
                                                                   "R12 AO → GP26 / ADC0", "DO unused; R13 fork ↔ board cable",
                                                                   "fork flat on the tile's far edge"], "#c9f0f0")
    px, py = pk.pin(31)
    s.wire([(px, py), (790, py)], "green", 2.5)
    s.text(R + 12, py - 5, "R12 AO", 10, "start", "bold")
    px, py = pk.pin(27)
    s.wire([(px, py), (680, py), (680, 640), (1090, 640), (1090, 330), (1060, 330)], "orange", 2.5)
    s.text(R + 12, py - 5, "R10 WET-PWR", 10, "start", "bold")
    s.text(890, 634, "R10: GP21 powers the probe 2 ms per sample", 10, "middle", fill=MUTED)

    # DS18B20
    block(s, 790, 420, 270, 120, "DS18B20 waterproof probe", ["R7 red → 3V3 rail", "R8 black → GND rail", "R9 yellow (data) → GP22",
                                                            "🔍 check the probe's colours", "tip on the tile with thermal paste"], "#ffe28a")
    px, py = pk.pin(29)
    s.wire([(px, py), (790, py)], "yellow", 2.5)
    s.text(R + 12, py - 5, "R9 1-Wire", 10, "start", "bold")
    s.dot(730, py, "yellow")
    s.wire([(730, py), (730, py + 14)], "yellow", 2)
    s.resistor_v(730, py + 30, 30, "4.7 kΩ", INK, "right")
    s.wire([(730, py + 45), (730, py + 60)], "orange", 2)
    s.text(740, py + 64, "to 3V3", 10, "start", "bold", COL["orange"])
    s.text(740, py + 15, "pull-up", 9, "start", fill=MUTED)

    # tile sketch
    s.rect(80, 450, 230, 150, fill="#e9edf1", stroke=INK, sw=1.5, rx=2)
    s.text(195, 470, "ceramic tile (~30 cm), the 'road'", 11, "middle", "bold")
    s.rect(110, 520, 60, 10, fill="#9aa3ad", stroke=INK, sw=1, rx=4)
    s.text(140, 545, "DS18B20 tip", 10, "middle")
    s.rect(230, 500, 14, 60, fill="#c9a227", stroke=INK, sw=1, rx=2)
    s.rect(254, 500, 14, 60, fill="#c9a227", stroke=INK, sw=1, rx=2)
    s.text(250, 580, "YL-69 fork", 10, "middle")
    s.text(195, 620, "Only the tile goes into the freezer.", 11, "middle", "bold", "#c03030")

    s.text(24, 705, "Generated by scripts/hw/make_diagrams.py. The laptop forwards frames to the car on TCP 7601 (rwu_forward.py on Windows, or the bridge on Linux/macOS).", 11, fill=MUTED)
    return s.save("wiring-rwu.svg")


# ---------------------------------------------------------------- plates
def plates_drilling() -> str:
    """Step 1 of the build: what to mark and drill on each plate."""
    S = 2.0
    s = Svg(1060, 860, "StormGuard plates, marking and drilling",
            "Both 250 x 150 mm plates seen from the top, nose up, with the centre line, axle line, "
            "pillar holes and cable holes dimensioned in millimetres.")
    header(s, "Step 1: mark and drill the plates (top view, nose up, 2 px = 1 mm)",
           "Starting positions from BUILD_GUIDE.md §4–§5. Dry-lay your parts first and move a hole that lands under a part.")
    RED = "#c03030"

    def dim_h(x1, x2, y, label):
        s.line(x1, y, x2, y, RED, 1)
        for x in (x1, x2):
            s.line(x, y - 5, x, y + 5, RED, 1)
        s.text((x1 + x2) / 2, y - 6, label, 10, "middle", "bold", RED)

    def dim_v(x, y1, y2, label, side="end"):
        s.line(x, y1, x, y2, RED, 1)
        for y in (y1, y2):
            s.line(x - 5, y, x + 5, y, RED, 1)
        dx = -6 if side == "end" else 6
        s.text(x + dx, (y1 + y2) / 2 + 4, label, 10, side, "bold", RED)

    def plate(ox, title, cable, extras):
        oy = 640  # rear edge
        def P(x, y):
            return ox + x * S, oy - y * S
        s.text(ox, 100, title, 15, "middle", "bold")
        x0, y0 = P(-75, 250)
        s.rect(x0, y0, 150 * S, 250 * S, fill="#f3e7d3", stroke="#8a6a3e", sw=2, rx=3)
        s.line(ox, y0 + 4, ox, oy - 4, "#8a6a3e", 1.2, "6 5")
        s.text(ox + 6, oy - 340, "centre line", 10, "start", fill=MUTED)
        s.text(ox, y0 - 8, "NOSE ▲", 11, "middle", "bold", MUTED)
        s.text(ox, oy + 18, "REAR", 11, "middle", "bold", MUTED)
        for px, py in [(-65, 10), (65, 10), (-65, 240), (65, 240)]:
            cx, cy = P(px, py)
            s.circle(cx, cy, 4, "#ffffff", INK, 1.8)
        a, b = P(-65, 240), P(65, 240)
        s.text(b[0] - 8, b[1] + 22, "pillar hole", 10, "end", fill=INK)
        s.text(b[0] - 8, b[1] + 35, "1/8 in", 10, "end", "bold")
        # 10 mm insets on one corner
        r1, r2 = P(65, 240), P(75, 240)
        dim_h(r1[0], r2[0], r1[1] - 14, "10")
        t1, t2 = P(65, 250), P(65, 240)
        dim_v(t1[0] + 22, t1[1], t2[1], "10", "start")
        # plate size
        l1, l2 = P(-75, 0), P(75, 0)
        dim_h(l1[0], l2[0], oy + 40, "150 mm")
        h1, h2 = P(-75, 0), P(-75, 250)
        dim_v(h1[0] - 26, h2[1], h1[1], "250 mm")
        # cable hole
        cx, cy = P(*cable)
        s.circle(cx, cy, 10, "#ffffff", INK, 1.8)
        s.text(cx + 14, cy - 2, "cable hole", 10, "start", "bold")
        s.text(cx + 14, cy + 11, "10 mm", 10, "start")
        c0 = P(0, cable[1])
        s.line(cx, cy, c0[0], c0[1], RED, 1, "3 3")
        s.text((cx + c0[0]) / 2, cy + 22, f"{-cable[0]} mm left", 10, "middle", "bold", RED)
        b0 = P(cable[0], 0)
        dim_v(cx - 24, cy, b0[1], f"{cable[1]} mm", "end")
        extras(P)

    def lower_extras(P):
        a1, a2 = P(-75, 30), P(75, 30)
        s.line(a1[0] - 30, a1[1], a2[0] + 30, a2[1], RED, 1.5, "6 4")
        s.text(a2[0] + 34, a2[1] + 4, "axle line", 10, "start", "bold", RED)
        r0 = P(75, 0)
        dim_v(r0[0] + 18, a2[1], r0[1], "30 mm", "start")
        for x in (-24, 0, 24):
            hx, hy = P(x, 240)
            s.circle(hx, hy, 3.5, "#ffffff", "#8a8f96", 1.2, "2 2")
        hx, hy = P(0, 240)
        s.text(hx, hy + 18, "sensor holes: step 4 (later)", 9, "middle", fill=MUTED)
        cx, cy = P(0, 205)
        s.circle(cx, cy, 38, "none", "#8a8f96", 1.2, "5 4")
        s.text(cx, cy + 4, "caster: step 3", 9, "middle", fill=MUTED)
        s.text(P(0, 120)[0], P(0, 120)[1], "write NOSE, REAR and \u201cthis side up\u201d", 10, "middle", fill=MUTED)

    def upper_extras(P):
        x1, y1 = P(-5, 100)
        x2, y2 = P(75, 20)
        s.rect(x1, y1, x2 - x1, y2 - y1, fill="none", stroke="#8a8f96", sw=1.2, dash="5 4")
        s.text((x1 + x2) / 2, (y1 + y2) / 2 + 4, "E-stop box: step 4", 9, "middle", fill=MUTED)
        s.text(P(0, 150)[0], P(0, 150)[1], "drill clamped to the lower plate", 10, "middle", fill=MUTED)

    plate(270, "Lower plate", (-40, 155), lower_extras)
    plate(790, "Upper plate", (-40, 40), upper_extras)
    s.lines(24, 760, [
        "Order: 1) cut both plates 250 × 150 mm; 2) draw the centre line and, on the lower plate, the axle line 30 mm from the rear;",
        "3) clamp the plates together, edges flush, and drill the four 1/8 in pillar holes through both; 4) drill each plate's 10 mm cable hole.",
        "Grey dashed outlines are drilled in later steps. Generated by scripts/hw/make_diagrams.py.",
    ], 11, fill=MUTED)
    return s.save("plates-drilling.svg")


def main() -> int:
    os.makedirs(OUT, exist_ok=True)
    for fn in (plates_drilling, car_top, car_side, wiring_car_logic, wiring_power, wiring_rwu):
        print(os.path.relpath(fn(), os.getcwd()))
    return 0


if __name__ == "__main__":
    sys.exit(main())
