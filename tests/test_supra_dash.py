# SPDX-License-Identifier: MPL-2.0
"""The desktop build as NBT Manager starts it: the health check without a
window, a user launch under Xvfb with the iDrive controller's socket; the
signed package's declaration; the notices being current."""

import fcntl
import os
from pathlib import Path
import re
import select
import shutil
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import unittest

ROOT = Path(__file__).resolve().parents[1]
APP = Path(os.environ.get("NBT_SUPRA_DASH_APP", ROOT / "build/nbt-supra-dash-host"))
MGR_DIR = Path(os.environ.get("NBT_MGR_DIR", ROOT.parent / "manager"))
SDK_DIR = Path(os.environ.get("NBT_SDK_DIR", ROOT.parent / "sdk"))
FORM = os.environ.get("NBT_APP_FORM", "module")  # the Makefile's FORM

PUSH, BACK = 1 << 0, 1 << 2  # the SDK's nbt/controller_wire.h


def controller_state(sequence, keys=0, rotation=0):
    return struct.pack("<BBBBIIi", 0x43, 1, 1, 0, sequence, keys, rotation)


def xvfb():
    r, w = os.pipe()
    proc = subprocess.Popen(
        ["Xvfb", "-displayfd", str(w), "-screen", "0", "1440x540x24", "-nolisten", "tcp"],
        pass_fds=(w,), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    os.close(w)
    number = b""
    while not number.endswith(b"\n"):
        ready, _, _ = select.select([r], [], [], 10)
        chunk = os.read(r, 1) if ready else b""
        if not chunk:
            break
        number += chunk
    os.close(r)
    return proc, ":" + number.decode().strip()


class App:
    """The application, its log (standard error) read by line."""

    def __init__(self, env, args=(), pass_fds=()):
        full = {k: v for k, v in os.environ.items() if not k.startswith("NBT_")}
        full.update(env)
        self.proc = subprocess.Popen([str(APP), *args], stdout=subprocess.DEVNULL,
                                     stderr=subprocess.PIPE, env=full, pass_fds=pass_fds)
        self.lines, self.seen, self.buf = [], [], b""

    def wait(self, pattern, timeout=20.0):
        regex, deadline = re.compile(pattern), time.monotonic() + timeout
        while True:
            while b"\n" in self.buf:
                raw, self.buf = self.buf.split(b"\n", 1)
                line = raw.decode(errors="replace")
                self.lines.append(line)
                self.seen.append(line)
            for i, line in enumerate(self.lines):
                if regex.search(line):
                    del self.lines[: i + 1]
                    return line
            fd = self.proc.stderr.fileno()
            left = deadline - time.monotonic()
            ready, _, _ = select.select([fd], [], [], max(0.0, left)) if left > 0 else ([], [], [])
            chunk = os.read(fd, 4096) if ready else b""
            if not chunk:
                raise AssertionError(f"no line matching {pattern!r}; saw {self.seen[-30:]!r}")
            self.buf += chunk

    def stop(self, sig=signal.SIGTERM):
        """Sends `sig` (None: only waits for the end) and returns the status."""
        if sig is not None and self.proc.poll() is None:
            self.proc.send_signal(sig)
        _, err = self.proc.communicate(timeout=20)
        self.buf += err
        return self.proc.returncode


@unittest.skipUnless(os.access(APP, os.X_OK), f"{APP} not built")
class CheckLaunchTest(unittest.TestCase):
    def test_reports_ready_without_a_window(self):
        """As NBT Manager runs it after an install or an update: no display,
        ready on --ready-fd, heartbeats, then SIGTERM ends it with status 0."""
        with tempfile.TemporaryDirectory() as data:
            lease_fd = os.open(Path(data) / "lease", os.O_CREAT | os.O_RDWR, 0o600)
            rfd, wfd = os.pipe()
            env = {"NBT_LAUNCH": "check", "NBT_DATA_DIR": data}
            app = App(env, ["--ready-fd", str(wfd), "--lease-fd", str(lease_fd)], (wfd, lease_fd))
            os.close(wfd)
            try:
                app.wait(r"ready, 1280x480")
                for _ in range(2):  # ready, then a heartbeat
                    readable, _, _ = select.select([rfd], [], [], 5.0)
                    self.assertEqual(os.read(rfd, 1) if readable else b"", b"R")
                self.assertEqual(app.stop(), 0, app.seen[-20:])
            finally:
                if app.proc.poll() is None:
                    app.proc.kill()
                os.close(rfd)
                os.close(lease_fd)


@unittest.skipUnless(os.access(APP, os.X_OK), f"{APP} not built")
@unittest.skipUnless(shutil.which("Xvfb"), "Xvfb not installed")
class UserLaunchTest(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="nbt-supra-dash-"))
        self.x, self.display = xvfb()
        self.controller_app, self.controller = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)

    def tearDown(self):
        self.controller_app.close()
        self.controller.close()
        self.x.terminate()
        self.x.wait(timeout=5)
        shutil.rmtree(self.tmp, ignore_errors=True)

    def start(self, extra=None, caps="show,controller", fds=(), size="1280x480", **settings):
        env = {
            "NBT_LAUNCH": "user", "DISPLAY": self.display, "LIBGL_ALWAYS_SOFTWARE": "1",
            "NBT_NO_AUDIO": "1", "NBT_DATA_DIR": str(self.tmp),
            "NBT_BRIDGE_CAPS": caps,
            "NBT_CONTROLLER_FD": str(self.controller_app.fileno()),
        }
        env.update(extra or {})
        env.update({"NBT_SETTING_" + k.upper(): v for k, v in settings.items()})
        app = App(env, pass_fds=(self.controller_app.fileno(), *fds))
        self.addCleanup(lambda: app.proc.poll() is None and app.proc.kill())
        app.wait(rf"ready, {size}, caps {caps}")
        return app

    def test_it_runs_and_stops_when_asked(self):
        app = self.start(debug_log="on")
        time.sleep(0.5)
        self.assertIsNone(app.proc.poll())
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_it_reads_the_cars_data(self):
        """Values as NBT Manager publishes them; "not available" is no reading."""
        cds = self.tmp / "cds"
        cds.mkdir(mode=0o700)
        for name, value in (("engine.RPMSpeed", '{"RPMSpeed":2450}'),
                            ("engine.temperature", '{"temperature":{"engine":90,"oil":255}}')):
            path = cds / f"nbt-bridge1-cds-{name}"
            path.write_text(f"1 {value}\n")
            path.chmod(0o600)
        app = self.start({"NBT_CDS_DIR": str(cds)}, caps="show,controller,car-data")
        app.wait(r"reading rpm: ok", timeout=5)
        app.wait(r"reading coolant: ok", timeout=5)
        app.wait(r"reading oil: none after 10 s", timeout=15)
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_the_knob_changes_the_screen(self):
        app = self.start(source="demo", screen="sport")
        self.controller.send(controller_state(1))
        for sequence, (rotation, screen) in enumerate(((1, 3), (2, 4), (3, 5), (4, 0), (3, 5)), 2):
            self.controller.send(controller_state(sequence, rotation=rotation))
            app.wait(rf"screen {screen}$", timeout=3)
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_the_driver_hides_a_screen(self):
        """Settings, one row up to the checklist, Sport off: the knob passes
        it, also after the next start; hiding the one in view leaves it."""
        app = self.start(source="demo", screen="sport")
        sequence, turned = 0, 0

        def send(keys=0, rotation=0):
            nonlocal sequence, turned
            sequence, turned = sequence + 1, turned + rotation
            self.controller.send(controller_state(sequence, keys, turned))
            time.sleep(0.12)

        def press(key):
            send(key)
            send()

        send()
        press(PUSH)
        send(rotation=-1)
        press(PUSH)
        send(rotation=2)
        press(PUSH)
        app.wait(r"settings changed", timeout=3)
        self.assertIn("hidden 4 0\n", (self.tmp / "dash-options").read_text())
        press(BACK)
        press(BACK)
        app.wait(r"settings page closed", timeout=3)
        send(rotation=-1)  # from Sport+, where hiding Sport led
        app.wait(r"screen 1$", timeout=3)
        send(rotation=1)
        app.wait(r"screen 3$", timeout=3)
        self.assertEqual(app.stop(), 0, app.seen[-20:])
        app = self.start(source="demo", screen="daily2")
        send()
        send(rotation=1)
        app.wait(r"screen 3$", timeout=3)
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_a_finger_changes_the_middle_of_the_second_daily_screen(self):
        """A tap in the middle opens the tiles, one on the third takes it, one
        on the arrow goes on; the choice is kept."""
        ours, theirs = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)
        self.addCleanup(theirs.close)
        channel = fcntl.fcntl(ours.fileno(), fcntl.F_DUPFD, 12)
        self.addCleanup(os.close, channel)
        ours.close()
        sequence = 0

        def tap(x, y):
            nonlocal sequence
            for phase in (1, 3):
                sequence += 1
                theirs.send(struct.pack("<cBBBIHH", b"T", 1, 1, 0, sequence, 1280, 480) +
                            struct.pack("<BBHH", 0, phase, x, y))
                time.sleep(0.1)

        app = self.start({"NBT_TOUCH_FD": str(channel)}, caps="show,controller,touch", fds=(channel,),
                         source="demo", screen="daily2")
        time.sleep(0.3)
        tap(640, 230)
        tap(30 + 2 * 206 + 95, 240)
        app.wait(r"middle view 2", timeout=3)
        tap(800, 440)
        app.wait(r"middle view 3", timeout=3)
        tap(640, 230)
        tap(30 + 5 * 206 + 95, 240)
        app.wait(r"middle view 5", timeout=3)
        tap(800, 440)  # no arrow there while it is blank: the tiles
        tap(30 + 3 * 206 + 95, 240)
        app.wait(r"middle view 3", timeout=3)
        self.assertEqual(app.stop(), 0, app.seen[-20:])
        self.assertIn("center temps nav", (self.tmp / "dash-options").read_text())

    def test_the_gt_screen_and_its_lamps(self):
        """Its middle by touch, kept for the next start; the lamps as iDrive
        gives them, logged because their numbers are not documented."""
        ours, theirs = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)
        self.addCleanup(theirs.close)
        channel = fcntl.fcntl(ours.fileno(), fcntl.F_DUPFD, 12)
        self.addCleanup(os.close, channel)
        ours.close()
        cds = self.tmp / "cds"
        cds.mkdir(mode=0o700)

        def give(name, value):
            path, fresh = cds / f"nbt-bridge1-cds-{name}", cds / "fresh"
            fresh.write_text(f"1 {value}\n")
            fresh.chmod(0o600)
            fresh.rename(path)

        give("controls.lights", '{"lights":{"brights":0,"parking":1,"frontFog":0,"rearFog":0}}')
        give("driving.DSCActive", '{"DSCActive":1}')
        app = self.start({"NBT_TOUCH_FD": str(channel), "NBT_CDS_DIR": str(cds)},
                         caps="show,controller,touch,car-data", fds=(channel,), screen="gt")
        app.wait(r"lamp parking light: 1", timeout=3)
        app.wait(r"lamp traction control: 1", timeout=3)
        give("driving.DSCActive", '{"DSCActive":0}')
        app.wait(r"lamp traction control: 0", timeout=3)
        for sequence, phase in enumerate((1, 3), 1):
            theirs.send(struct.pack("<cBBBIHH", b"T", 1, 1, 0, sequence, 1280, 480) +
                        struct.pack("<BBHH", 0, phase, 720, 300))
            time.sleep(0.1)
        app.wait(r"gt view 1", timeout=3)
        self.assertEqual(app.stop(), 0, app.seen[-20:])
        self.assertIn("gt_center wheels tires", (self.tmp / "dash-options").read_text())

    def test_it_reads_the_turns_iDrive_tells_the_cluster(self):
        """Copies of the cluster's traffic, as NBT Manager's `tap` hands them
        to the native form; nothing goes back, no road name in the log."""
        ours, theirs = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)
        self.addCleanup(theirs.close)
        channel = fcntl.fcntl(ours.fileno(), fcntl.F_DUPFD, 19)
        self.addCleanup(os.close, channel)
        ours.close()
        road = b"en" + struct.pack(">I", 26) + b"\xfe\xff" + "Main Street".encode("utf-16-be") + b"\0\0"
        body = struct.pack(">IIBIIIB", 200, 3 << 24, 3, len(road) + 5, 1, 3 << 24, 3) + road
        someip = struct.pack(">HHIIBBBB", 0xB006, 3, len(body) + 8, 1, 1, 1, 0, 0) + body
        tcp = struct.pack(">HHIIBBHHH", 40000, 30502, 7, 0, 0x50, 0x18, 0, 0, 0) + someip
        packet = struct.pack(">BBHIBBHII", 0x45, 0, 20 + len(tcp), 0, 64, 6, 0, 1, 2) + tcp
        app = self.start({"NBT_TAP_FD": str(channel)}, caps="show,controller,tap", fds=(channel,), screen="daily2")
        app.wait(r"turns: granted", timeout=5)
        theirs.send(bytes((1, 0x81, 0, 1)))
        app.wait(r"turns: the cluster's network is watched", timeout=3)
        theirs.send(bytes((1, 0x83, 0, 0)) + bytes(12) + b"\x08\x00" + packet)
        app.wait(r"turns: iDrive guides the cluster", timeout=3)
        self.assertEqual(app.stop(), 0, app.seen[-20:])
        self.assertNotIn("Main", "\n".join(app.seen))
        theirs.setblocking(False)
        with self.assertRaises(OSError):
            theirs.recv(64)

    def test_the_knob_changes_a_setting_and_it_stays(self):
        """Push, turn to the redline, push, two up, push, BACK; then the same
        folder again, as at the next start."""
        app = self.start(source="demo")
        states = [(0, 0), (PUSH, 0), (0, 0), (0, 1), (PUSH, 1), (0, 1), (0, 3), (PUSH, 3), (0, 3)]
        for sequence, (keys, rotation) in enumerate(states, 1):
            self.controller.send(controller_state(sequence, keys, rotation))
            time.sleep(0.15)
        app.wait(r"settings changed", timeout=3)
        self.controller.send(controller_state(20, BACK, 3))
        time.sleep(0.15)
        self.controller.send(controller_state(21, 0, 3))
        app.wait(r"settings page closed", timeout=3)
        self.assertEqual(app.stop(), 0, app.seen[-20:])
        saved = self.tmp / "dash-options"
        self.assertEqual(saved.read_text(), "SUPRADASH1\nredline 7100 7000\n")
        self.assertEqual(saved.stat().st_mode & 0o777, 0o600)
        app = self.start(source="demo")
        app.wait(r"redline 7100", timeout=3)
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_it_asks_the_cars_computers_and_only_reads(self):
        """A stand-in for NBT Manager's diagnostics: what is asked, and that
        the answers arrive."""
        ours, theirs = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)
        self.addCleanup(ours.close)
        self.addCleanup(theirs.close)
        channel = fcntl.fcntl(ours.fileno(), fcntl.F_DUPFD, 10)  # the number the bridge gives it
        self.addCleanup(os.close, channel)
        self.assertEqual(channel, 10)
        asked = set()
        answers = {(0x12, b"\x22\x42\x05"): b"\x62\x42\x05\x7d\x00",
                   # Boost BMW's way, the air the standard one: either may be refused.
                   (0x12, b"\x01\x33"): b"\x41\x33\x65",
                   (0x12, b"\x01\x62"): b"\x41\x62\xc8", (0x12, b"\x01\x63"): b"\x41\x63\x02\x58",
                   (0x18, b"\x22\x60\x00"): b"\x62\x60\x00\x7e",
                   (0x12, b"\x01\x49"): b"\x41\x49\x26", (0x12, b"\x01\x46"): b"\x41\x46\x3c",
                   (0x18, b"\x22\x44\x23"): b"\x62\x44\x23\x00\x02",
                   (0x18, b"\x22\xda\x27"): b"\x62\xda\x27\x00\x04\x00\x06\x00\x00",
                   (0x12, b"\x01\x0f"): b"\x41\x0f\x46",
                   (0x12, b"\x01\x77"): b"\x41\x77\x01\x5f\x00\x00\x00",
                   (0x29, b"\x22\xdb\xe4"): b"\x62\xdb\xe4" + b"\x13\x88" * 5}

        def serve():
            theirs.settimeout(0.2)
            while not done.is_set():
                try:
                    request = theirs.recv(2048)
                except socket.timeout:
                    continue
                kind, ecu, number, _ = struct.unpack("<BBHH", request[:6])
                uds = request[6:]
                asked.add((ecu, uds))
                answer = answers.get((ecu, uds), bytes((0x7F, uds[0], 0x31)))
                theirs.send(struct.pack("<BBHBB", 0x81, ecu, number, 0, 1) + answer)

        done = threading.Event()
        thread = threading.Thread(target=serve)
        thread.start()
        try:
            app = self.start({"NBT_DIAG_FD": "10"}, caps="show,controller,diag",
                             fds=(channel,), screen="gt")
            for name in ("boost", "torque", "intake air", "charge air", "gearbox oil", "wheel speed RR",
                         "accelerator", "gear lever", "outside"):
                line = rf"reading {name}: ok"  # they come in any order
                if not any(re.search(line, seen) for seen in app.seen):
                    app.wait(line, timeout=10)
            self.assertEqual(app.stop(), 0, app.seen[-20:])
        finally:
            done.set()
            thread.join()
        self.assertTrue(asked)
        for ecu, uds in asked:
            self.assertIn(ecu, (0x12, 0x18, 0x29), "the Supra has no transfer case to ask")
            self.assertIn(uds[0], (0x01, 0x22), "a request that is no read")

    def test_it_knows_a_bmw_and_finds_its_xdrive(self):
        """The model from CarPlay's configuration,
        xDrive from the transfer case's answer, a larger screen."""
        ini = self.tmp / "carplay.ini"
        ini.write_text("[General]\nManufacturer=BMW\nModel=F31-NBTEvo-0716\n")
        ours, theirs = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)
        self.addCleanup(theirs.close)
        channel = fcntl.fcntl(ours.fileno(), fcntl.F_DUPFD, 10)
        self.addCleanup(os.close, channel)
        self.assertEqual(channel, 10)
        ours.close()
        answers = {(0x12, b"\x01\x0f"): b"\x41\x0f\x46", (0x12, b"\x01\x51"): b"\x41\x51\x04",
                   (0x19, b"\x22\xf1\x50"): b"\x62\xf1\x50\x0f\x1d\x30",
                   (0x19, b"\x22\x40\x03"): b"\x62\x40\x03\x0a\x4d\x02",
                   (0x29, b"\x22\xdb\xe1"): b"\x62\xdb\xe1\x01"}
        done = threading.Event()

        def serve():
            theirs.settimeout(0.2)
            while not done.is_set():
                try:
                    request = theirs.recv(2048)
                except socket.timeout:
                    continue
                _, ecu, number, _ = struct.unpack("<BBHH", request[:6])
                answer = answers.get((ecu, request[6:]), bytes((0x7F, request[6], 0x31)))
                theirs.send(struct.pack("<BBHBB", 0x81, ecu, number, 0, 1) + answer)

        thread = threading.Thread(target=serve)
        thread.start()
        try:
            app = self.start({"NBT_DIAG_FD": "10", "NBT_CARPLAY_INI": str(ini),
                              "NBT_TEST_PANEL": "1440x540"}, caps="show,controller,car-data,diag", fds=(channel,),
                             size="1440x540", screen="track")
            for line in ("car: F31-NBTEvo-0716, drawn as wagon", "drawn 1280x480 for a 1440x540 screen"):
                self.assertTrue(any(line in seen for seen in app.seen), app.seen)
            for line in ("car: xDrive", "car: diesel", "reading front axle torque: ok",
                         "reading xDrive state: ok"):
                if not any(line in seen for seen in app.seen):
                    app.wait(line, timeout=15)
            self.assertEqual(app.stop(), 0, app.seen[-20:])
        finally:
            done.set()
            thread.join()

    def test_it_knows_an_m550i(self):
        """A G30 with eight cylinders is the M550i: its tyres and front axle in
        the G series' records, its driving mode as it is switched."""
        ini = self.tmp / "carplay.ini"
        ini.write_text("[General]\nManufacturer=BMW\nModel=G30-NBTEvo-0318\n")
        cds = self.tmp / "cds"
        cds.mkdir(mode=0o700)

        def give(name, value):
            path, fresh = cds / f"nbt-bridge1-cds-{name}", cds / "fresh"
            fresh.write_text(f"1 {value}\n")
            fresh.chmod(0o600)
            fresh.rename(path)

        give("engine.info", '{"info":{"numberOfGears":8,"numberOfCylinders":8,"fuelType":1,"gearboxType":1,"displacement":4395}}')
        give("driving.mode35up", '{"mode":4}')
        ours, theirs = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)
        self.addCleanup(theirs.close)
        channel = fcntl.fcntl(ours.fileno(), fcntl.F_DUPFD, 10)
        self.addCleanup(os.close, channel)
        self.assertEqual(channel, 10)
        ours.close()
        # The tyres of a 2018 5 Series: OBDb's tests of BMW-5-Series.
        answers = {(0x12, b"\x01\x0f"): b"\x41\x0f\x46", (0x19, b"\x22\xf1\x50"): b"\x62\xf1\x50\x0f\x21\x80",
                   (0x19, b"\x22\xdb\x32"): bytes.fromhex("62db3208220002084c0020"),
                   (0x29, b"\x22\xdc\x98"): bytes.fromhex("62dc9851ac21950009ac3c0960b1e85d003b0001ff0000ff050300"),
                   (0x29, b"\x22\xdc\x99"): bytes.fromhex("62dc9951aba5ae0109313a0960ada05d002f0001ff0000ff050300"),
                   (0x29, b"\x22\xdc\x9a"): bytes.fromhex("62dc9a51ac2b3e030a1c330af0a3a95d004f0001ff0000ff050300"),
                   (0x29, b"\x22\xdc\x9b"): bytes.fromhex("62dc9b51ab20f0020a35350af0a1485d00360001ff0000ff050300")}
        done = threading.Event()

        def serve():
            theirs.settimeout(0.2)
            while not done.is_set():
                try:
                    request = theirs.recv(2048)
                except socket.timeout:
                    continue
                _, ecu, number, _ = struct.unpack("<BBHH", request[:6])
                answer = answers.get((ecu, request[6:]), bytes((0x7F, request[6], 0x31)))
                theirs.send(struct.pack("<BBHBB", 0x81, ecu, number, 0, 1) + answer)

        thread = threading.Thread(target=serve)
        thread.start()
        try:
            app = self.start({"NBT_DIAG_FD": "10", "NBT_CARPLAY_INI": str(ini), "NBT_CDS_DIR": str(cds)},
                             caps="show,controller,car-data,diag", fds=(channel,), screen="track")
            for line in ("engine: 8 cylinders", "car: M550i", "car: xDrive", "drive mode: 4", "reading front axle torque: ok",
                         "reading tyre pressure FL: ok", "reading tyre pressure RR: ok", "reading tyre target RL: ok"):
                if not any(line in seen for seen in app.seen):
                    app.wait(re.escape(line), timeout=15)
            give("driving.mode35up", '{"mode":2}')
            app.wait(r"drive mode: 2", timeout=3)
            self.assertEqual(app.stop(), 0, app.seen[-20:])
        finally:
            done.set()
            thread.join()

    def test_it_finds_the_car_without_carplay_naming_it(self):
        """No model in CarPlay's file: the VIN's model code tells, and the next
        start knows it at once. The VIN itself is kept nowhere."""
        vin = b"WBAJB9C50J0000000"  # made up
        ini = self.tmp / "carplay.ini"
        ini.write_text("[General]\nManufacturer=BMW\n")
        ours, theirs = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)
        self.addCleanup(theirs.close)
        channel = fcntl.fcntl(ours.fileno(), fcntl.F_DUPFD, 10)
        self.addCleanup(os.close, channel)
        self.assertEqual(channel, 10)
        ours.close()
        # The engine's computer refuses, the gearbox's tells.
        answers = {(0x12, b"\x01\x0f"): b"\x41\x0f\x46", (0x18, b"\x22\xf1\x90"): b"\x62\xf1\x90" + vin}
        done, asked = threading.Event(), []

        def serve():
            theirs.settimeout(0.2)
            while not done.is_set():
                try:
                    request = theirs.recv(2048)
                except socket.timeout:
                    continue
                _, ecu, number, _ = struct.unpack("<BBHH", request[:6])
                if request[6:] == b"\x22\xf1\x90":
                    asked.append(ecu)
                answer = answers.get((ecu, request[6:]), bytes((0x7F, request[6], 0x31)))
                theirs.send(struct.pack("<BBHBB", 0x81, ecu, number, 0, 1) + answer)

        thread = threading.Thread(target=serve)
        thread.start()
        try:
            env = {"NBT_DIAG_FD": "10", "NBT_CARPLAY_INI": str(ini)}
            app = self.start(env, caps="show,controller,diag", fds=(channel,))
            app.wait(r"car: M550i, from its model code", timeout=20)
            self.assertTrue(any("no model, drawn as Supra" in line for line in app.seen), app.seen)
            self.assertEqual(asked, [0x12, 0x12, 0x18])
            self.assertEqual(app.stop(), 0, app.seen[-20:])
            self.assertEqual((self.tmp / "dash-options").read_text(), "SUPRADASH1\nfound m550i car\n")
            again = self.start(env, caps="show,controller,diag", fds=(channel,))
            self.assertTrue(any("no model, drawn as M550i" in line for line in again.seen), again.seen)
            self.assertEqual(again.stop(), 0, again.seen[-20:])
            for line in app.seen + again.seen:
                self.assertNotIn("WBA", line)
        finally:
            done.set()
            thread.join()
        for path in self.tmp.rglob("*"):
            if path.is_file():
                self.assertNotIn(vin, path.read_bytes(), path)

    def test_the_knob_shows_another_car_and_goes_back_to_auto(self):
        """Settings, twelve rows down to the car, one on (GR Supra to a 1
        Series), then back to automatic."""
        ini = self.tmp / "carplay.ini"
        ini.write_text("[General]\nManufacturer=Toyota\nModel=J29-NBTEvo-0319\n")
        app = self.start({"NBT_CARPLAY_INI": str(ini)}, source="demo")
        sequence, turned = 0, 0

        def send(keys=0, rotation=0):
            nonlocal sequence, turned
            sequence, turned = sequence + 1, turned + rotation
            self.controller.send(controller_state(sequence, keys, turned))
            time.sleep(0.12)

        def push():
            send(PUSH)
            send()

        send()
        push()  # the settings page, on its second row
        for _ in range(11):
            send(rotation=1)
        push()
        send(rotation=2)
        push()
        app.wait(r"settings changed, drawn as hatchback", timeout=3)
        self.assertIn("car 1series auto\n", (self.tmp / "dash-options").read_text())
        push()
        send(rotation=-2)
        push()
        app.wait(r"settings changed, drawn as Supra", timeout=3)
        self.assertNotIn("car ", (self.tmp / "dash-options").read_text())
        self.assertEqual(app.stop(), 0, app.seen[-20:])

    def test_a_long_back_hold_quits(self):
        app = self.start()
        self.controller.send(controller_state(1))  # keys count once all were seen up
        self.controller.send(controller_state(2, BACK))
        app.wait(r"BACK held: closing", timeout=3)
        self.assertEqual(app.stop(None), 0, app.seen[-20:])


class PackageTest(unittest.TestCase):
    def test_the_package_declares_its_bridge_and_settings(self):
        """The Makefile's FORM, signed with a throw-away key: with the runner
        (module, guest) `runner`; native, without."""
        verify = MGR_DIR / "build" / "nbt-verify"
        if not (MGR_DIR / "tools/package.py").exists() or not verify.exists():
            self.skipTest("the manager's tools/package.py or build/nbt-verify is missing")
        if not shutil.which("openssl"):
            self.skipTest("openssl is missing")
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            key, public = tmp / "app.key", tmp / "app.pub"
            subprocess.run(["openssl", "genrsa", "-out", key, "3072"], check=True, capture_output=True)
            subprocess.run(["openssl", "rsa", "-in", key, "-pubout", "-out", public], check=True,
                           capture_output=True)
            # A stand-in for the payload: an ARM ELF header; with the runner it
            # carries the SDK's NBT ABI note, as the packer wants with `runner`.
            elf = bytearray(52)
            elf[:7] = b"\x7fELF\x01\x01\x01"
            if FORM == "native":
                elf[16:20] = b"\x02\x00\x28\x00"
                binary, payload = tmp / "stand-in", bytes(elf)
            else:
                note = struct.pack("<III", 4, 12, 1) + b"NBT\0" + struct.pack("<III", 1, 1, 1)
                struct.pack_into("<HHI", elf, 16, 3, 40, 1)
                struct.pack_into("<I", elf, 28, 52)
                struct.pack_into("<HHH", elf, 40, 52, 32, 1)
                phdr = struct.pack("<IIIIIIII", 4, 84, 0, 0, len(note), len(note), 4, 4)
                binary, payload = tmp / "stand-in.so", bytes(elf) + phdr + note
            binary.write_bytes(payload)
            subprocess.run(["make", "-s", "-C", str(ROOT), "package", f"FORM={FORM}", f"BUILD_DIR={tmp}",
                            f"PACKAGE_INPUT={binary}", f"APP_KEY={key}", f"NBT_MGR_DIR={MGR_DIR}",
                            f"NBT_SDK_DIR={SDK_DIR}", "APP_VERSION=0.1.0", "APP_SEQ=1000"],
                           check=True, capture_output=True)
            out = subprocess.run([str(verify), str(tmp / "supra-dash-0.1.0.nbt"), str(public), "supra-dash",
                                  "nbt_6.5_armv7"], check=True, capture_output=True, text=True).stdout
            self.assertIn("app=supra-dash\n", out)
            self.assertIn("bridge-diag=12:read,18:read,19:read,29:read\n", out)
            if FORM == "native":
                self.assertIn("bridge=1.21\n", out)
                self.assertIn("gamepad,diag,touch,tap\n", out)
                self.assertIn("bridge-tap=tcp:30502@vlan73\n", out)
                self.assertIn("bridge-uses=show,controller\n", out)
            else:
                self.assertIn("bridge=1.26\n", out)
                self.assertIn("bridge-uses=show,controller,runner\n", out)
                self.assertNotIn("bridge-tap", out)
                self.assertIn("bridge-optional=status,live-settings,car-data,gamepad,diag,touch\n", out)


class NoticeTest(unittest.TestCase):
    def test_the_notices_are_current(self):
        if not (SDK_DIR / "tools/third_party_notices.py").exists():
            self.skipTest("no SDK checkout for its notices")
        check = subprocess.run([sys.executable, str(ROOT / "tools/make_notice.py"), "--check"],
                               env=dict(os.environ, NBT_SDK_DIR=str(SDK_DIR)),
                               capture_output=True, text=True)
        if check.returncode and "no picolibc notices" in check.stderr:
            self.skipTest("no NBT toolchain for its notices")
        self.assertEqual(check.returncode, 0, check.stderr)


if __name__ == "__main__":
    unittest.main()
