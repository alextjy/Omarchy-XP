"""Exercise the taskbar scanner against removable, synthetic Linux sysfs trees."""
from contextlib import redirect_stdout
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import cablepeek as viewer


class CableTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.enterContext(patch.object(viewer, "SYS", self.root))
        self.enterContext(patch.object(viewer, "MOUNTINFO", self.root / "mountinfo"))
        self.enterContext(patch.object(viewer, "USB_IDS", [self.root / "usb.ids"]))
        self.addCleanup(viewer.usb_vendors.cache_clear)

    def node(self, relative, **attributes):
        node = self.root / relative
        node.mkdir(parents=True, exist_ok=True)
        for key, value in attributes.items():
            (node / key).write_text(str(value) + "\n")
        return node

    def connections(self):
        return {p["id"]: p for p in viewer.scan()}

    def cable(self, kind, vdo, revision="3.0", second=0):
        path = self.node("class/typec/port0-cable", usb_power_delivery_revision=revision)
        self.node(path / "identity", id_header=hex(kind << 27 | 0x1234), product="0x56780100",
                  product_type_vdo1=hex(vdo), product_type_vdo2=hex(second))
        return self.connections()["port0"]["cable"]

    def test_passive_usb_generations_and_epr(self):
        for code, speed in enumerate((480, 5000, 10000, 40000, 80000)):
            with self.subTest(code=code):
                cable = self.cable(3, 2 << 18 | 2 << 13 | 1 << 5 | code)
                self.assertEqual((cable["kind"], cable["plug"], cable["metres"]), ("passive", "type-c", 2))
                self.assertEqual((cable["vid"], cable["pid"]), ("1234", "5678"))
                self.assertEqual((cable["speed"], cable["watts"]), (speed, 60))
        five_amps = 2 << 18 | 3 << 9 | 2 << 5 | 4
        self.assertEqual(self.cable(3, five_amps)["watts"], 100)
        epr = self.cable(3, five_amps | 1 << 17, "0.0")
        self.assertEqual((epr["epr"], epr["volts"], epr["watts"]), (True, 50, 240))

    def test_pd2_and_unknown_revision(self):
        # Old directionality bits overlap the voltage field on newer cables.
        old = self.cable(3, 1 << 18 | 3 << 9 | 2 << 5 | 2, "2.0")
        self.assertEqual((old["plug"], old["speed"], old["watts"]), ("type-b", 10000, 100))
        self.assertFalse(old.get("usb4"))
        self.assertNotIn("speed", self.cable(3, 3, "2.0"))
        unknown = self.cable(3, 3 << 9 | 2 << 5 | 2, "0.0")
        self.assertFalse(unknown.get("usb4"))
        self.assertNotIn("volts", unknown)
        self.assertNotIn("watts", unknown)

    def test_vendor_lookup_does_not_use_peripheral_models(self):
        viewer.USB_IDS[0].write_text("1234  Example Devices\n\t5678  Unrelated peripheral\n")
        chip = self.cable(3, 0x82022)
        self.assertEqual(chip["vendor"], "Example Devices")
        self.assertNotIn("Unrelated peripheral", str(chip))
        self.node("class/typec/port0-cable/identity", id_header="0x18001235")
        changed = self.connections()["port0"]["cable"]
        self.assertEqual(changed["vid"], "1235")
        self.assertNotIn("vendor", changed)

    def test_active_optical_and_vconn_adapter(self):
        vdo = 3 << 18 | 1 << 5 | 2
        optical = self.cable(4, vdo, second=1 << 10 | 1 << 8)
        self.assertEqual((optical["optical"], optical["plug"]), (True, "captive"))
        self.assertFalse(optical["usb4"])
        self.assertFalse(optical["through"])
        self.assertNotIn("amps", optical)
        self.assertNotIn("watts", optical)
        active = self.cable(4, vdo | 1 << 4, second=1 << 4 | 1)
        self.assertTrue(active["usb4"])
        self.assertFalse(active["usb3"])
        self.assertEqual(active["watts"], 60)
        adapter = self.cable(6, 1 << 14 | 1)
        self.assertEqual((adapter["kind"], adapter["amps"]), ("vpd", 5))
        self.assertNotIn("speed", adapter)

    def test_partial_and_reserved_identity_fields(self):
        partial = self.cable(3, 0)
        self.assertEqual(partial["kind"], "passive")
        self.assertNotIn("speed", partial)
        self.assertNotIn("watts", partial)
        for value in ("-1", "0x100000000", "invalid", "0x67"):
            self.node("class/typec/port0-cable/identity", product_type_vdo1=value)
            chip = self.connections()["port0"]["cable"]
            self.assertNotIn("speed", chip)
            self.assertNotIn("amps", chip)

    def test_unmarked_partner_and_idle_dual_role_port(self):
        self.node("class/typec/port0", power_role="[sink] source", data_role="[host] device")
        self.node("class/typec/port1", power_role="[sink]", orientation="unknown", power_operation_mode="default")
        self.assertEqual(viewer.scan(), [])
        self.node("class/typec/port1", orientation="reverse")
        self.assertIn("port1", self.connections())
        peer = self.node("class/typec/port0/port0-partner", usb_mode="usb2 [usb3] usb4", type="hub")
        self.node(peer / "identity", id_header="0x1800ABCD", product_type_vdo1="0x000a2644")
        self.node(peer / "port0-partner.0", svid="ff01", active="yes")
        self.node("bus/typec/devices/port0-partner.1", svid="0x8087", active="no")
        self.node("bus/typec/devices/port0.0", svid="1234", active="yes")
        port = self.connections()["port0"]
        self.assertEqual((port["role"], port["data"], port["mode"]), ("sink", "host", "usb3"))
        self.assertEqual(port["partner"]["usb"], ["usb2", "usb4"])
        self.assertEqual(port["partner"]["vid"], "ABCD")
        self.assertEqual(port["partner"]["modes"], {"DisplayPort": True, "Thunderbolt": False})
        self.assertEqual(port["cable"], {})
        self.node(peer, usb_mode="usb4")
        self.node("class/typec/port0/port0-cable/port0-plug0/port0-plug0.0", svid="8087")
        port = self.connections()["port0"]
        self.assertEqual(port["mode"], "")
        self.assertEqual(port["partner"]["usb"], ["usb4"])
        self.assertEqual(port["cable"]["modes"], ["Thunderbolt"])

    def test_usb_port_state_before_enumeration(self):
        port = self.node("class/typec/port0", power_role="source")
        usb = self.node("devices/usb1-port2", state="not attached")
        (port / "usb1-port2").symlink_to(usb)
        self.assertEqual(viewer.scan(), [])
        self.node(usb, state="powered")
        self.assertIn("port0", self.connections())
        self.node(usb, state="not attached")
        self.assertEqual(viewer.scan(), [])

    def test_ucsi_partial_contract_and_source_profiles(self):
        controller = self.node("devices/USBC000:00")
        for port in ("port2", "port10"):
            path = self.node("class/typec/" + port, power_role="[sink]")
            (path / "device").symlink_to(controller)
        peer = self.node("class/typec/port10-partner", usb_power_delivery_revision="0.0")
        pd = self.node(peer / "pd4", revision="3.0")
        (peer / "usb_power_delivery").symlink_to(pd)
        supplies = pd / "source-capabilities"
        self.node(supplies / "1:fixed_supply", voltage="5000mV", maximum_current="5000mA")
        self.node(supplies / "2:fixed_supply", voltage="20000mV", maximum_current="3000mA")
        self.node(supplies / "3:programmable_supply", maximum_voltage="21000mV", maximum_current="5000mA",
                  pps_power_limited=1)
        supply = self.node("class/power_supply/ucsi-source-psy-USBC000:002", online=1, type="USB",
                           usb_type="C [PD] PD_PPS", voltage_now=0, current_now=5000000)
        (supply / "device").symlink_to(controller)
        self.node("class/power_supply/ADP1", type="Mains", online=1)
        self.node("class/power_supply/BAT0", type="Battery", present=1, power_now=19000000)
        ports = self.connections()
        self.assertEqual(list(ports), ["port10"])
        self.assertEqual(ports["port10"]["operation"], "usb_power_delivery")
        self.assertEqual(ports["port10"]["revision"], "")
        self.assertEqual(ports["port10"]["systemRevision"], "3.0")
        power = ports["port10"]["power"]
        self.assertEqual((power["protocol"], power["contract"], power["amps"]), ("PD", True, 5))
        self.assertFalse(power.get("watts"))
        self.assertEqual(power["maxWatts"], 60)
        self.assertNotIn("watts", ports["port10"]["cable"])
        self.node(supply, voltage_now=20000000, current_now=3000000)
        self.node(peer, usb_power_delivery_revision="2.0")
        port = self.connections()["port10"]
        self.assertEqual(port["power"]["watts"], 60)
        self.assertEqual(port["revision"], "2.0")
        self.assertNotIn("systemRevision", port)

    def test_unrelated_input_and_local_output(self):
        port = self.node("class/typec/port0", power_role="[sink]")
        self.node("class/typec/port0-partner")
        self.node("class/power_supply/magsafe", type="Mains", online=1, power_now=30000000)
        self.assertEqual(self.connections()["port0"]["power"], {})
        self.assertEqual(self.connections()["magsafe"]["kind"], "MagSafe")
        self.node(port, power_role="sink [source]")
        self.node(port / "usb_power_delivery/source-capabilities/1:fixed_supply", voltage=5000, maximum_current=1500)
        supply = self.node("class/power_supply/tcpm-source-psy-0", type="USB", online=1, current_now=5000000)
        (supply / "device").symlink_to(port)
        self.assertEqual(self.connections()["port0"]["power"], {"maxWatts": 7.5})

    def test_hub_with_peer_link_and_storage(self):
        port = self.node("class/typec/port4", power_role="source")
        self.node("bus/usb/devices/3-1", removable="fixed", speed=5000, bDeviceClass="09")
        hub = self.node("bus/usb/devices/3-1.2", speed=10000, bDeviceClass="09")
        companion = self.node(hub / "port/peer")
        (companion / "connector").symlink_to(port)
        drive = self.node("bus/usb/devices/3-1.2.1", idVendor="1234", idProduct="5678", speed=10000)
        block = self.node(drive / "disk/sda1", dev="8:1")
        (self.node("class/block") / "sda1").symlink_to(block)
        viewer.MOUNTINFO.write_text("77 29 8:1 / /media/USB rw - ext4 /dev/sda1 rw\n")
        self.node("bus/usb/devices/3-1.3", removable="removable", speed=480)
        ports = self.connections()
        self.assertEqual(set(ports), {"port4", "3-1.3"})
        hub, device = ports["port4"]["devices"]
        self.assertTrue(hub["hub"])
        self.assertEqual((device["name"], device["speed"], device["upstream"]), ("1234:5678", 10000, 5000))
        self.assertEqual(device["volumes"], [{"name": "USB", "mount": "77"}])
        viewer.MOUNTINFO.write_text("")
        with patch.object(viewer.os, "execlp") as eject, self.assertRaises(SystemExit):
            viewer.eject("77")
        eject.assert_not_called()

    def external_partition(self, name, dev):
        drive = self.node("bus/usb/devices/1-2", product="SSD")
        block = self.node(drive / "disk" / name, dev=dev)
        (self.node("class/block") / name).symlink_to(block)

    def test_eject_uses_full_path_with_unicode_and_escaped_spaces(self):
        self.external_partition("sda1", "8:1")
        viewer.MOUNTINFO.write_text("77 29 8:1 / /run/media/sam/Photos\u30002026\\040A rw - ext4 /dev/sda1 rw\n")
        volume = self.connections()["1-2"]["devices"][0]["volumes"][0]
        with patch.object(viewer.os, "execlp", side_effect=SystemExit(0)) as eject, self.assertRaises(SystemExit):
            viewer.eject(volume["mount"])
        eject.assert_called_once_with("gio", "gio", "mount", "--eject", "--", "/run/media/sam/Photos\u30002026 A")
        self.assertEqual(volume["name"], "Photos\u30002026 A")

    def test_eject_rejects_a_reused_id_or_covered_mount(self):
        self.external_partition("sda1", "8:1")
        self.external_partition("sda2", "8:2")
        selected = ("77", "8:1", "/media/Photos")
        for changed in ([("77", "8:2", "/media/Photos")],
                        [("77", "8:2", "/media/Backup")],
                        [("77", "8:1", "/media/Other")],
                        [selected, ("88", "8:2", "/media/Photos")]):
            with (self.subTest(changed=changed),
                  patch.object(viewer, "mounts", side_effect=[[selected], changed, changed]),
                  patch.object(viewer.os, "execlp") as eject):
                with self.assertRaises(SystemExit):
                    viewer.eject("77")
                eject.assert_not_called()

    def test_reverse_links_and_asymmetric_usb4(self):
        port = self.node("class/typec/port3")
        peer = self.node("class/typec/port3-partner")
        (peer / "1-2").symlink_to(self.node("bus/usb/devices/1-2", speed=480))
        (port / "drm_connector").symlink_to(self.node("class/drm/card0-DP-1", status="connected"))
        self.node("class/drm/card0-eDP-1", status="connected")
        self.node("class/drm/card1-HDMI-A-1", status="connected")
        self.node("class/drm/card1-DP-2", status="disconnected")
        bus = self.root / "bus/thunderbolt/devices"
        host = self.node(bus / "1-0/usb4_port3", link="usb4")
        (host / "connector").symlink_to(port)
        self.node(bus / "1-0/usb4_port4", link="none")
        self.node(bus / "1-3", rx_speed="40.0 Gb/s", rx_lanes=3, tx_speed="40.0 Gb/s", tx_lanes=1)
        self.node(bus / "1-103", device_name="Dock")
        ports = self.connections()
        self.assertEqual(set(ports), {"port3", "card1-HDMI-A-1"})
        self.assertEqual(ports["port3"]["displays"], ["DP-1"])
        self.assertEqual(ports["port3"]["devices"][0]["id"], "1-2")
        routers = {d["id"]: d for d in ports["port3"]["thunderbolt"]}
        self.assertEqual((routers["1-3"]["rx"], routers["1-3"]["tx"]), (120, 40))
        self.assertNotIn("rx", routers["1-103"])

    def test_physical_link_and_external_connector_only(self):
        for iface in ("wlp1", "enp2", "bridge0", "eth3"):
            path = self.node("class/net/" + iface, type=1, carrier=1, speed=2500)
            if iface != "bridge0":
                self.node(path / "device")
        self.node("class/net/wlp1/phy80211")
        self.node("class/net/eth3", carrier=0)
        for iface, driver in (("enx1234", "rndis_host"), ("ens3", "virtio_net")):
            path = self.node("class/net/" + iface, type=1, carrier=1)
            (self.node(path / "device") / "driver").symlink_to(self.node("drivers/" + driver))
        self.node("class/net/usb0", type=1, carrier=1, speed=-1)
        self.node("class/net/usb0/device")
        self.node("class/net/usb0/phydev")
        self.node("class/extcon/extcon0", state="USB-HOST=1\nDCP=0\nHDMI=1")
        self.node("class/extcon/extcon1/cable.0", name="HEADPHONE", state=1)
        self.node("bus/thunderbolt/devices/0-0/usb4_port1", link="tbt")
        ports = self.connections()
        self.assertEqual(set(ports), {"net-enp2", "net-usb0", "extcon0", "extcon1", "tb0-1"})
        self.assertEqual(ports["net-enp2"]["speed"], 2500)
        self.assertNotIn("speed", ports["net-usb0"])
        self.assertEqual(ports["extcon0"]["extcon"], ["HDMI", "USB-HOST"])
        self.assertEqual(ports["extcon1"]["extcon"], ["HEADPHONE"])
        self.assertEqual(ports["tb0-1"]["thunderbolt"][0]["link"], "tbt")

    def test_hotplug_without_telemetry_toasts(self):
        self.node("class/typec/port0-partner")
        initial = viewer.scan()
        self.assertEqual(viewer.snapshot(None, initial, set())["added"], [])
        self.cable(3, 0x82022)
        updated = viewer.scan()
        self.assertEqual(viewer.snapshot(initial, updated, set())["added"], [])
        self.assertIsNone(viewer.snapshot(updated, updated, set()))
        self.node("class/typec/port0-cable/identity", product="0x56680100")
        self.assertEqual(viewer.snapshot(updated, viewer.scan(), set())["added"], ["port0"])
        updated = viewer.scan()
        drive = self.node("bus/usb/devices/1-2", devnum=4)
        (drive / "typec").symlink_to(self.root / "class/typec/port0-partner")
        plugged = viewer.scan()
        self.assertEqual(viewer.snapshot(updated, plugged, set())["added"], ["port0"])
        self.node(drive, devnum=5)
        self.assertEqual(viewer.snapshot(plugged, viewer.scan(), set())["added"], ["port0"])
        self.assertEqual(viewer.snapshot(plugged, [], set()), {"ports": [], "added": []})

    def test_hidden_watch_sleeps_until_an_event_and_rescans_on_reveal(self):
        events, network, control = Mock(), Mock(), Mock()
        clock = Mock(return_value=1)
        events.recv.return_value = b"add@/devices/usb1\0SUBSYSTEM=usb\0"
        waits = []
        ready = iter(([events], [], [], [], [], [control], [control], [], [control]))

        def wait(sockets, writers, errors, timeout):
            waits.append(timeout)
            readers = next(ready)
            if not readers:
                clock.return_value += timeout
            return readers, [], []

        with (redirect_stdout(io.StringIO()), patch.object(viewer.select, "select", wait),
              patch.object(viewer.time, "monotonic", clock), patch.object(sys, "stdin", control),
              patch.object(viewer.os, "read", side_effect=[b"1", b"0", b""]),
              patch.object(viewer, "scan", return_value=[]) as scan):
            viewer.watch_loop(events, network)
        self.assertEqual(waits, [None, 0.25, 1, 1, 1, None, 1, 1, None])
        self.assertEqual(scan.call_count, 7)

    def test_watch_without_netlink(self):
        control = Mock()
        clock = Mock(return_value=0)
        stream = io.StringIO()

        def wait(sockets, writers, errors, timeout):
            self.assertEqual(sockets, [control])
            self.assertEqual(timeout, 1)
            if clock.return_value:
                return [control], [], []
            clock.return_value += timeout
            self.node("class/power_supply/usb", type="USB", present=1)
            return [], [], []

        with (redirect_stdout(stream), patch.object(viewer.select, "select", wait),
              patch.object(viewer.socket, "socket", side_effect=OSError),
              patch.object(viewer.time, "monotonic", clock), patch.object(sys, "stdin", control),
              patch.object(viewer.os, "read", return_value=b"")):
            viewer.watch()
        self.assertEqual([json.loads(line)["added"] for line in stream.getvalue().splitlines()], [[], ["usb"]])

    def test_watch_rapid_swap_and_disconnect(self):
        self.node("class/typec/port0-partner")
        events = Mock()
        events.recv.side_effect = [action + b"@/devices/typec/port0/port0-partner\0SUBSYSTEM=typec\0"
                                  for action in (b"remove", b"add")]
        stream = io.StringIO()
        control = Mock()
        clock = Mock(return_value=0)
        ready = iter(([events], [events], [], [control]))

        def wait(sockets, writers, errors, timeout):
            readers = next(ready)
            if not readers:
                self.assertLess(timeout, 1)
                clock.return_value += timeout
            return readers, [], []

        with (redirect_stdout(stream), patch.object(viewer.select, "select", wait),
              patch.object(viewer.time, "monotonic", clock), patch.object(sys, "stdin", control),
              patch.object(viewer.os, "read", return_value=b"")):
            viewer.watch_loop(events, None)
        self.assertEqual([json.loads(line)["added"] for line in stream.getvalue().splitlines()], [[], ["port0"]])
