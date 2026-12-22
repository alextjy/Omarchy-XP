"""Read Linux cable, port and peripheral information for the Luna taskbar."""

from contextlib import ExitStack
from functools import cache
import json
import os
from pathlib import Path
import re
import select
import socket
import sys
import time


SYS = Path("/sys")
MOUNTINFO = Path("/proc/self/mountinfo")
USB_IDS = (Path("/usr/share/hwdata/usb.ids"), Path("/usr/share/usb.ids"), Path("/usr/share/misc/usb.ids"))


def read(path):
    # Attributes can disappear between any two reads during unplug.
    try:
        with path.open(encoding="utf-8", errors="replace") as stream:
            return stream.read(4096).strip()
    except OSError:
        return ""


def number(path):
    match = re.fullmatch(r"(-?\d{1,16}(?:\.\d+)?)\s*(?:m[AVW]|Gb/s)?", read(path))
    return float(match[1]) if match else 0


def selected(path):
    value = read(path)
    match = re.search(r"\[([^]]+)]", value)
    if match:
        return match[1]
    return "" if " " in value else value


def identity(path):
    value = read(path)
    return int(value, 16) if re.fullmatch(r"(?:0[xX])?[\da-fA-F]{1,8}", value) else 0


@cache
def usb_vendors():
    # Only the VID owner is shared with USB device IDs. A PD product ID
    # must not be used to guess a cable model from a USB peripheral name.
    for path in USB_IDS:
        try:
            with path.open(encoding="utf-8", errors="replace") as stream:
                return {line[:4].upper(): line[6:].strip() for line in stream
                        if re.match(r"^[0-9a-fA-F]{4}  ", line)}
        except OSError:
            continue
    return {}


def product_ids(path):
    header = identity(path / "identity/id_header")
    pid = identity(path / "identity/product") >> 16
    result = {}
    if header & 0xffff:
        result["vid"] = f"{header & 0xffff:04X}"
        vendor = usb_vendors().get(result["vid"])
        if vendor and vendor != "Unknown":
            result["vendor"] = vendor
    if pid:
        result["pid"] = f"{pid:04X}"
    return header, result


def pd_device(path):
    # Some drivers register a child PD device before publishing the class link.
    linked = path / "usb_power_delivery"
    if linked.is_dir():
        return linked
    children = [p for p in path.glob("pd*") if re.fullmatch(r"pd\d+", p.name)]
    return children[0] if len(children) == 1 else linked


def revision(path):
    value = read(path)
    return value if re.fullmatch(r"[1-9]\d*\.\d+", value) else ""


def cable_signaling(code, pd3, active, second):
    speed = {0: 480, 1: 5000, 2: 10000, 3: 40000, 4: 80000}.get(code)
    result = {}
    if second:
        # Active Cable VDO 2 has inverted support flags. Zero is also what
        # sysfs returns for a VDO the firmware hasn't published.
        result["optical"] = bool(second & (1 << 10))
        result["usb4"] = code in (2, 3, 4) and not second & (1 << 8)
        result["usb3"] = not second & (1 << 4)
        if code == 0 and second & (1 << 5):
            return result
        if code in (1, 2) and not (result["usb3"] or result["usb4"]):
            return result
        if code in (3, 4) and not result["usb4"]:
            return result
    elif not active and pd3 and code in (2, 3, 4):
        result["usb4"] = True
    if speed and (code <= 2 or pd3):
        result["speed"] = speed
    return result


def marker(cable):
    """Decode Discover Identity on the cable (SOP'), never the partner's VDO."""
    if not cable.is_dir():
        return {}
    header, result = product_ids(cable)
    vdo = identity(cable / "identity/product_type_vdo1")
    kind = {3: "passive", 4: "active", 6: "vpd"}.get((header >> 27) & 7) if header else read(cable / "type")
    result["plug"] = read(cable / "plug_type")
    result["revision"] = revision(cable / "usb_power_delivery_revision")
    if kind not in ("passive", "active", "vpd"):
        return result
    result["kind"] = kind
    if not vdo:
        return result

    # A VCONN-powered adapter has its own charge-through VDO layout.
    if kind == "vpd":
        result["through"] = bool(vdo & 1)
        if result["through"]:
            result["amps"] = 5 if vdo & (1 << 14) else 3
        return result

    # USB PD 3.2 tables 6.41–6.43. Some UCSI drivers return revision 0.0.
    # Version, connector and EPR bits reserved in PD 2 can identify a newer VDO.
    code = vdo & 7
    active = kind == "active"
    pd2 = result["revision"].startswith("2.")
    second = identity(cable / "identity/product_type_vdo2") if active and not pd2 else 0
    modern_fields = any(((header >> 21) & 3, (vdo >> 21) & 7, vdo & (1 << 17), second, code in (3, 4)))
    pd3 = not pd2 and (result["revision"].startswith("3.") or modern_fields)
    plug = (vdo >> 18) & 3
    if result["plug"] in ("", "unknown") and (pd2 or plug >= 2):
        result["plug"] = ("type-a", "type-b", "type-c", "captive")[plug]

    result.update(cable_signaling(code, pd3, active, second))
    latency = (vdo >> 13) & 15
    if kind == "passive" and 1 <= latency <= 8:
        result["metres"] = latency
    if active and not vdo & (1 << 4):
        result["through"] = False
        return result

    # Bits 10:9 are directionality in PD 2. Deprecated 30/40 V codes mean
    # 20 V. A 50 V rating alone does not authorize a 48 V EPR contract.
    voltage_code = (vdo >> 9) & 3
    if pd2 or pd3 or voltage_code == 0:
        result["volts"] = 50 if pd3 and voltage_code == 3 else 20
    amps = {1: 3, 2: 5}.get((vdo >> 5) & 3)
    if amps:
        result["amps"] = amps
        if "volts" in result:
            result["epr"] = amps == 5 and result["volts"] == 50 and bool(vdo & (1 << 17))
            result["watts"] = amps * (48 if result["epr"] else 20)
    return result


def source_max(source):
    # Each PDO has its own voltage/current pair. Independent maxima can
    # belong to different profiles, so never multiply them across PDOs.
    best = 0
    for pdo in (pd_device(source) / "source-capabilities").glob("*:*"):
        if number(pdo / "pps_power_limited"):
            # These two PPS limits cannot necessarily be delivered together.
            continue
        mv = number(pdo / "voltage") or number(pdo / "maximum_voltage")
        best = max(best, number(pdo / "maximum_power") / 1000,
                   mv * number(pdo / "maximum_current") / 1e6,
                   15 * number(pdo / "maximum_current_9V_to_15V") / 1000,
                   20 * number(pdo / "maximum_current_15V_to_20V") / 1000)
    return best


def connector(path):
    if not path.is_dir():
        return ""
    target = path.resolve().name.removesuffix("-partner")
    return target if re.fullmatch(r"port\d+", target) else ""


def supply_ports(ports):
    """Associate power supplies by sysfs links or the controller's UCSI connector number."""
    ports_by_name = {port.name for port in ports}
    controllers = {}
    for port in ports:
        controller = (port / "device").resolve()
        controllers.setdefault(controller, []).append(port.name)
    matched = {}
    other = []
    for supply in sorted((SYS / "class/power_supply").glob("*")):
        kind = read(supply / "type")
        if not (kind.startswith("USB") or kind == "Mains"):
            continue
        online = read(supply / "online") or read(supply / "present")
        if online not in ("1", "2", "3"):
            continue
        controller = (supply / "device").resolve()
        candidates = controllers.get(controller, [])
        name = connector(supply / "typec") or connector(supply / "device") or connector(supply / "connector")
        if not name and supply.name.startswith("ucsi-source-psy-"):
            # UCSI connectors start at 1 on each controller, Type-C ports at 0 globally.
            prefix = "ucsi-source-psy-" + controller.name
            index = supply.name.removeprefix(prefix)
            if index.isdigit() and 1 <= int(index) <= len(candidates):
                name = candidates[int(index) - 1]
        elif not name and len(candidates) == 1:
            name = candidates[0]
        if name in ports_by_name and name not in matched:
            matched[name] = supply
        else:
            other.append((kind, supply))
    return matched, other


def power(supply, output):
    # UCSI and TCPM describe the input contract. Neither measures port output.
    if output:
        return {}
    tcpm = supply.name.startswith("tcpm-source-psy-")
    contract = tcpm or supply.name.startswith("ucsi-source-psy-")
    volts = max(number(supply / "voltage_now"), 0) / 1e6
    amps = abs(number(supply / "current_now")) / 1e6
    watts = abs(number(supply / "power_now")) / 1e6 or volts * amps
    protocol = selected(supply / "usb_type")
    readings = {
        "volts": volts, "amps": amps, "watts": watts,
        "maxVolts": number(supply / "voltage_max") / 1e6,
        "maxAmps": number(supply / "current_max") / 1e6,
        "maxWatts": number(supply / ("input_power_limit" if tcpm else "power_max")) / 1e6,
    }
    # UCSI uses zero for an unavailable reading, e.g. no selected source PDO.
    return {
        "name": read(supply / "model_name"),
        "protocol": "" if protocol == "Unknown" else protocol,
        "contract": contract,
        **{key: value for key, value in readings.items() if value > 0},
    }


def typec_child(parent, name):
    child = SYS / "class/typec" / name
    return child if child.is_dir() else parent / name


def alternate_modes(node):
    # A partner advertises modes even when none are active. A plug's modes
    # describe the cable. Local port modes alone never prove a connection.
    modes = {}
    pattern = node.name + ".*"
    paths = {p.name: p for base in (SYS / "bus/typec/devices", SYS / "class/typec", node)
             for p in base.glob(pattern)}
    for path in sorted(paths.values()):
        svid = identity(path / "svid")
        if not 0 < svid <= 0xffff:
            continue
        label = {0xff01: "DisplayPort", 0x8087: "Thunderbolt", 0x0955: "VirtualLink"}.get(svid, f"SVID {svid:04X}")
        modes[label] = modes.get(label, False) or read(path / "active") in ("yes", "1")
    return modes


def typec_paths():
    root = SYS / "class/typec"
    names = set()
    for path in root.glob("port*"):
        match = re.fullmatch(r"(port\d+)(?:-partner|-cable|-plug[01])?", path.name)
        if match:
            names.add(match[1])
    return [root / name for name in sorted(names, key=lambda name: int(name[4:]))]


def attached_usb_port(path):
    # Some firmware exposes an attached USB port before device enumeration.
    states = ("attached", "powered", "unauthenticated", "default", "addressed", "configured", "suspended")
    return any(read(link / "state") in states for link in path.glob("usb*-port*"))


def add_typec(ports, paths):
    supplies, other = supply_ports(paths)
    for path in paths:
        name = path.name
        partner = typec_child(path, name + "-partner")
        cable = typec_child(path, name + "-cable")
        plugs = [typec_child(cable, name + suffix) for suffix in ("-plug0", "-plug1")]
        supply = supplies.get(name)
        role = selected(path / "power_role")
        orientation = read(path / "orientation")
        operation = read(path / "power_operation_mode")
        # Idle dual-role ports also have a role and may advertise output PDOs.
        if not (supply or name in ports or partner.is_dir() or cable.is_dir()
                or any(plug.is_dir() for plug in plugs) or orientation in ("normal", "reverse")
                or operation == "usb_power_delivery" or (role == "sink" and operation in ("1.5A", "3.0A"))
                or attached_usb_port(path)):
            continue
        panel = read(path / "physical_location/panel")
        if panel in ("", "unknown"):
            panel = read(path / "physical_location/horizontal_position")
        chip = marker(cable)
        modes = sorted({mode for plug in plugs for mode in alternate_modes(plug)})
        if modes:
            chip["modes"] = modes
        _, peer = product_ids(partner)
        peer["type"] = read(partner / "type")
        peer["accessory"] = read(partner / "accessory_mode")
        peer["pd"] = read(partner / "supports_usb_power_delivery") == "yes"
        peer["modes"] = alternate_modes(partner)
        # usb_mode lists capabilities, with brackets around the active one.
        usb_modes = read(partner / "usb_mode").split()
        peer["usb"] = [mode for mode in usb_modes if mode in ("usb2", "usb3", "usb4")]
        active = next((mode[1:-1] for mode in usb_modes if mode.startswith("[") and mode.endswith("]")), "")
        if not operation and (partner / "usb_power_delivery").is_dir():
            operation = "usb_power_delivery"
        power_info = power(supply, role == "source") if supply else {}
        if role in ("sink", "source"):
            maximum = source_max(path if role == "source" else partner)
            if maximum:
                power_info["maxWatts"] = maximum
        port = connection(ports, name, "USB-C")
        port.update({
            "side": panel, "role": role, "data": selected(path / "data_role"),
            "mode": active, "operation": operation,
            "revision": revision(partner / "usb_power_delivery_revision"),
            "cable": chip, "partner": peer, "power": power_info,
        })
        # On UCSI the PD class device can contain the controller's version.
        # Prefer the partner's own report and identify the fallback in the UI.
        if not port["revision"]:
            port["systemRevision"] = revision(pd_device(partner) / "revision")

    # Do not attach an unrelated charger to a port by process of elimination.
    # A generic online-only AC adapter often mirrors the active USB supply.
    has_usb = bool(supplies) or any(kind.startswith("USB") for kind, _ in other)
    for kind, supply in other:
        info = power(supply, False)
        label = "MagSafe" if "magsafe" in (supply.name + info.get("name", "")).lower() else kind
        if label == "Mains" and has_usb and not any(info.values()):
            continue
        ports[supply.name] = {"id": supply.name, "kind": label, "role": "sink",
                              "power": info, "devices": []}


def connector_links(paths):
    """Reverse links can be present when the device-side link is missing."""
    links = {}
    for path in paths:
        peer = typec_child(path, path.name + "-partner")
        for parent, pattern in ((path, "usb*"), (path, "drm_connector"), (peer, "[0-9]*-*")):
            for link in parent.glob(pattern):
                if link.is_symlink() and link.is_dir() and link.name != "usb_power_delivery":
                    links[link.resolve()] = path.name
    return links


def connection(ports, key, kind):
    if re.fullmatch(r"port\d+", key):
        kind = "USB-C"
    return ports.setdefault(key, {"id": key, "kind": kind, "devices": []})


def usb_connector(path, links):
    name = connector(path / "typec") or links.get(path.resolve())
    if name:
        return name
    # The USB 2 and SuperSpeed halves of one physical socket are peers.
    for port in (path / "port", path / "port/peer"):
        name = connector(port / "connector") or links.get(port.resolve())
        if name:
            return name
    return ""


def add_usb(ports, links):
    devices = SYS / "bus/usb/devices"
    speeds = {}
    groups = {}
    owners = {}
    paths = [p for p in devices.glob("*-*") if re.fullmatch(r"\d+-\d+(?:\.\d+)*", p.name)]
    for path in sorted(paths, key=lambda p: list(map(int, re.split(r"[-.]", p.name)))):
        if not path.is_dir():
            continue
        parent = path.name.rpartition(".")[0]
        # Keep the device's negotiated link distinct from upstream bottlenecks.
        rate = max(0, number(path / "speed"))
        upstream = speeds.get(parent)
        speeds[path.name] = min(rate, upstream) if rate and upstream else rate or upstream

        # External sockets can sit behind an internal hub. Follow the nearest
        # explicit connector, then inherit the external parent for a dock.
        key = usb_connector(path, links) or groups.get(parent)
        if not key and (read(path / "removable") == "fixed" or read(path / "port/connect_type") == "hardwired"):
            continue
        groups[path.name] = key or path.name
        port = connection(ports, groups[path.name], "USB")
        name = read(path / "product")
        if not name:
            vendor = read(path / "idVendor")
            product = read(path / "idProduct")
            ids = f"{vendor}:{product}" if vendor and product else path.name
            name = (read(path / "manufacturer") + " " + ids).strip()
        device = {
            "id": path.name, "address": read(path / "devnum"),
            "name": name, "speed": rate,
            "hub": read(path / "bDeviceClass") == "09",
        }
        if upstream and upstream < rate:
            device["upstream"] = upstream
        port["devices"].append(device)
        owners[path.resolve()] = device
    return owners


def add_thunderbolt(ports, links):
    bus = SYS / "bus/thunderbolt/devices"
    hosts = {}
    for host in bus.glob("*-0/usb4_port*"):
        if read(host / "link") in ("usb4", "tbt"):
            hosts[host] = []
    for path in sorted(bus.glob("*-*")):
        # The low byte of the route identifies the host router's downstream port.
        match = re.fullmatch(r"(\d+)-([0-9a-f]+)", path.name)
        if not match or not int(match[2], 16) or not path.is_dir():
            continue
        port_number = int(match[2], 16) & 255
        host = bus / f"{match[1]}-0" / f"usb4_port{port_number}"
        hosts.setdefault(host, []).append(path)
    for host, devices in sorted(hosts.items()):
        domain = host.parent.name.split("-")[0]
        number_on_host = host.name.removeprefix("usb4_port")
        key = connector(host / "connector") or links.get(host.resolve()) or f"tb{domain}-{number_on_host}"
        port = connection(ports, key, "Thunderbolt / USB4")
        mode = read(host / "link")
        routers = port.setdefault("thunderbolt", [])
        if not devices:
            routers.append({"id": host.name, "link": mode})
        for path in devices:
            device = {
                "id": path.name, "link": mode,
                "name": (read(path / "vendor_name") + " " + read(path / "device_name")).strip(),
            }
            for direction in ("rx", "tx"):
                speed = number(path / (direction + "_speed"))
                lanes = number(path / (direction + "_lanes"))
                if speed > 0 and lanes > 0:
                    device[direction] = speed * lanes
            routers.append(device)


def add_displays(ports, links):
    for path in sorted((SYS / "class/drm").glob("card*-*")):
        output = path.name.split("-", 1)[1]
        if output.startswith(("eDP", "LVDS", "DSI", "Virtual", "Writeback")) or read(path / "status") != "connected":
            continue
        key = connector(path / "typec_connector") or links.get(path.resolve()) or path.name
        port = connection(ports, key, output)
        port.setdefault("displays", []).append(output)


def add_external_connectors(ports):
    # Embedded controllers may only expose a cable attach bit via extcon.
    supported = {"USB", "USB-HOST", "SDP", "DCP", "CDP", "ACA", "PD", "HDMI", "DP",
                 "DVI", "VGA", "MHL", "HEADPHONE", "MICROPHONE", "LINE-IN", "LINE-OUT"}
    for path in sorted((SYS / "class/extcon").glob("*")):
        lines = read(path / "state").splitlines()
        active = {line[:-2] for line in lines if line.endswith("=1")}
        if not any("=" in line for line in lines):
            active = {read(c / "name") for c in path.glob("cable.*") if read(c / "state") == "1"}
        modes = sorted(active & supported)
        if modes:
            key = connector(path / "device") or path.name
            port = connection(ports, key, "extcon")
            port["extcon"] = modes


def add_ethernet(ports):
    # Carrier and negotiated speed describe a link, never the cable category.
    virtual = {"virtio_net", "vmxnet3", "hv_netvsc", "xen_netfront", "thunderbolt-net"}
    tethering = {"rndis_host", "ipheth", "cdc_mbim", "qmi_wwan"}
    for path in sorted((SYS / "class/net").glob("*")):
        device = path / "device"
        if not device.is_dir() or read(path / "type") != "1":
            continue
        if (path / "wireless").exists() or (path / "phy80211").exists() or read(path / "carrier") != "1":
            continue
        if path.name.startswith(("wwan", "wl", "bnep", "rmnet", "thunderbolt")) or (device / "physfn").exists():
            continue
        driver = (device / "driver").resolve().name
        if driver in virtual or driver in tethering:
            continue
        if path.name.startswith("usb") and not (path / "phydev").exists():
            continue
        rate = number(path / "speed")
        port = connection(ports, "net-" + path.name, "Ethernet")
        port["interface"] = path.name
        if 0 < rate < 0xffffffff:
            port["speed"] = rate


def sd_bus(host):
    # The MMC core only publishes negotiated timing in ios on many kernels.
    info = read(SYS / "kernel/debug" / host / "ios")
    timing = re.search(r"timing spec:.*\((.+)\)", info)
    clock = re.search(r"actual clock:\s*(\d+)", info) or re.search(r"^clock:\s*(\d+)", info, re.M)
    width = re.search(r"bus width:.*\((\d+) bits\)", info)
    mode = timing[1].removeprefix("sd uhs ") if timing else ""
    rate = 0
    if clock and width and mode:
        rate = int(clock[1]) * int(width[1]) * (2 if "DDR" in mode else 1) / 8e6
    return {"mode": mode, "rate": rate}


def mounts():
    try:
        with MOUNTINFO.open(errors="replace") as stream:
            for line in stream:
                mount_id, _, dev, _, point, *_ = line.split(" ", 5)
                point = re.sub(r"\\([0-7]{3})", lambda m: chr(int(m[1], 8)), point)
                yield mount_id, dev, point
    except OSError:
        return


def add_storage(ports, owners):
    for card in sorted((SYS / "bus/mmc/devices").glob("mmc*:*")):
        if read(card / "type") != "SD":
            continue
        device = {"id": card.name, "name": read(card / "name") or card.name}
        owners[card.resolve()] = device
        ports[card.name] = {"id": card.name, "kind": "SD", "devices": [device],
                            "sd": sd_bus(card.name.split(":")[0])}
    if not owners:
        return

    blocks = {}
    for block in (SYS / "class/block").glob("*"):
        owner = next((owners[p] for p in block.resolve().parents if p in owners), None)
        if owner is not None:
            owner["storage"] = True
            blocks[read(block / "dev")] = owner
    if not blocks:
        return
    for mount_id, dev, point in mounts():
        if dev not in blocks:
            continue
        volume = {"name": Path(point).name}
        if point.startswith(("/media/", "/run/media/", "/mnt/")):
            volume["mount"] = mount_id
        blocks[dev].setdefault("volumes", []).append(volume)


def scan():
    paths = typec_paths()
    links = connector_links(paths)
    ports = {}
    owners = add_usb(ports, links)
    add_thunderbolt(ports, links)
    add_displays(ports, links)
    add_external_connectors(ports)
    add_typec(ports, paths)
    add_ethernet(ports)
    add_storage(ports, owners)
    return list(ports.values())


def eject(mount_id):
    target = next(((dev, point) for current, dev, point in mounts() if current == mount_id), None)
    if not target:
        raise SystemExit(1)
    device, point = target
    removable = {v["mount"] for p in scan() for d in p["devices"]
                 for v in d.get("volumes", []) if "mount" in v}
    if mount_id in removable:
        # gio resolves a path. Reject a replacement during the scan or a
        # second volume mounted over the selected one.
        matches = [(current, dev) for current, dev, path in mounts() if path == point]
        if matches == [(mount_id, device)]:
            os.execlp("gio", "gio", "mount", "--eject", "--", point)
    raise SystemExit(1)


def attachments(port):
    """Only new hardware opens a toast. Telemetry and mount changes update it in place."""
    keys = {(d["id"], d.get("address")) for d in port["devices"]}
    keys.update(("tb", d["id"]) for d in port.get("thunderbolt", []))
    keys.update(("display", output) for output in port.get("displays", []))
    return keys


def snapshot(previous, ports, reconnected):
    if previous is None:
        return {"ports": ports, "added": []}
    known = {p["id"]: p for p in previous}
    added = []
    for port in ports:
        key = port["id"]
        old = known.get(key)
        if not old or key in reconnected or attachments(port) - attachments(old):
            added.append(key)
        elif any(old.get(node, {}).get(field) and port.get(node, {}).get(field)
                 and old[node][field] != port[node][field]
                 for node in ("cable", "partner") for field in ("vid", "pid")):
            # Polling can miss the disconnect. A new ID must replace a known
            # one before it counts as a swap, since identities arrive late.
            added.append(key)
    if added or ports != previous:
        return {"ports": ports, "added": added}
    return None


def listen(protocol, stack):
    events = None
    try:
        events = socket.socket(socket.AF_NETLINK, socket.SOCK_DGRAM, protocol)
        events.bind((0, 1))
        return stack.enter_context(events)
    except OSError:
        if events:
            events.close()
        return None


def watch():
    # Subscribe before the first scan. Carrier changes arrive on RTMGRP_LINK.
    with ExitStack() as stack:
        events = listen(15, stack)  # NETLINK_KOBJECT_UEVENT
        network = listen(socket.NETLINK_ROUTE, stack)
        watch_loop(events, network)


def watch_loop(events, network):
    inputs = [sys.stdin] + [sock for sock in (events, network) if sock]
    previous = None
    live = False
    deadline = 0
    settling_until = 0
    removed = set()
    reconnected = set()
    while True:
        now = time.monotonic()
        if deadline is not None and now >= deadline:
            ports = scan()
            update = snapshot(previous, ports, reconnected)
            if update:
                print(json.dumps(update), flush=True)
            previous = ports
            removed.clear()
            reconnected.clear()
            # The popup requests a fresh scan on reveal. Once negotiation
            # settles, both netlink subscriptions can wake a hidden watcher.
            if live or not events or now < settling_until:
                deadline = time.monotonic() + 1
            elif not network:
                deadline = time.monotonic() + 10
            else:
                deadline = None

        timeout = None if deadline is None else max(0, deadline - time.monotonic())
        ready, _, _ = select.select(inputs, [], [], timeout)
        if sys.stdin in ready:
            status = os.read(sys.stdin.fileno(), 128)
            if not status:
                return
            live = status.strip().endswith(b"1")
            if live:
                deadline = 0
        for sock in ready:
            if sock is sys.stdin:
                continue
            try:
                data = sock.recv(16384)
            except OSError:
                deadline = 0
                continue
            if sock is events:
                if b"\0POWER_SUPPLY_TYPE=Battery\0" in data:
                    continue
                if not re.search(rb"\0SUBSYSTEM=(usb|typec|usb_power_delivery|power_supply|"
                                 rb"thunderbolt|drm|mmc|block|extcon)\0", data):
                    continue
                if data.startswith(b"add@"):
                    # PD profiles and mode changes can arrive after the add event
                    # without another uevent, even while the popup is hidden.
                    settling_until = time.monotonic() + 3
                # A swap can finish inside the debounce interval, even with
                # identical readings. Late identity/PD updates are not swaps.
                change = re.match(rb"(add|remove)@[^\0]*/(port\d+)-(partner|cable)\0", data)
                if change:
                    node = (change[2], change[3])
                    if change[1] == b"remove":
                        removed.add(node)
                    elif node in removed:
                        reconnected.add(change[2].decode())
            # One insertion can enumerate a hub, its interfaces and several drives.
            due = time.monotonic() + 0.25
            deadline = due if deadline is None else min(deadline, due)


if __name__ == "__main__":
    if "--watch" in sys.argv:
        watch()
    elif len(sys.argv) == 3 and sys.argv[1] == "--eject":
        eject(sys.argv[2])
    else:
        print(json.dumps(scan(), indent=2))
