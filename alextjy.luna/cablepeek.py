"""Read Linux cable, port and peripheral information for the Luna taskbar."""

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


def read(path):
    # Attributes can disappear between any two reads during unplug.
    try:
        with path.open(encoding="utf-8", errors="replace") as stream:
            return stream.read(4096).strip()
    except OSError:
        return ""


def number(path):
    match = re.fullmatch(r"(-?\d+(?:\.\d+)?)\s*(?:m[AVW]|Gb/s)?", read(path))
    return float(match[1]) if match else 0


def selected(path):
    value = read(path)
    match = re.search(r"\[([^]]+)]", value)
    return match[1] if match else value


def identity(path):
    try:
        return int(read(path), 16)
    except ValueError:
        return 0


def marker(cable):
    """Decode Discover Identity on the cable (SOP'), never the partner's VDO."""
    header = identity(cable / "identity/id_header")
    vdo = identity(cable / "identity/product_type_vdo1")
    kind = {3: "passive", 4: "active"}.get((header >> 27) & 7, read(cable / "type"))
    result = {"plug": read(cable / "plug_type")}
    if header & 0xffff:
        result["vid"] = f"{header & 0xffff:04X}"
    if kind not in ("passive", "active"):
        return result
    result["kind"] = kind
    if not vdo:
        return result

    # PD 2.0 uses bits 10:9 for directionality, not the VBUS voltage rating.
    pd2 = read(cable / "usb_power_delivery_revision").startswith("2.")
    result["speed"] = {0: 480, 1: 5000, 2: 10000, 3: 40000, 4: 80000}.get(vdo & 7)
    if result["speed"] == 10000 and not pd2:
        # Active cables can explicitly exclude USB4 in their second VDO.
        vdo2 = identity(cable / "identity/product_type_vdo2")
        result["usb4"] = kind == "passive" or (vdo2 != 0 and (vdo2 & (1 << 8)) == 0)
    latency = (vdo >> 13) & 15
    if kind == "passive" and 1 <= latency <= 8:
        result["metres"] = latency
    result["volts"] = 20 if pd2 else 20 + 10 * ((vdo >> 9) & 3)
    amps = {1: 3, 2: 5}.get((vdo >> 5) & 3)
    if amps:
        # A 50 V cable rating allows a 48 V EPR contract.
        result["amps"] = amps
        result["watts"] = 240 if amps == 5 and result["volts"] == 50 else amps * 20
    return result


def source_max(source):
    # Each PDO has its own voltage/current pair. Independent maxima can
    # belong to different profiles, so never multiply them across PDOs.
    best = 0
    for pdo in (source / "usb_power_delivery/source-capabilities").glob("*:*"):
        mv = number(pdo / "voltage") or number(pdo / "maximum_voltage")
        best = max(best, number(pdo / "maximum_power") / 1000,
                   mv * number(pdo / "maximum_current") / 1e6,
                   15 * number(pdo / "maximum_current_9V_to_15V") / 1000,
                   20 * number(pdo / "maximum_current_15V_to_20V") / 1000)
    return best


def supply_ports(ports):
    """Associate power supplies by sysfs links or the controller's UCSI connector number."""
    controllers = {}
    for port in ports:
        controller = (port / "device").resolve()
        controllers.setdefault(controller, []).append(port.name)
    matched = {}
    other = []
    for supply in sorted((SYS / "class/power_supply").glob("*")):
        kind = read(supply / "type")
        if not (kind.startswith("USB") or kind == "Mains") or not number(supply / "online"):
            continue
        controller = (supply / "device").resolve()
        candidates = controllers.get(controller, [])
        name = controller.name if re.fullmatch(r"port\d+", controller.name) else None
        if supply.name.startswith("ucsi-source-psy-"):
            # UCSI connectors start at 1 on each controller, Type-C ports at 0 globally.
            prefix = "ucsi-source-psy-" + controller.name
            index = supply.name.removeprefix(prefix)
            if index.isdigit() and 1 <= int(index) <= len(candidates):
                name = candidates[int(index) - 1]
        elif len(candidates) == 1:
            name = candidates[0]
        if name:
            matched[name] = supply
        else:
            other.append((kind, supply))
    return matched, other


def power(supply, output):
    # UCSI and TCPM describe the input contract. Neither measures port output.
    tcpm = supply.name.startswith("tcpm-source-psy-")
    contract = tcpm or supply.name.startswith("ucsi-source-psy-")
    if contract and output:
        return {}
    volts = abs(number(supply / "voltage_now")) / 1e6
    amps = abs(number(supply / "current_now")) / 1e6
    watts = abs(number(supply / "power_now")) / 1e6 or volts * amps
    return {
        "name": read(supply / "model_name"),
        "protocol": selected(supply / "usb_type"),
        "contract": contract,
        "volts": volts, "amps": amps, "watts": watts,
        "maxVolts": number(supply / "voltage_max") / 1e6,
        "maxAmps": number(supply / "current_max") / 1e6,
        "maxWatts": number(supply / ("input_power_limit" if tcpm else "power_max")) / 1e6,
    }


def typec_ports():
    paths = [p for p in (SYS / "class/typec").glob("port*") if re.fullmatch(r"port\d+", p.name)]
    paths.sort(key=lambda p: int(p.name[4:]))
    supplies, other = supply_ports(paths)
    ports = {}
    for path in paths:
        name = path.name
        partner = path.with_name(name + "-partner")
        cable = path.with_name(name + "-cable")
        supply = supplies.get(name)
        if not supply and not partner.is_dir() and not cable.is_dir():
            continue
        role = selected(path / "power_role")
        panel = read(path / "physical_location/panel")
        if panel in ("", "unknown"):
            panel = read(path / "physical_location/horizontal_position")
        port = {
            "id": name, "kind": "USB-C", "side": panel, "role": role,
            "data": selected(path / "data_role"), "mode": selected(partner / "usb_mode"),
            "operation": read(path / "power_operation_mode"),
            "revision": read(partner / "usb_power_delivery_revision") or read(partner / "usb_power_delivery/revision"),
            "cable": marker(cable), "devices": [],
            "power": power(supply, role == "source") if supply else {},
        }
        ports[name] = port

    # A generic AC adapter often mirrors the active USB supply.
    sinks = [p for p in ports.values() if p["role"] == "sink"]
    if any(p["power"] for p in sinks) or any(kind.startswith("USB") for kind, _ in other):
        other = [(kind, supply) for kind, supply in other if kind != "Mains"]
    for kind, supply in other:
        info = power(supply, False)
        if len(sinks) == 1 and len(other) == 1 and not sinks[0]["power"]:
            sinks[0]["power"] = info
            continue
        label = "MagSafe" if "magsafe" in (supply.name + info.get("name", "")).lower() else kind
        ports[supply.name] = {"id": supply.name, "kind": label, "role": "sink",
                              "power": info, "devices": []}

    # The local port offers power when sourcing, the partner when charging.
    for path in paths:
        port = ports.get(path.name)
        if not port or port["role"] not in ("sink", "source"):
            continue
        source = path if port["role"] == "source" else path.with_name(path.name + "-partner")
        maximum = source_max(source)
        if maximum:
            port["power"]["maxWatts"] = maximum
    return ports


def connector(path):
    target = path.resolve().name.removesuffix("-partner")
    return target if re.fullmatch(r"port\d+", target) else ""


def add_usb(ports):
    devices = SYS / "bus/usb/devices"
    speeds = {}
    owners = {}
    paths = [p for p in devices.glob("*-*") if re.fullmatch(r"\d+-\d+(?:\.\d+)*", p.name)]
    for path in sorted(paths, key=lambda p: list(map(int, re.split(r"[-.]", p.name)))):
        # Even a built-in hub can limit the speed of an external device.
        rate = number(path / "speed")
        upstream = speeds.get(path.name.rpartition(".")[0])
        if rate and upstream:
            rate = min(rate, upstream)
        speeds[path.name] = rate or upstream

        root = devices / path.name.split(".")[0]
        name = connector(root / "typec") or connector(root / "port/connector")
        if not name and (read(path / "removable") == "fixed" or read(path / "port/connect_type") == "hardwired"):
            continue
        key = name or root.name
        port = ports.setdefault(key, {"id": key, "kind": "USB-C" if name else "USB", "devices": []})
        device = {
            "id": path.name, "address": read(path / "devnum"),
            "name": read(path / "product") or path.name, "speed": rate,
            "hub": read(path / "bDeviceClass") == "09",
        }
        port["devices"].append(device)
        owners[path.resolve()] = device
    return owners


def add_thunderbolt(ports):
    bus = SYS / "bus/thunderbolt/devices"
    for path in sorted(bus.glob("*-*")):
        # The low byte of the route identifies the host router's downstream port.
        match = re.fullmatch(r"(\d+)-([0-9a-f]+)", path.name)
        if not match or not int(match[2], 16):
            continue
        port_number = int(match[2], 16) & 255
        host = bus / f"{match[1]}-0" / f"usb4_port{port_number}"
        key = connector(host / "connector") or f"tb{match[1]}-{port_number}"
        port = ports.setdefault(key, {"id": key, "kind": "Thunderbolt / USB4", "devices": []})
        device = {
            "id": path.name, "link": read(host / "link"),
            "name": (read(path / "vendor_name") + " " + read(path / "device_name")).strip(),
        }
        for direction in ("rx", "tx"):
            speed = number(path / (direction + "_speed"))
            lanes = number(path / (direction + "_lanes"))
            device[direction] = speed * lanes
        port.setdefault("thunderbolt", []).append(device)


def add_displays(ports):
    for path in sorted((SYS / "class/drm").glob("card*-*")):
        output = path.name.split("-", 1)[1]
        if output.startswith(("eDP", "LVDS", "DSI", "Virtual", "Writeback")) or read(path / "status") != "connected":
            continue
        key = connector(path / "typec_connector") or path.name
        port = ports.setdefault(key, {"id": key, "kind": output, "devices": []})
        port.setdefault("displays", []).append(output)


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
                mount_id, _, dev, _, point, *_ = line.split()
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
    ports = typec_ports()
    owners = add_usb(ports)
    add_thunderbolt(ports)
    add_displays(ports)
    add_storage(ports, owners)
    return list(ports.values())


def eject(mount_id):
    # Revalidate the selected mount after a possible disconnect or device-name reuse.
    removable = {v["mount"] for p in scan() for d in p["devices"]
                 for v in d.get("volumes", []) if "mount" in v}
    if mount_id in removable:
        for current, _, point in mounts():
            if current == mount_id:
                os.execlp("gio", "gio", "mount", "--eject", "--", point)
    raise SystemExit(1)


def attachments(port):
    """Only new hardware opens a toast. Telemetry and mount changes update it in place."""
    keys = {(d["id"], d.get("address")) for d in port["devices"]}
    keys.update(("tb", d["id"]) for d in port.get("thunderbolt", []))
    keys.update(("display", output) for output in port.get("displays", []))
    return keys


def watch():
    # Listen before taking the baseline. If kernel notifications are unavailable,
    # the periodic scan still handles hotplug and delayed PD negotiation.
    events = None
    try:
        events = socket.socket(socket.AF_NETLINK, socket.SOCK_DGRAM, 15)  # NETLINK_KOBJECT_UEVENT
        events.bind((0, 1))
    except OSError:
        if events:
            events.close()
        events = None

    previous = None
    live = False
    deadline = 0
    while True:
        now = time.monotonic()
        if now >= deadline:
            ports = scan()
            if ports != previous:
                known = {p["id"]: attachments(p) for p in previous or []}
                added = [p["id"] for p in ports if p["id"] not in known or attachments(p) - known[p["id"]]]
                print(json.dumps({"ports": ports, "added": added if previous is not None else []}), flush=True)
                previous = ports
            deadline = now + (1 if live or not events else 10)

        ready, _, _ = select.select([sys.stdin, events] if events else [sys.stdin], [], [],
                                    max(0, deadline - time.monotonic()))
        if sys.stdin in ready:
            status = os.read(sys.stdin.fileno(), 128)
            if not status:
                return
            live = status.endswith(b"1")
            if live:
                deadline = 0
        if events in ready:
            try:
                data = events.recv(16384)
            except OSError:
                deadline = 0
                continue
            if re.search(rb"\0SUBSYSTEM=(usb|typec|usb_power_delivery|power_supply|thunderbolt|drm|mmc|block)\0", data):
                # One insertion can enumerate a hub, its interfaces and several drives.
                deadline = min(deadline, time.monotonic() + 0.25)


if __name__ == "__main__":
    if "--watch" in sys.argv:
        watch()
    elif len(sys.argv) == 3 and sys.argv[1] == "--eject":
        eject(sys.argv[2])
    else:
        print(json.dumps(scan(), indent=2))
