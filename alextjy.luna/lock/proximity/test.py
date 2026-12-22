"""Run with dbus-run-session. No system bus, Bluetooth adapter or live session is used."""
import hashlib
import json
import os
from pathlib import Path
import select
import subprocess
import sys
import tempfile

from gi.repository import Gio, GLib


BLUEZ = "org.bluez"
ADAPTER = "/org/bluez/hci0"
LOGIN = "org.freedesktop.login1"
MANAGER = "org.freedesktop.DBus.ObjectManager"
PROPERTIES = "org.freedesktop.DBus.Properties"
GATT = "org.bluez.GattManager1"
LE = "org.bluez.LEAdvertisingManager1"
CH = "org.bluez.GattCharacteristic1"
SESSION = "/org/freedesktop/login1/session/test"
ROOT = Path(__file__).resolve().parents[3]
variant = GLib.Variant


class Phone:
    def __init__(self, temp):
        self.key = temp / "key.pem"
        self.java = None
        if os.environ.get("JAVA_HOME"):
            tools = Path(os.environ["JAVA_HOME"]) / "bin"
            package = "io.github.alextjy.luna.nearby"
            subprocess.run([tools / "javac", "-d", temp,
                            ROOT / "android/src" / package.replace(".", "/") / "Proof.java",
                            ROOT / "android/tests/Phone.java"], check=True)
            self.java = subprocess.Popen([tools / "java", "-cp", temp, package + ".Phone"],
                                         stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
            self.display = self.java.stdout.readline().strip()
        else:
            subprocess.run(["openssl", "genpkey", "-algorithm", "EC", "-pkeyopt", "ec_paramgen_curve:P-256",
                            "-out", self.key], check=True)

    def sign(self, nonce):
        if self.java:
            print(nonce.hex(), file=self.java.stdin, flush=True)
            packet = bytes.fromhex(self.java.stdout.readline())
            assert self.display.replace(" ", "").lower() == hashlib.sha256(packet[1:92]).hexdigest()[:16]
            return packet
        public = subprocess.check_output(["openssl", "pkey", "-in", self.key, "-pubout", "-outform", "DER"])
        level = bytes([201])
        signature = subprocess.check_output(["openssl", "dgst", "-sha256", "-sign", self.key],
                                            input=b"Luna proximity v1" + nonce + level)
        return level + public + signature

    def close(self):
        if self.java:
            self.java.stdin.close()
            self.java.wait(timeout=3)


class Desktop:
    def __init__(self):
        self.loop = GLib.MainLoop()
        self.bus = Gio.bus_get_sync(Gio.BusType.SESSION)
        self.objects = []
        self.active = True
        self.lid_closed = False
        self.error = None
        for name in (BLUEZ, LOGIN):
            result = self.bus.call_sync("org.freedesktop.DBus", "/org/freedesktop/DBus",
                "org.freedesktop.DBus", "RequestName", variant("(su)", (name, 0)), None, 0, 2000, None)
            assert result.unpack() == (1,)
        self.register("/", MANAGER, "GetManagedObjects", [], "a{oa{sa{sv}}}")
        self.register(ADAPTER, GATT, "RegisterApplication", ["o", "a{sv}"])
        self.register(ADAPTER, LE, "RegisterAdvertisement", ["o", "a{sv}"])
        self.register("/org/freedesktop/login1", LOGIN + ".Manager", "GetSession", ["s"], "o",
                      '<property name="LidClosed" type="b" access="read"/>')
        session = Gio.DBusNodeInfo.new_for_xml("""<node><interface name="org.freedesktop.login1.Session">
            <property name="Active" type="b" access="read"/>
            <property name="Remote" type="b" access="read"/>
            <property name="Type" type="s" access="read"/>
        </interface></node>""")
        self.objects.append(session)
        self.bus.register_object(SESSION, session.interfaces[0], None, self.property)
        self.bus.signal_subscribe(None, PROPERTIES, "PropertiesChanged", None, CH, 0, self.challenge)

    def property(self, bus, sender, path, interface, key):
        if key == "LidClosed":
            return variant("b", self.lid_closed)
        return {"Active": variant("b", self.active), "Remote": variant("b", False),
                "Type": variant("s", "wayland")}[key]

    def register(self, path, interface, method, inputs, output=None, properties=""):
        args = "".join(f'<arg type="{arg}" direction="in"/>' for arg in inputs)
        if output:
            args += f'<arg type="{output}" direction="out"/>'
        xml = f'<node><interface name="{interface}"><method name="{method}">{args}</method>{properties}</interface></node>'
        spec = Gio.DBusNodeInfo.new_for_xml(xml)
        self.objects.append(spec)
        self.bus.register_object(path, spec.interfaces[0], self.dispatch, self.property)

    def set_lid(self, closed):
        self.lid_closed = closed
        values = {"LidClosed": variant("b", closed)}
        self.bus.emit_signal(None, "/org/freedesktop/login1", PROPERTIES, "PropertiesChanged",
                             variant("(sa{sv}as)", (LOGIN + ".Manager", values, [])))

    def exercise_lid(self):
        # The monitor starts without a GATT application or a paired phone.
        env = dict(os.environ, DBUS_SYSTEM_BUS_ADDRESS=os.environ["DBUS_SESSION_BUS_ADDRESS"])
        expected = iter([(False, False), (True, False), (True, True), (False, False), (True, False), (False, False)])
        with subprocess.Popen([sys.argv[1], "--lid"], env=env, stdout=subprocess.PIPE, bufsize=0) as monitor:
            def receive(*_):
                try:
                    message = json.loads(monitor.stdout.readline())
                    assert message["event"] == "lid" and message["at"] > 0
                    assert (message["closed"], message["sleeping"]) == next(expected), message
                    step = next(actions, None)
                    if step:
                        step()
                        return True
                    self.loop.quit()
                except Exception as error:
                    self.fail(error)
                return False

            def sleep_change(sleeping):
                if not sleeping:
                    self.lid_closed = False  # No separate switch signal during suspend.
                self.bus.emit_signal(None, "/org/freedesktop/login1", LOGIN + ".Manager",
                                     "PrepareForSleep", variant("(b)", (sleeping,)))

            actions = iter([lambda: self.set_lid(True), lambda: sleep_change(True), lambda: sleep_change(False),
                            lambda: self.set_lid(True), lambda: self.set_lid(False)])
            watch = GLib.io_add_watch(monitor.stdout, GLib.PRIORITY_DEFAULT, GLib.IO_IN | GLib.IO_HUP, receive)
            deadline = GLib.timeout_add_seconds(4, self.fail, TimeoutError("Missing lid event"))
            try:
                self.loop.run()
            finally:
                for source in (watch, deadline):
                    if self.loop.get_context().find_source_by_id(source):
                        GLib.source_remove(source)
                monitor.terminate()
            if self.error:
                raise self.error

    def call(self, path, iface, method, args=None):
        # BlueZ and logind share this test loop. Dispatch nested property reads.
        waiting = GLib.MainLoop()
        result = []

        def finished(bus, reply):
            result.append(reply)
            waiting.quit()

        self.bus.call(self.sender, path, iface, method, args, None, 0, 2000, None, finished)
        waiting.run()
        return self.bus.call_finish(result[0]).unpack()

    def dispatch(self, bus, sender, path, interface, method, params, invocation):
        try:
            if method == "GetManagedObjects":
                objects = {ADAPTER: {GATT: {}, LE: {}, "org.bluez.Adapter1": {"Powered": variant("b", True)}}}
                invocation.return_value(variant("(a{oa{sa{sv}}})", (objects,)))
            elif method == "GetSession":
                invocation.return_value(variant("(o)", (SESSION,)))
            elif method == "RegisterApplication":
                self.sender = sender
                app = params.unpack()[0]
                tree, = self.call(app, MANAGER, "GetManagedObjects")
                self.path = next(p for p in tree if CH in tree[p])
                flags = tree[self.path][CH]["Flags"]
                assert {"encrypt-authenticated-notify", "encrypt-authenticated-write"} <= set(flags)
                invocation.return_value(None)
            else:
                ad, = self.call(params.unpack()[0], PROPERTIES, "GetAll", variant("(s)", ("org.bluez.LEAdvertisement1",)))
                assert ad["Type"] == "peripheral" and len(ad["ServiceUUIDs"]) == 1
                invocation.return_value(None)
                self.call(self.path, CH, "StartNotify")
        except Exception as exc:
            self.fail(exc)

    def fail(self, error):
        self.error = error
        self.loop.quit()
        return False

    def send(self, packet, valid):
        options = {"link": variant("s", "LE"), "device": variant("o", ADAPTER + "/dev_PHONE")}
        try:
            self.call(self.path, CH, "WriteValue", variant("(aya{sv})", (packet, options)))
            assert valid
        except GLib.Error as error:
            assert not valid and "NotAuthorized" in str(error), error

    def sleep(self, sleeping, old_packet):
        self.bus.emit_signal(None, "/org/freedesktop/login1", LOGIN + ".Manager",
                             "PrepareForSleep", variant("(b)", (sleeping,)))
        # The method call follows the signal on the same connection.
        self.send(old_packet, False)
        assert json.loads(self.process.stdout.readline())["event"] == "reset"

    def challenge(self, bus, sender, path, iface, signal, params):
        if sender != self.sender:
            return
        try:
            nonce = bytes(params.unpack()[1]["Value"])
            assert len(nonce) == 16
            packet = self.phone.sign(nonce)
            if self.suspend:
                self.suspend = False
                self.sleep(True, packet)
                self.sleep(False, packet)
                return  # Wait for a new challenge after resume.
            self.send(packet[:92], False)
            self.send(bytes([202]) + packet[1:], False)
            self.send(packet, self.matches)
            self.send(packet, False)
            if self.matches:
                reading = json.loads(self.process.stdout.readline())
                if self.active:
                    assert reading.get("rssi") == -55 and reading["fingerprint"] == self.fingerprint, reading
                else:
                    assert reading["event"] == "reset"
            if self.bearer_loss == "removed":
                self.bus.emit_signal(None, "/", MANAGER, "InterfacesRemoved",
                    variant("(oas)", (ADAPTER + "/dev_PHONE", ["org.bluez.Device1"])))
            elif self.bearer_loss:
                # A bonded peer can keep its subscription across a physical disconnect.
                self.bus.emit_signal(None, "/", MANAGER, "InterfacesRemoved",
                    variant("(oas)", (ADAPTER + "/dev_PHONE", ["org.bluez.Bearer.BREDR1"])))
                for peer, interface in (("OTHER", "org.bluez.Bearer.LE1"),
                                        ("PHONE", "org.bluez.Bearer.BREDR1")):
                    self.bus.emit_signal(None, ADAPTER + "/dev_" + peer, PROPERTIES, "PropertiesChanged",
                        variant("(sa{sv}as)", (interface, {"Connected": variant("b", False)}, [])))
                self.bus.flush_sync(None)
                assert not select.select([self.process.stdout], [], [], 0.1)[0], "Unexpected disconnect"
                self.bus.emit_signal(None, ADAPTER + "/dev_PHONE", PROPERTIES, "PropertiesChanged",
                    variant("(sa{sv}as)", ("org.bluez.Bearer.LE1", {"Connected": variant("b", False)}, [])))
            else:
                self.call(path, CH, "StopNotify")
            assert select.select([self.process.stdout], [], [], 1)[0], "Missing disconnect event"
            assert json.loads(self.process.stdout.readline())["event"] == "disconnected"
            if self.bearer_loss:
                self.bearer_loss = False
                self.send(packet, False)
                return  # BlueZ can resume notifications without another StartNotify.
            if self.reconnect:
                self.reconnect = False
                self.call(path, CH, "StartNotify")
                self.send(packet, False)
                return
            self.loop.quit()
        except Exception as exc:
            self.fail(exc)

    def exercise(self, phone, pin, active=True, suspend=False, bearer_loss=None):
        self.bearer_loss = bearer_loss
        self.reconnect = active and pin == self.fingerprint and not suspend and not bearer_loss
        self.phone = phone
        self.active = active
        self.suspend = suspend
        self.matches = pin in ("--pair", self.fingerprint)
        env = dict(os.environ, DBUS_SYSTEM_BUS_ADDRESS=os.environ["DBUS_SESSION_BUS_ADDRESS"])
        with subprocess.Popen([sys.argv[1], pin], env=env, stdout=subprocess.PIPE, bufsize=0) as self.process:
            def ready(*_):
                line = self.process.stdout.readline()
                if not line or json.loads(line)["event"] != "ready":
                    self.fail(AssertionError("GATT registration failed"))
                return False

            watch = GLib.io_add_watch(self.process.stdout, GLib.PRIORITY_DEFAULT, GLib.IO_IN | GLib.IO_HUP, ready)
            deadline = GLib.timeout_add_seconds(7, self.fail, TimeoutError("Missing GATT event"))
            try:
                self.loop.run()
            finally:
                for source in (watch, deadline):
                    if self.loop.get_context().find_source_by_id(source):
                        GLib.source_remove(source)
                self.process.terminate()
                self.process.wait(timeout=2)
            if self.error:
                raise self.error
            assert not self.process.stdout.read()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as scratch:
        phone = Phone(Path(scratch))
        try:
            desktop = Desktop()
            desktop.exercise_lid()
            desktop.fingerprint = hashlib.sha256(phone.sign(bytes(16))[1:92]).hexdigest()
            desktop.exercise(phone, "--pair")
            desktop.exercise(phone, desktop.fingerprint)
            desktop.exercise(phone, desktop.fingerprint, bearer_loss="disconnected")
            desktop.exercise(phone, desktop.fingerprint, bearer_loss="removed")
            desktop.exercise(phone, desktop.fingerprint, suspend=True)
            desktop.exercise(phone, desktop.fingerprint, active=False)
            desktop.exercise(phone, "0" * 64)
            print("Luna Nearby GATT checks passed")
        finally:
            phone.close()
