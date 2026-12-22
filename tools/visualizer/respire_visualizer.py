#!/usr/bin/env python3
"""Respire visualizer: a live view of what the breath controller measures and sends.

    python respire_visualizer.py                    find the device on the local network
    python respire_visualizer.py --ip 192.168.0.42  talk to the device at this address
    python respire_visualizer.py --demo             simulated data, no device needed

The device only answers when "Answer the visualizer app" is ticked in its settings page,
http://respire.local/ (or it was built with useVisualizer = true in respire.ino). Off by default.
Install what it needs with: pip install -r requirements.txt
"""

import argparse
import csv
import math
import os
import random
import struct
import sys
import time
from datetime import datetime

import numpy as np
from PySide6 import QtCore, QtGui, QtNetwork, QtWidgets
import pyqtgraph as pg

# ---------------------------------------------------------------------------------------------
# What the device sends. Same layout as respire/visualizer.h: change both together.

PORT = 9750
HELLO = b"RSV1"
DEVICE_NAME = "Respire.local"           # MDNS.begin("Respire") in respire.ino
DATA = struct.Struct("<4sII14f4B")      # struct VizData, 72 bytes
INFO = struct.Struct("<4s13f2H8B")      # struct VizInfo, 68 bytes
INFO_FIELDS = ("rest_low rest_high blow_limit suck_limit rest_noise conversion_ms loops readings "
               "messages errors min_cutoff beta hysteresis oversampling factory_oversampling "
               "flags tilt_flags cc_blow cc_suck cc_tilt_a cc_tilt_b cc_tilt_a_low cc_tilt_b_low").split()

# One row is kept per data packet, with these columns. "raw" = before the filter.
COLUMNS = ("time pressure blow_raw suck_raw blow suck accel_x accel_y accel_z tilt_a tilt_b "
           "blow_sent suck_sent tilt_a_sent tilt_b_sent state tilt_mode sending skipped "
           "past_limit taps").split()
COL = {name: index for index, name in enumerate(COLUMNS)}
CSV_NAMES = dict(time="time_s", pressure="pressure_kpa", accel_x="accel_x_g", accel_y="accel_y_g",
                 accel_z="accel_z_g")

# Colours: one set per theme. Each series keeps its colour everywhere it appears.
THEMES = {
    "dark": dict(page="#0b0b0b", surface="#191919", text="#efefef", text2="#9c9c9c",
                 axis="#474747", border="#303030", raw="#338ced", filtered="#e76624",
                 sent="#00a888", x="#d28e05", y="#e24d8b", z="#0aac23", a="#9887ef", b="#eb6263",
                 warning="#fbb315"),
    "light": dict(page="#f9f9f9", surface="#ffffff", text="#191919", text2="#666666",
                  axis="#c2c2c2", border="#e7e7e7", raw="#257de0", filtered="#f47230",
                  sent="#00b894", x="#f2a600", y="#ee7fac", z="#008a17", a="#6a4ce2", b="#ec4647",
                  warning="#fbb315"),
}


class History:
    """The most recent rows, oldest first."""

    def __init__(self, capacity=60000):
        self.capacity = capacity
        self.rows = np.full((2 * capacity, len(COLUMNS)), np.nan)
        self.end = 0

    def add(self, row):
        if self.end == len(self.rows):          # full: move the newer half to the front
            self.rows[:self.capacity] = self.rows[self.capacity:]
            self.end = self.capacity
        self.rows[self.end] = row
        self.end += 1

    def add_gap(self, when):
        """An empty row, so the lines are not drawn across a hole in the data."""
        self.add([when] + [np.nan] * (len(COLUMNS) - 1))

    def view(self):
        return self.rows[max(0, self.end - self.capacity):self.end]

    def clear(self):
        self.end = 0


def broadcast_addresses():
    """Where to shout the hello while the device's address is not known."""
    found = [QtNetwork.QHostAddress(QtNetwork.QHostAddress.SpecialAddress.Broadcast)]
    flag = QtNetwork.QNetworkInterface.InterfaceFlag
    for interface in QtNetwork.QNetworkInterface.allInterfaces():
        flags = interface.flags()
        if not (flags & flag.IsUp) or (flags & flag.IsLoopBack):
            continue
        for entry in interface.addressEntries():
            address = entry.broadcast()
            if not address.isNull() and address not in found:
                found.append(address)
    return found


class DeviceLink(QtCore.QObject):
    """Asks the device for live data once a second and files what comes back."""

    def __init__(self, history, ip=None, parent=None):
        super().__init__(parent)
        self.history = history
        self.fixed = QtNetwork.QHostAddress(ip) if ip else None
        self.address = None                     # the device, once it has answered
        self.named = []                         # where DEVICE_NAME points, if it is known
        self.started = time.monotonic()
        self.asking_name = False
        self.last_packet = 0.0                  # time.monotonic() of the last packet
        self.info = None                        # latest info packet, as a dict
        self.lost = 0                           # data packets that never arrived
        self.seq = None
        self.micros = 0
        self.now = 0.0                          # device time in seconds since the first packet

        self.sock = QtNetwork.QUdpSocket(self)
        self.sock.bind(QtNetwork.QHostAddress(QtNetwork.QHostAddress.SpecialAddress.AnyIPv4), 0)
        self.sock.readyRead.connect(self.read)
        self.timer = QtCore.QTimer(self, interval=1000)
        self.timer.timeout.connect(self.hello)
        self.timer.start()
        self.hello()

    def silent_for(self):
        return time.monotonic() - self.last_packet

    def hello(self):
        if self.address is not None and self.silent_for() > 10:
            self.address = None                 # lost it: look for it again
        if self.fixed is not None:
            targets = [self.fixed]
        elif self.address is not None:
            targets = [self.address]
        else:
            # not found yet: try the address behind its name, and shout on every network
            targets = self.named + broadcast_addresses()
            if not self.asking_name:
                self.asking_name = True
                QtNetwork.QHostInfo.lookupHost(DEVICE_NAME, self.name_answered)
        for target in targets:
            self.sock.writeDatagram(HELLO, target, PORT)

    def name_answered(self, host):
        self.asking_name = False
        ipv4 = QtNetwork.QAbstractSocket.NetworkLayerProtocol.IPv4Protocol
        self.named = [address for address in host.addresses() if address.protocol() == ipv4]

    def read(self):
        while self.sock.hasPendingDatagrams():
            datagram = self.sock.receiveDatagram()
            packet = datagram.data().data()
            if len(packet) == DATA.size and packet[:4] == b"RSD2":
                self.on_data(DATA.unpack(packet))
            elif len(packet) == INFO.size and packet[:4] == b"RSI2":
                self.info = dict(zip(INFO_FIELDS, INFO.unpack(packet)[1:]))
            else:
                continue
            self.address = QtNetwork.QHostAddress(datagram.senderAddress())
            self.last_packet = time.monotonic()

    def on_data(self, fields):
        (_, seq, micros, pressure, blow_raw, suck_raw, blow, suck, accel_x, accel_y, accel_z,
         tilt_a, tilt_b, blow_sent, suck_sent, tilt_a_sent, tilt_b_sent, state, tilt_mode,
         flags, taps) = fields
        if self.seq is not None and 0 <= self.seq - seq < 1000:
            return                              # a late or repeated packet
        if self.seq is None or seq < self.seq:  # first packet, or the device restarted
            self.history.clear()
            self.now = 0.0
            self.lost = 0
        else:
            self.lost += seq - self.seq - 1
            step = ((micros - self.micros) % 2 ** 32) / 1e6
            self.now += step
            if step > 0.25:
                self.history.add_gap(self.now - step / 2)
        self.seq = seq
        self.micros = micros
        # (a sent value that is not a number = nothing sent yet)
        self.history.add([self.now, pressure, blow_raw, suck_raw, blow, suck, accel_x, accel_y,
                          accel_z, tilt_a, tilt_b, blow_sent, suck_sent, tilt_a_sent, tilt_b_sent,
                          state, tilt_mode, flags & 1,
                          (flags >> 1) & 1, (flags >> 2) & 1, taps])


def write_csv(path, rows):
    """Save rows as a spreadsheet file. Time starts at 0. Holes in the data are left out."""
    rows = rows[np.isfinite(rows[:, COL["pressure"]])]
    with open(path, "w", newline="") as file:
        out = csv.writer(file)
        out.writerow([CSV_NAMES.get(name, name) for name in COLUMNS])
        for row in rows:
            out.writerow([f"{row[0] - rows[0, 0]:.4f}"] +
                         ["" if math.isnan(value) else f"{value:.5g}" for value in row[1:]])
    return len(rows)


# ---------------------------------------------------------------------------------------------
# --demo: a stand-in for the device

def scale(x, low, high):
    """scaleToMidi() on the device: low becomes 0 and high becomes 127, clamped."""
    return min(127.0, max(0.0, (x - low) * 127.0 / (high - low)))


def arc_position(g, start, end, split=False, band=math.radians(3)):
    """Tilt::position() on the device (accel.h): how far the direction g has turned from start
    towards end, as 0 to 127. A split tilt is 0 within band of half way, and goes from there to
    127 at end and to -127 at start. start and end have length 1. None while there is nothing
    to tell, because g points along the axis of the movement."""
    def dot(a, b):
        return sum(p * q for p, q in zip(a, b))

    cosine = dot(start, end)
    arc = math.acos(cosine)
    across = [(e - s * cosine) / math.sin(arc) for s, e in zip(start, end)]
    x, y = dot(g, start), dot(g, across)
    if x * x + y * y < 0.2 ** 2:
        return None
    angle = math.atan2(y, x) - arc / 2      # counted from the middle of the movement
    if angle < -math.pi:
        angle += 2 * math.pi
    if not split:
        return scale(angle, -arc / 2, arc / 2)
    if abs(angle) <= band:
        return 0.0
    return math.copysign(scale(abs(angle), band, arc / 2), angle)


class OneEuro:
    """struct Smoother on the device (respire_util.h)."""

    def __init__(self):
        self.value = 0.0
        self.speed = 0.0
        self.primed = False

    def update(self, x, dt, min_cutoff, beta):
        if not self.primed:
            self.value, self.speed, self.primed = x, 0.0, True
            return x

        def weight(cutoff):
            return 1 / (1 + 1 / (2 * math.pi * cutoff) / dt)

        self.speed += weight(5.0) * ((x - self.value) / dt - self.speed)
        self.value += weight(min_cutoff + beta * abs(self.speed)) * (x - self.value)
        return self.value


def crossed(when, before, now, period):
    """True if a moment that comes back every period seconds lies in (before, now]."""
    return math.floor((now - when) / period) > math.floor((before - when) / period)


def demo_pressure(t):
    """A made-up phrase, repeated every 16 s: a shaky swell, a hard attack, a suck."""
    t %= 16
    rest = 0.61
    if 1 <= t < 5:
        level = 26 * min(1, (t - 1) / 1.5) * min(1, (5 - t) / 0.4)
        return rest + level * (1 + 0.05 * math.sin(2 * math.pi * 5 * t))
    if 6 <= t < 8:
        return rest + 45 * min(1, (t - 6) / 0.03) * min(1, (8 - t) / 0.08)
    if 9.5 <= t < 13:
        return rest - 22 * min(1, (t - 9.5) / 1.0) * min(1, (13 - t) / 0.5)
    return rest


class FakeDevice(QtCore.QObject):
    """Answers the hello on this computer and streams made-up breath and movement in the
    device's packet format, through a copy of the device's filter and send rules.
    None of its numbers are measurements."""

    RATE = 250                          # breath readings per second
    REST = (0.52, 0.70)
    LIMITS = (65.53, -57.10)            # blow, suck
    MIN_CUTOFF, BETA, HYSTERESIS = 1.0, 0.03, 0.3
    # within each 24 s: when the box is knocked, and when the device acts on it
    KNOCKS = (3.80, 3.98, 13.60, 17.60)
    TAPS = ((4.00, 2), (14.00, 1), (18.00, 1))      # 2 = double tap, 1 = single tap
    # the box is tipped forward and back by PITCH and leaned left and right by ROLL (radians).
    # Each tilt has its two positions, as on the device: gravity (x, y, z) where the tilt gives
    # 0, and where it gives 127. B is split in two, with its rest position half way.
    # (name, lowest position, highest position, split)
    PITCH, ROLL = 0.5, 0.35
    TILTS = (("tilt_a", (math.sin(-PITCH), 0.0, math.cos(-PITCH)), (math.sin(PITCH), 0.0, math.cos(PITCH)), False),
             ("tilt_b", (0.0, math.sin(-ROLL), math.cos(-ROLL)), (0.0, math.sin(ROLL), math.cos(ROLL)), True))
    CC = dict(blow=2, suck=1, tilt_a=3, tilt_b=4, tilt_a_low=14, tilt_b_low=15)

    def __init__(self, parent=None):
        super().__init__(parent)
        self.sock = QtNetwork.QUdpSocket(self)
        local = QtNetwork.QHostAddress(QtNetwork.QHostAddress.SpecialAddress.LocalHost)
        if not self.sock.bind(local, PORT):
            raise OSError(f"port {PORT} is in use: is another --demo running?")
        self.sock.readyRead.connect(self.read)
        self.app = None                 # (address, port) of the visualizer
        self.clock = QtCore.QElapsedTimer()
        self.clock.start()
        self.t = 0.0
        self.seq = 0
        self.filters = {name: OneEuro() for name in ("blow", "suck", "tilt_a", "tilt_b")}
        self.sent = {name: 255 for name in self.CC}     # 255 = nothing sent yet
        self.accel = (0.0, 0.0, 1.0)
        self.tilt = (0.0, 0.0)
        self.accel_time = 0.0           # when the accelerometer was last read
        self.tilt_mode = 1
        self.sending = True
        self.messages = 0
        self.message_rate = 0.0
        self.next_info = 0.0
        self.timer = QtCore.QTimer(self, interval=4)
        self.timer.setTimerType(QtCore.Qt.TimerType.PreciseTimer)
        self.timer.timeout.connect(self.run)
        self.timer.start()

    def read(self):
        while self.sock.hasPendingDatagrams():
            datagram = self.sock.receiveDatagram()
            if datagram.data().data() != HELLO:
                continue
            if self.app is None:        # the performance starts when somebody is listening
                self.clock.restart()
                self.t = self.accel_time = 0.0
            self.app = (QtNetwork.QHostAddress(datagram.senderAddress()), datagram.senderPort())

    def run(self):
        elapsed = self.clock.elapsed() / 1000
        if self.app is None:
            return
        if elapsed - self.t > 0.5:
            self.t = elapsed            # after a stall: do not catch up
        while self.t < elapsed:
            self.step()
            self.t += 1 / self.RATE

    def send(self, name, value):
        """sendCCIfChanged() on the device."""
        last = self.sent[name]
        rounded = int(value + 0.5)
        if not self.sending or rounded == last:
            return
        if last != 255 and rounded not in (0, 127) and abs(value - last) < 0.5 + self.HYSTERESIS:
            return
        self.sent[name] = rounded
        self.messages += 1

    def was_sent(self, name):
        """What goes in a data packet as the value last sent: of a split tilt its low side
        counts as below 0. Not a number = nothing yet."""
        high, low = self.sent[name], self.sent.get(name + "_low", 255)
        if any(name == tilt[0] and tilt[3] for tilt in self.TILTS):
            if high == 255 and low == 255:
                return math.nan
            return float(high) if 0 < high < 255 else -float(low) if 0 < low < 255 else 0.0
        return math.nan if high == 255 else float(high)

    def smooth(self, name, target, dt, snap_to_zero=False):
        if snap_to_zero and target <= 0:
            self.filters[name].primed = False
            return 0.0
        return self.filters[name].update(target, dt, self.MIN_CUTOFF, self.BETA)

    def step(self):
        t, dt = self.t, 1 / self.RATE
        pressure = demo_pressure(t) + random.gauss(0, 0.2)
        low, high = self.REST
        state = 1 if pressure >= high else 2 if pressure <= low else 0
        blow_raw = scale(pressure, high, self.LIMITS[0]) if state == 1 else 0.0
        suck_raw = scale(pressure, low, self.LIMITS[1]) if state == 2 else 0.0
        blow = self.smooth("blow", blow_raw, dt, snap_to_zero=True)
        suck = self.smooth("suck", suck_raw, dt, snap_to_zero=True)
        self.send("blow", blow)
        self.send("suck", suck)

        taps, new_accel = 0, False
        if t - self.accel_time >= 0.01 - dt / 2:    # the accelerometer has new data every 10 ms
            before, self.accel_time = self.accel_time, t
            new_accel = True
            for when, kind in self.TAPS:
                if crossed(when, before, t, 24):
                    taps |= kind
                    if kind == 2:       # double tap: next tilt mode, sending on
                        self.tilt_mode = (self.tilt_mode + 1) % 4
                        self.sending = True
                        for name in self.sent:
                            if name.startswith("tilt"):
                                self.sent[name] = 255
                        self.filters["tilt_a"].primed = self.filters["tilt_b"].primed = False
                    else:               # single tap: pause or resume
                        self.sending = not self.sending
            knock = 2.5 if any(crossed(when, before, t, 24) for when in self.KNOCKS) else 0.0
            pitch = self.PITCH * math.sin(2 * math.pi * t / 7)
            roll = self.ROLL * math.sin(2 * math.pi * t / 11 + 1)
            # (0.008 g of noise: the chip's own is about half of that, a hand adds the rest)
            self.accel = (math.sin(pitch) * math.cos(roll) + random.gauss(0, 0.008),
                          math.sin(roll) + random.gauss(0, 0.008),
                          math.cos(pitch) * math.cos(roll) + random.gauss(0, 0.008) + knock)
            since = max(t - before, dt)
            tilt = list(self.tilt)
            for index, (name, start, end, split) in enumerate(self.TILTS):
                value = arc_position(self.accel, start, end, split)
                if value is None:
                    continue            # nothing to tell right now: the last value stays
                tilt[index] = self.smooth(name, value, since)
                if self.tilt_mode & (1 << index):   # bit 0 is A, bit 1 is B
                    self.send(name, max(tilt[index], 0.0))
                    if split:           # its low side, on a controller of its own
                        self.send(name + "_low", max(-tilt[index], 0.0))
            self.tilt = tuple(tilt)

        flags = (1 if self.sending else 0) | 8 | (16 if new_accel else 0)
        self.sock.writeDatagram(DATA.pack(
            b"RSD2", self.seq, int(t * 1e6) % 2 ** 32, pressure, blow_raw, suck_raw, blow, suck,
            *self.accel, *self.tilt, self.was_sent("blow"), self.was_sent("suck"),
            self.was_sent("tilt_a"), self.was_sent("tilt_b"), state, self.tilt_mode, flags, taps),
            *self.app)
        self.seq += 1

        if t >= self.next_info:
            self.next_info = t + 1
            self.message_rate, self.messages = self.messages, 0
            tilt_flags = 1 | 2 | sum(4 << index for index, tilt in enumerate(self.TILTS) if tilt[3])
            cc = self.CC
            self.sock.writeDatagram(INFO.pack(
                b"RSI2", *self.REST, *self.LIMITS, 0.4, 1000 / self.RATE - 0.7, 9000, self.RATE,
                self.message_rate, 0, self.MIN_CUTOFF, self.BETA, self.HYSTERESIS, 1024, 4096,
                1 | 2 | 4 | 8, tilt_flags, cc["blow"], cc["suck"], cc["tilt_a"], cc["tilt_b"],
                cc["tilt_a_low"], cc["tilt_b_low"]), *self.app)


# ---------------------------------------------------------------------------------------------
# The window

def number(value, decimals=0, width=5):
    """A number at a fixed width, so the text next to it does not jump around."""
    if value is None or math.isnan(value):
        text = "\u2013"
    else:
        text = f"{value:.{decimals}f}".replace("-", "\u2212")
    return text.rjust(width).replace(" ", "\u2007")


def swatch(color, shape="\u25a0"):
    return f'<span style="color:{color}">{shape}</span>'


class TimeAxis(pg.AxisItem):
    """Bottom axis: seconds before now."""

    def tickStrings(self, values, scale, spacing):
        return ["now" if abs(v) < 1e-6 else f"{v:g} s".replace("-", "\u2212") for v in values]


class Panel(QtWidgets.QFrame):
    """One chart: a line of text (title, legend, values) above a plot.

    series is a list of (column, label, colour name, decimals, column of the sent value or None).
    """

    hovered = QtCore.Signal(object)     # seconds before now under the mouse, None when it leaves

    def __init__(self, colors, title, unit, series, y_range=None, ticks=None):
        super().__init__()
        self.setObjectName("card")
        self.colors, self.title, self.unit, self.series = colors, title, unit, series
        self.note = ""                  # extra text at the end of the header line
        self.y_range, self.ticks = y_range, ticks
        self.sent_decimals = 0          # 2 while the device sends fine steps
        self.shown_range = None         # vertical range on screen, when it follows the data
        self.shown_seconds = None
        self.header = QtWidgets.QLabel()
        self.header.setTextFormat(QtCore.Qt.TextFormat.RichText)
        self.plot = pg.PlotWidget(background=colors["surface"],
                                  axisItems={"bottom": TimeAxis("bottom")})
        item = self.plot.getPlotItem()
        item.setMouseEnabled(False, False)
        item.setMenuEnabled(False)
        item.hideButtons()
        item.disableAutoRange()
        item.showGrid(x=False, y=True, alpha=0.45)
        for name in ("left", "bottom"):
            axis = item.getAxis(name)
            axis.setPen(pg.mkPen(colors["axis"], width=1))
            axis.setTextPen(colors["text2"])
            # an axis is drawn once and kept as a picture until it changes: redrawing its
            # text on every frame costs more than the curves do
            axis.setCacheMode(QtWidgets.QGraphicsItem.CacheMode.DeviceCoordinateCache)
        item.getAxis("left").setWidth(46)       # the same in every panel, so the plots line up
        # room on the right for the "now" label, which is centred on the plot's edge
        item.getAxis("bottom").setStyle(hideOverlappingLabels=False)
        item.layout.setContentsMargins(0, 2, 16, 0)
        self.fixed_height()
        self.show_seconds(10)
        # about 2 screen pixels: Qt scales the width with the screen, and lines wider than 1
        # are several times slower to draw
        scaling = QtGui.QGuiApplication.primaryScreen().devicePixelRatio()
        width = 2 if scaling < 1.4 else 1
        self.curves = [item.plot(pen=pg.mkPen(colors[color], width=width), connect="finite",
                                 clipToView=True, autoDownsample=True, downsampleMethod="peak")
                       for _, _, color, _, _ in series]
        self.cursor = pg.InfiniteLine(angle=90, pen=pg.mkPen(colors["text2"], width=1))
        self.cursor.hide()
        item.addItem(self.cursor, ignoreBounds=True)

        layout = QtWidgets.QVBoxLayout(self)
        layout.setContentsMargins(12, 10, 12, 6)
        layout.setSpacing(4)
        layout.addWidget(self.header)
        layout.addWidget(self.plot, 1)
        self.plot.scene().sigMouseMoved.connect(self.mouse_moved)
        self.plot.viewport().installEventFilter(self)
        self.show_values(None)

    def mouse_moved(self, position):
        box = self.plot.getPlotItem().getViewBox()
        inside = box.sceneBoundingRect().contains(position)
        self.hovered.emit(box.mapSceneToView(position).x() if inside else None)

    def eventFilter(self, watched, event):
        if event.type() == QtCore.QEvent.Type.Leave:
            self.hovered.emit(None)
        return False

    def show_values(self, row):
        """The header line, with the values of one row."""
        c = self.colors
        parts = [f'<b>{self.title}</b> <span style="color:{c["text2"]}">{self.unit}</span>']
        for column, label, color, decimals, sent_column in self.series:
            value = None if row is None else row[COL[column]]
            if column.endswith("_sent"):
                decimals = self.sent_decimals
            text = f"{swatch(c[color])} {label} {number(value, decimals, 4 + decimals)}"
            if sent_column:
                sent = None if row is None else row[COL[sent_column]]
                width = 3 + self.sent_decimals + (1 if self.sent_decimals else 0)
                text += (f' <span style="color:{c["text2"]}">'
                         f'(sent {number(sent, self.sent_decimals, width)})</span>')
            parts.append(text)
        if self.note:
            parts.append(self.note)
        text = "&nbsp;&nbsp;&nbsp;&nbsp;".join(parts)
        if text != self.header.text():
            self.header.setText(text)

    def show_seconds(self, seconds):
        """How far back the plot goes."""
        if seconds != self.shown_seconds:
            self.plot.getPlotItem().setXRange(-seconds, 0, padding=0)
            self.shown_seconds = seconds

    def show_data(self, x, rows):
        for curve, (column, _, _, _, _) in zip(self.curves, self.series):
            curve.setData(x, rows[:, COL[column]])

    def set_range(self, y_range, ticks):
        """Another vertical range than the one given at the start."""
        if (y_range, ticks) != (self.y_range, self.ticks):
            self.y_range, self.ticks = y_range, ticks
            if self.shown_range is None:        # not while the range follows the data
                self.fixed_height()

    def fixed_height(self):
        """The vertical range given at the start (nothing to do for a panel without one)."""
        item = self.plot.getPlotItem()
        if self.ticks:
            item.getAxis("left").setTicks([[(value, str(value)) for value in self.ticks]])
        if self.y_range:
            item.setYRange(*self.y_range, padding=0)
        self.shown_range = None

    def fit_height(self, values, margin, include=()):
        """Set the vertical range to the data in view, and to the values in include."""
        finite = values[np.isfinite(values)]
        if len(finite) == 0:
            return
        low = min([float(finite.min()), *include])
        high = max([float(finite.max()), *include])
        pad = max(margin, 0.08 * (high - low))
        low, high = low - pad, high + pad
        # leave the range alone while it still fits: redrawing the axis is the slow part,
        # and a range that follows every small change is hard to read
        if self.shown_range:
            slack = 0.5 * pad
            if all(abs(new - old) < slack for new, old in zip((low, high), self.shown_range)):
                return
        item = self.plot.getPlotItem()
        if self.shown_range is None and self.ticks:
            item.getAxis("left").setTicks(None)     # ticks wherever they fit
        item.setYRange(low, high, padding=0)
        self.shown_range = (low, high)

    def show_cursor(self, x):
        self.cursor.setVisible(x is not None)
        if x is not None:
            self.cursor.setPos(x)


class Tile(QtWidgets.QWidget):
    """A small label with a value under it."""

    def __init__(self, label):
        super().__init__()
        self.value = QtWidgets.QLabel("\u2013")
        self.value.setObjectName("tileValue")
        caption = QtWidgets.QLabel(label)
        caption.setObjectName("secondary")
        layout = QtWidgets.QVBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(0)
        layout.addWidget(caption)
        layout.addWidget(self.value)

    def set(self, text):
        if text != self.value.text():
            self.value.setText(text)


class Window(QtWidgets.QWidget):
    STATES = ("Rest", "Blowing", "Sucking")
    TILT_MODES = ("Off", "A", "B", "A and B")
    NOT_FOUND = ("Nothing received yet. The device has to be switched on, on the same network as "
                 "this computer, with \u201cAnswer the visualizer app\u201d ticked in its settings "
                 "page (http://respire.local/). If it is still not found, start this program "
                 "with --ip and the device's address.")
    NO_ANSWER = ("\u26a0 A device called {name} is known on this network, at {where}, but it does "
                 "not answer the visualizer. Most likely it is not allowed to, which is the "
                 "default: tick \u201cAnswer the visualizer app\u201d in its settings page, "
                 "http://respire.local/, and press Save. With debugTiming on, the serial monitor "
                 "shows \u201cvisualizer: \u2026\u201d at the end of each line. If the device is "
                 "switched off, that address is only remembered from earlier.")

    def __init__(self, link, colors, demo=False):
        super().__init__()
        self.link, self.colors, self.demo = link, colors, demo
        self.frozen = None              # the rows on screen while paused
        self.hover = None               # seconds before now under the mouse
        self.seconds = 10
        self.setWindowTitle("Respire visualizer" + (" (simulated data)" if demo else ""))
        self.resize(1400, 860)

        # a little more than 0 to 127: a tick label that does not fit inside the axis is dropped
        midi = dict(y_range=(-9, 136), ticks=(0, 32, 64, 96, 127))
        # pressure and acceleration follow the data: their ranges here are only the starting point
        self.pressure = Panel(colors, "Pressure", "kPa", [("pressure", "reading", "raw", 2, None)],
                              y_range=(-1, 2))
        self.blow = Panel(colors, "Blow", "0 to 127", [
            ("blow_raw", "before filter", "raw", 1, None),
            ("blow", "after filter", "filtered", 1, None),
            ("blow_sent", "sent", "sent", 0, None)], **midi)
        self.suck = Panel(colors, "Suck", "0 to 127", [
            ("suck_raw", "before filter", "raw", 1, None),
            ("suck", "after filter", "filtered", 1, None),
            ("suck_sent", "sent", "sent", 0, None)], **midi)
        self.accel = Panel(colors, "Acceleration", "g", [
            ("accel_x", "X", "x", 2, None), ("accel_y", "Y", "y", 2, None),
            ("accel_z", "Z", "z", 2, None)], y_range=(-1.4, 1.4))
        self.tilt = Panel(colors, "Tilt", "0 to 127, after filter", [
            ("tilt_a", "A", "a", 1, "tilt_a_sent"), ("tilt_b", "B", "b", 1, "tilt_b_sent")], **midi)
        self.panels = (self.pressure, self.blow, self.suck, self.accel, self.tilt)
        for panel in self.panels:
            panel.hovered.connect(self.set_hover)

        # pressure extras: the rest band, the sensor's limits, readings the flip guard skipped
        band = QtGui.QColor(colors["text2"])
        band.setAlpha(60)
        self.rest_band = pg.LinearRegionItem(orientation="horizontal", movable=False,
                                             brush=band, pen=pg.mkPen(None))
        self.rest_band.setZValue(-10)
        self.rest_band.hide()
        self.limits = [pg.InfiniteLine(angle=0, pen=pg.mkPen(colors["text2"], width=1),
                                       label="sensor limit",
                                       labelOpts=dict(position=0.02, color=colors["text2"],
                                                      anchors=[(0, 0), (0, 1)]))
                       for _ in range(2)]
        self.skipped = pg.ScatterPlotItem(size=10, brush=pg.mkBrush(colors["warning"]),
                                          pen=pg.mkPen(colors["surface"], width=2))
        for extra in (self.rest_band, *self.limits, self.skipped):
            if extra in self.limits:
                extra.hide()
            self.pressure.plot.addItem(extra, ignoreBounds=True)
        self.tap_lines = []             # vertical markers on the acceleration plot

        # top row: what is connected, and the controls
        self.status = QtWidgets.QLabel()
        badge = QtWidgets.QLabel("\u26a0  SIMULATED DATA, not from a device")
        badge.setObjectName("badge")
        badge.setVisible(demo)
        self.span = QtWidgets.QComboBox()
        for seconds in (2, 5, 10, 30, 60):
            self.span.addItem(f"Last {seconds} seconds", seconds)
        self.span.setCurrentIndex(2)
        self.span.currentIndexChanged.connect(self.set_span)
        self.zoom_button = QtWidgets.QPushButton("Zoom in")
        self.zoom_button.setCheckable(True)
        self.zoom_button.setToolTip("Fit the height of Blow, Suck and Tilt to what is in view, "
                                    "to see small movements and what the filter does to them")
        self.zoom_button.toggled.connect(self.set_zoom)
        self.pause_button = QtWidgets.QPushButton("Pause")
        self.pause_button.setCheckable(True)
        self.pause_button.setShortcut(QtGui.QKeySequence("Space"))
        self.pause_button.setToolTip("Freeze the picture to look at it (space bar)")
        self.pause_button.toggled.connect(self.set_paused)
        save_button = QtWidgets.QPushButton("Save as CSV\u2026")
        save_button.setToolTip("Save everything recorded so far (up to the last few minutes)")
        save_button.clicked.connect(self.save)
        self.status.setSizePolicy(QtWidgets.QSizePolicy.Policy.Ignored,
                                  QtWidgets.QSizePolicy.Policy.Preferred)
        top = QtWidgets.QHBoxLayout()
        top.addWidget(badge)
        top.addWidget(self.status, 1)
        for widget in (self.span, self.zoom_button, self.pause_button, save_button):
            top.addWidget(widget)

        # bottom right: state and speed
        facts = QtWidgets.QFrame()
        facts.setObjectName("card")
        self.tiles = {name: Tile(label) for name, label in (
            ("state", "Breath"), ("tilt_mode", "Tilt sent"), ("sending", "Sending"),
            ("bridge", "TouchOSC Bridge"), ("readings", "Breath readings"),
            ("conversion", "Conversion time"), ("messages", "MIDI messages"),
            ("errors", "Sensor errors"))}
        self.details = QtWidgets.QLabel()
        self.details.setObjectName("secondary")
        self.details.setWordWrap(True)
        self.details.setTextFormat(QtCore.Qt.TextFormat.RichText)
        tiles = QtWidgets.QGridLayout()
        tiles.setHorizontalSpacing(18)
        tiles.setVerticalSpacing(14)
        for index, tile in enumerate(self.tiles.values()):
            tiles.addWidget(tile, index // 4, index % 4)
        facts_layout = QtWidgets.QVBoxLayout(facts)
        facts_layout.setContentsMargins(14, 12, 14, 12)
        facts_layout.setSpacing(14)
        facts_layout.addLayout(tiles)
        facts_layout.addWidget(self.details)
        facts_layout.addStretch(1)

        grid = QtWidgets.QGridLayout()
        grid.setSpacing(8)
        for row, panel in enumerate((self.pressure, self.blow, self.suck)):
            grid.addWidget(panel, row, 0)
        grid.addWidget(self.accel, 0, 1)
        grid.addWidget(self.tilt, 1, 1)
        grid.addWidget(facts, 2, 1)
        grid.setColumnStretch(0, 3)
        grid.setColumnStretch(1, 2)
        for row in range(3):
            grid.setRowStretch(row, 1)
        layout = QtWidgets.QVBoxLayout(self)
        layout.setContentsMargins(10, 8, 10, 10)
        layout.setSpacing(8)
        layout.addLayout(top)
        layout.addLayout(grid, 1)

        # precise: the default timer on Windows only fires every 47 ms when asked for 33
        self.timer = QtCore.QTimer(self, interval=33)
        self.timer.setTimerType(QtCore.Qt.TimerType.PreciseTimer)
        self.timer.timeout.connect(self.redraw)
        self.timer.start()
        self.redraw()

    # -- controls

    def set_hover(self, x):
        self.hover = x

    def set_span(self):
        self.seconds = self.span.currentData()
        # a long stretch has more to draw and moves slowly: fewer pictures a second are enough
        self.timer.setInterval(33 if self.seconds <= 10 else 66 if self.seconds <= 30 else 100)
        for panel in self.panels:
            panel.show_seconds(self.seconds)

    def set_zoom(self, zoomed):
        self.zoom_button.setText("Zoom out" if zoomed else "Zoom in")
        if not zoomed:
            for panel in (self.blow, self.suck, self.tilt):
                panel.fixed_height()

    def set_paused(self, paused):
        self.frozen = self.link.history.view().copy() if paused else None
        self.pause_button.setText("Resume" if paused else "Pause")

    def rows(self):
        return self.frozen if self.frozen is not None else self.link.history.view()

    def save(self):
        rows = self.rows().copy()
        if len(rows) == 0:
            QtWidgets.QMessageBox.information(self, "Nothing to save", "No data has arrived yet.")
            return
        folder = QtCore.QStandardPaths.writableLocation(
            QtCore.QStandardPaths.StandardLocation.DocumentsLocation)
        name = datetime.now().strftime("respire-%Y%m%d-%H%M%S.csv")
        path, _ = QtWidgets.QFileDialog.getSaveFileName(
            self, "Save the recording", os.path.join(folder, name), "CSV files (*.csv)")
        if path:
            write_csv(path, rows)

    # -- drawing

    def redraw(self):
        self.show_status()
        rows = self.rows()
        if len(rows) == 0:
            self.show_facts(None, self.link.info)
            return
        now = rows[-1, 0]
        shown = rows[np.searchsorted(rows[:, 0], now - self.seconds):]
        x = shown[:, 0] - now

        # the values in the text are the newest ones, or the ones under the mouse
        index = len(x) - 1
        if self.hover is not None:
            index = min(int(np.searchsorted(x, self.hover)), len(x) - 1)
        row = shown[index]
        info = self.link.info

        skipped = shown[:, COL["skipped"]] > 0
        self.skipped.setData(x[skipped], shown[skipped, COL["pressure"]])
        c = self.colors
        note = ""
        if info:
            note = (f'{swatch(c["text2"], "\u2592")} rest band '
                    f'{info["rest_low"]:.2f} to {info["rest_high"]:.2f}&nbsp;&nbsp;&nbsp;&nbsp;')
        self.pressure.note = (note + f'{swatch(c["warning"], "\u25cf")} skipped by the flip guard: '
                              f'{int(skipped.sum())} in view')
        if info:
            self.rest_band.setRegion((info["rest_low"], info["rest_high"]))
            self.rest_band.show()
            for line, name in zip(self.limits, ("blow_limit", "suck_limit")):
                line.setPos(info[name])
                line.show()
            self.blow.title = f'Blow, CC {info["cc_blow"]}'
            self.suck.title = f'Suck, CC {info["cc_suck"]}'
            self.tilt.title = f'Tilt, CC {info["cc_tilt_a"]} and {info["cc_tilt_b"]}'
            # a split tilt goes below 0: that is its low side, which has a controller of its own
            split = (info["tilt_flags"] >> 2) & 3
            self.tilt.unit = ("\u2212127 to 127, after filter" if split else "0 to 127, after filter")
            if split:
                self.tilt.set_range((-136, 136), (-127, -64, 0, 64, 127))
            else:
                self.tilt.set_range((-9, 136), (0, 32, 64, 96, 127))
            for panel in (self.blow, self.suck, self.tilt):
                panel.sent_decimals = 2 if info["flags"] & 16 else 0

        for panel in self.panels:
            panel.show_data(x, shown)
            panel.show_values(row)
            panel.show_cursor(self.hover)
        self.pressure.fit_height(shown[:, COL["pressure"]], 1.0,
                                 (info["rest_low"], info["rest_high"]) if info else ())
        self.accel.fit_height(shown[:, COL["accel_x"]:COL["accel_z"] + 1], 0.2, (-1.2, 1.2))
        if self.zoom_button.isChecked():
            for panel in (self.blow, self.suck, self.tilt):
                columns = [COL[column] for column, _, _, _, _ in panel.series]
                panel.fit_height(shown[:, columns], 1.0)
        self.show_taps(x, shown[:, COL["taps"]])
        self.show_facts(row, info)

    def show_taps(self, x, taps):
        marks = np.flatnonzero(taps > 0)[-24:]
        c = self.colors
        while len(self.tap_lines) < len(marks):
            line = pg.InfiniteLine(angle=90, pen=pg.mkPen(c["text2"], width=1), label="",
                                   labelOpts=dict(position=0.9, color=c["text"], fill=c["surface"]))
            self.accel.plot.addItem(line, ignoreBounds=True)
            self.tap_lines.append(line)
        for index, line in enumerate(self.tap_lines):
            line.setVisible(index < len(marks))
            if index < len(marks):
                line.setPos(x[marks[index]])
                line.label.setFormat("double tap" if int(taps[marks[index]]) & 2 else "tap")

    def show_facts(self, row, info):
        def pick(names, column):
            value = math.nan if row is None else row[COL[column]]
            return "\u2013" if math.isnan(value) else names[int(value)]

        state = pick(self.STATES, "state")
        if row is not None and row[COL["past_limit"]] > 0:
            state += ", past the limit"
        self.tiles["state"].set(state)
        self.tiles["tilt_mode"].set(pick(self.TILT_MODES, "tilt_mode"))
        self.tiles["sending"].set(pick(("Paused by a tap", "On"), "sending"))
        if not info:
            link = self.link
            if not self.demo and link.last_packet == 0:
                text = self.NOT_FOUND
                if link.named and time.monotonic() - link.started > 5:
                    text = self.NO_ANSWER.format(name=DEVICE_NAME, where=link.named[0].toString())
                if text != self.details.text():
                    self.details.setText(text)
            return
        flags = info["flags"]
        self.tiles["bridge"].set("Found" if flags & 8 else "\u26a0 Not found")
        self.tiles["readings"].set(f'{info["readings"]:.0f} a second')
        self.tiles["conversion"].set(f'{info["conversion_ms"]:.2f} ms')
        self.tiles["messages"].set(f'{info["messages"]:.0f} a second')
        errors = info["errors"]
        self.tiles["errors"].set(f"\u26a0 {errors:.0f} a second" if errors >= 0.5 else "None")
        details = []
        if not flags & 1:
            details.append("\u26a0 Pressure sensor not found")
        if not flags & 2:
            details.append("\u26a0 Accelerometer not found")
        else:
            for bit, name in ((1, "A"), (2, "B")):
                if not info["tilt_flags"] & bit:
                    details.append(f"Tilt {name} stays at 0: its two positions are not set "
                                   "(settings page, http://respire.local/)")
            for bit, name, key in ((4, "A", "a"), (8, "B", "b")):
                if info["tilt_flags"] & bit:
                    details.append(f'Tilt {name} is split: below 0 is its low side, sent on '
                                   f'CC {info["cc_tilt_" + key + "_low"]}')
        if flags & 16:
            details.append("Fine steps: 16384 instead of 128, for CC numbers 0 to 31")
        if not flags & 8:
            details.append("\u26a0 The device is looking for TouchOSC Bridge. "
                           "No MIDI is sent until it is found")
        details += [
            f'Oversampling {info["oversampling"]}\u00d7 (factory {info["factory_oversampling"]}\u00d7)',
            f'Rest band {info["rest_low"]:.2f} to {info["rest_high"]:.2f} kPa, '
            f'noise when measured {info["rest_noise"]:.3f}',
            (f'Filter: min cutoff {info["min_cutoff"]:g} Hz, beta {info["beta"]:g}'
             if flags & 4 else "Filter off"),
            f'Send hysteresis {info["hysteresis"]:g}',
            f'{info["loops"]:.0f} loop passes a second',
            f"{self.link.lost} packets lost on the network",
        ]
        text = "<br>".join(details)
        if text != self.details.text():
            self.details.setText(text)

    def show_status(self):
        link = self.link
        where = link.address.toString() if link.address is not None else ""
        searching = bool(link.info) and not link.info["flags"] & 8
        if self.demo:
            text = "Playing a made-up performance"
        elif link.last_packet == 0:
            text = "Looking for the device\u2026"
        elif link.silent_for() > 1.5:
            text = f"\u26a0 Nothing from {where or 'the device'} for {link.silent_for():.0f} s"
        elif searching:
            text = f"Connected to {where}, which is looking for TouchOSC Bridge"
        else:
            text = f"Connected to {where}"
        if self.frozen is not None:
            text += "  \u00b7  Paused"
        if self.hover is not None and len(self.rows()):
            text += f"  \u00b7  Showing the values {-self.hover:.2f} s ago"
        if text != self.status.text():
            self.status.setText(text)


def apply_theme(app, colors):
    app.setStyle("Fusion")
    role = QtGui.QPalette.ColorRole
    palette = QtGui.QPalette()
    for which, name in ((role.Window, "page"), (role.WindowText, "text"), (role.Base, "surface"),
                        (role.AlternateBase, "page"), (role.Text, "text"), (role.Button, "surface"),
                        (role.ButtonText, "text"), (role.ToolTipBase, "surface"),
                        (role.ToolTipText, "text"), (role.PlaceholderText, "text2"),
                        (role.Highlight, "raw")):
        palette.setColor(which, QtGui.QColor(colors[name]))
    palette.setColor(role.HighlightedText, QtGui.QColor("#ffffff"))
    app.setPalette(palette)
    app.setStyleSheet(
        f'QFrame#card {{ background: {colors["surface"]}; border: 1px solid {colors["border"]};'
        f' border-radius: 6px; }}'
        f'QLabel#secondary {{ color: {colors["text2"]}; }}'
        f'QLabel#tileValue {{ font-size: 13pt; }}'
        f'QLabel#badge {{ border: 1px solid {colors["warning"]}; border-radius: 4px;'
        f' padding: 2px 8px; font-weight: bold; }}')
    pg.setConfigOptions(antialias=True, foreground=colors["text2"])


def main():
    parser = argparse.ArgumentParser(description="Live view of the Respire breath controller.")
    parser.add_argument("--ip", help="address of the device, if it is not found by itself")
    parser.add_argument("--demo", action="store_true", help="simulated data, no device needed")
    parser.add_argument("--theme", choices=sorted(THEMES), help="default: follow the system")
    args = parser.parse_args()

    app = QtWidgets.QApplication(sys.argv[:1])
    theme = args.theme
    if theme is None:
        light = app.styleHints().colorScheme() == QtCore.Qt.ColorScheme.Light
        theme = "light" if light else "dark"
    apply_theme(app, THEMES[theme])

    fake = FakeDevice() if args.demo else None
    link = DeviceLink(History(), "127.0.0.1" if args.demo else args.ip)
    window = Window(link, THEMES[theme], demo=args.demo)
    window.show()
    status = app.exec()
    del fake
    sys.exit(status)


if __name__ == "__main__":
    main()
