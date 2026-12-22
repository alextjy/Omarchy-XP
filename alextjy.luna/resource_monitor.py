"""Sample Linux counters for the Luna taskbars and viewer on one JSON stream."""
from functools import lru_cache
import json
import os
from pathlib import Path
import pwd
import re
import shlex
import shutil
import signal
import subprocess
import sys
import time

TICKS = os.sysconf("SC_CLK_TCK")
PAGE_SIZE = os.sysconf("SC_PAGE_SIZE")


def read(path, limit=-1):
    try:
        # Procfs and sysfs entries are short and read only once per sample.
        with open(path, "rb", buffering=0) as stream:
            return stream.read(limit).decode(errors="replace").strip()
    except OSError:
        return ""


def cpu_times(line):
    fields = line.split()
    # guest and guest_nice are already included in user and nice.
    if len(fields) < 9 or not all(field.isdigit() for field in fields[1:9]):
        return None
    ticks = list(map(int, fields[1:9]))
    return sum(ticks), ticks[3] + ticks[4], ticks[0] + ticks[1]


def cpu_usage(before, after):
    if not before or not after or after[0] <= before[0]:
        return None
    total = after[0] - before[0]
    # Idle (including iowait) and user ticks are disjoint parts of the total.
    parts = [new - old for old, new in zip(before[1:], after[1:])]
    if min(parts) < 0 or sum(parts) > total:
        return None
    return round(100 * (total - parts[0]) / total)


def memory(detailed=False):
    sizes = {}
    for line in read("/proc/meminfo").splitlines():
        key, _, value = line.partition(":")
        if key in ("MemTotal", "MemAvailable", "SwapTotal", "SwapFree", "Cached", "Buffers", "SReclaimable"):
            size = value.strip().split(" ")[0]
            if size.isdigit():
                sizes[key] = int(size) * 1024
    result = {}
    for key, total, free in (("memory", "MemTotal", "MemAvailable"), ("swap", "SwapTotal", "SwapFree")):
        if sizes.get(total) and free in sizes:
            used = max(0, sizes[total] - sizes[free])
            result[key] = round(100 * used / sizes[total])
            result[key + "Used"] = used
            result[key + "Total"] = sizes[total]
    if detailed:
        result["cache"] = sum(sizes.get(key, 0) for key in ("Cached", "Buffers", "SReclaimable"))
        # PSI "some" is the percentage of time a task stalled on memory.
        pressure = read("/proc/pressure/memory").partition("\n")[0]
        if pressure.startswith("some avg10="):
            result["pressure"] = float(pressure.split()[1].partition("=")[2])
    return result


def interfaces():
    result = {}
    for line in read("/proc/net/dev").splitlines():
        name, _, values = line.rpartition(":")
        name = name.strip()
        fields = values.split()
        if name and name != "lo" and len(fields) >= 9 and fields[0].isdigit() and fields[8].isdigit():
            result[name] = (int(fields[8]), int(fields[0]))
    return result


def default_interface(links):
    routes = []
    for line in read("/proc/net/route").splitlines():
        fields = line.split()
        if (len(fields) >= 8 and fields[0] in links and fields[1] == fields[7] == "00000000"
                and fields[6].isdigit() and int(fields[3], 16) & 1):
            routes.append((int(fields[6]), fields[0]))
    if not routes:
        for line in read("/proc/net/ipv6_route").splitlines():
            fields = line.split()
            if len(fields) == 10 and fields[9] in links and fields[1] == "00" and int(fields[8], 16) & 1:
                routes.append((int(fields[5], 16), fields[9]))
    if routes:
        return min(routes)[1]
    # LAN-only connections may have no default route.
    active = [name for name in links if read(Path("/sys/class/net") / name / "operstate") == "up"]
    return max(active or links, key=lambda name: sum(links[name]), default="")


def disks():
    result = {}
    for line in read("/proc/diskstats").splitlines():
        fields = line.split()
        if len(fields) < 13:
            continue
        name = fields[2]
        # Whole hardware devices only. Partitions, LVM and dm-crypt would
        # count requests already seen at their backing device a second time.
        if (Path("/sys/block") / name / "device").exists():
            result[name] = (int(fields[5]) * 512, int(fields[9]) * 512, int(fields[12]))
    return result


def counter_rates(before, after, seconds):
    if not before or seconds <= 0 or any(new < old for new, old in zip(after, before)):
        return None
    return [(new - old) / seconds for new, old in zip(after, before)]


def disk_usage(before, after, seconds, drives=None):
    valid = []
    for name, counters in after.items():
        rate = counter_rates(before.get(name), counters, seconds)
        if rate:
            valid.append(rate)
        if drives is not None:
            device = Path("/sys/block") / name
            size = read(device / "size")
            drive = dict(name=name, model=read(device / "device/model"), readBytes=counters[0], writeBytes=counters[1],
                         capacity=int(size) * 512 if size.isdigit() else None)
            if rate:
                drive.update(read=round(rate[0]), write=round(rate[1]), disk=min(100, round(rate[2] / 10)))
            drives.append(drive)
    if not valid:
        return {}
    return {
        "read": round(sum(rate[0] for rate in valid)),
        "write": round(sum(rate[1] for rate in valid)),
        "disk": min(100, round(max(rate[2] for rate in valid) / 10)),
    }


def volumes():
    # Only query local block-backed mounts. Avoid probing network shares or
    # reporting each bind mount and Btrfs subvolume as a separate disk.
    seen = set()
    for line in read("/proc/self/mounts").split("\n"):
        fields = line.split(" ", 2)
        if len(fields) < 3 or not fields[0].startswith("/dev/") or fields[0] in seen:
            continue
        path = re.sub(r"\\([0-7]{3})", lambda m: chr(int(m[1], 8)), fields[1])
        try:
            usage = shutil.disk_usage(path)
        except OSError:
            continue
        seen.add(fields[0])
        if usage.total:
            yield dict(path=path, device=fields[0], total=usage.total, free=usage.free)


def highest(paths, scale=1):
    numbers = [int(value) for path in paths if (value := read(path)).isdigit()]
    return round(max(numbers) / scale) if numbers else None


def cpu_sensors():
    for sensor in Path("/sys/class/hwmon").glob("hwmon*"):
        driver = read(sensor / "name")
        if driver in ("coretemp", "k10temp", "zenpower", "cpu_thermal"):
            channel = "temp2_input" if read(sensor / "temp2_label") == "Tdie" else "temp1_input"
            yield sensor / channel


def graphics_descriptors():
    # A client can have several descriptors, even in different processes.
    for process in os.scandir("/proc"):
        if not process.name.isdigit():
            continue
        try:
            if process.stat().st_uid != os.getuid():
                continue
            with os.scandir(process.path + "/fd") as files:
                for entry in files:
                    try:
                        if os.readlink(entry.path).startswith("/dev/dri/"):
                            yield process.path + "/fdinfo/" + entry.name
                    except OSError:
                        continue
        except OSError:
            continue


def engine_counters(fields, now):
    # Xe tracks GPU cycles, while i915 exports engine time in nanoseconds.
    driver = fields.get("drm-driver")
    if driver not in ("xe", "i915"):
        return
    prefix = "drm-cycles-" if driver == "xe" else "drm-engine-"
    for key, value in fields.items():
        if not key.startswith(prefix) or key.startswith("drm-engine-capacity-"):
            continue
        engine = key[len(prefix):]
        try:
            ticks = int(value.removesuffix(" ns"))
            total = int(fields["drm-total-cycles-" + engine]) if driver == "xe" else round(now * 1e9)
            capacity = int(fields.get("drm-engine-capacity-" + engine, "1"))
        except (KeyError, ValueError):
            continue
        if ticks >= 0 and total >= 0 and capacity > 0:
            yield engine, ticks, total, capacity


class IntelActivity:
    """Estimate the busiest engine from visible DRM clients on Xe and i915."""

    def __init__(self):
        self.paths = []
        self.refresh = 0
        self.previous = {}

    def sample(self, now):
        if now >= self.refresh:
            self.paths = list(graphics_descriptors())
            self.refresh = now + 10
        current = {}
        engines = {}
        clients = set()
        paths = []
        for path in self.paths:
            # A duplicate fd may be reused while the original remains open.
            # Read its current identity before deduplicating engine counters.
            fields = {}
            for line in read(path).splitlines():
                if line.startswith("drm-"):
                    key, _, value = line.partition(":")
                    fields[key] = value.strip()
            device = fields.get("drm-pdev")
            client = fields.get("drm-client-id")
            if not device or not client:
                continue
            paths.append(path)
            if (device, client) in clients:
                continue
            clients.add((device, client))
            for engine, busy, clock, capacity in engine_counters(fields, now):
                identity = device, client, engine
                current[identity] = busy, clock
                last_busy, last_clock = self.previous.get(identity, (busy, clock))
                if clock <= last_clock or busy < last_busy:
                    continue
                usage = (busy - last_busy) / ((clock - last_clock) * capacity)
                loads = engines.setdefault(device, {})
                loads[engine] = loads.get(engine, 0) + usage
        self.previous = current
        self.paths = paths
        return {device: min(100, round(100 * max(loads.values()))) for device, loads in engines.items()}


def nvidia_readings(device):
    command = ["nvidia-smi", "--id=" + device, "--format=csv,noheader,nounits",
               "--query-gpu=utilization.gpu,temperature.gpu,clocks.current.graphics,memory.used,memory.total"]
    try:
        values = subprocess.check_output(command, text=True, stderr=subprocess.DEVNULL, timeout=0.8).strip().split(",")
    except (OSError, subprocess.SubprocessError, UnicodeError):
        return {}
    keys = ["gpu", "gpuTemperature", "frequency", "vram", "vramTotal"]
    if len(values) != len(keys):
        return {}
    return {key: int(value) * (2 ** 20 if key.startswith("vram") else 1)
            for key, value in zip(keys, values) if value.strip().isdigit()}


def graphics(intel, now):
    activity = None
    for card in sorted(Path("/sys/class/drm").glob("card[0-9]*")):
        if not card.name[4:].isdigit():
            continue
        device = card / "device"
        driver = (device / "driver").resolve().name
        clocks = [card / "gt_cur_freq_mhz", *device.glob("tile*/gt*/freq*/cur_freq")]
        info = dict(name=card.name, driver=driver if driver != "driver" else "",
                    gpu=highest([device / "gpu_busy_percent"]),
                    gpuTemperature=highest(device.glob("hwmon/hwmon*/temp1_input"), 1000),
                    vram=highest([device / "mem_info_vram_used"]),
                    vramTotal=highest([device / "mem_info_vram_total"]), frequency=highest(clocks))
        if driver in ("xe", "i915") and info["gpu"] is None:
            if activity is None:
                activity = intel.sample(now)
            info["gpu"] = activity.get(device.resolve().name)
        elif driver == "nvidia" and read(device / "power/runtime_status") != "suspended":
            info.update(nvidia_readings(device.resolve().name))
        yield info


def battery_magnitude(path):
    # Some drivers sign the current or power. The status supplies the direction.
    value = read(path).removeprefix("-")
    return int(value) if value.isdecimal() else None


def batteries():
    for device in sorted(Path("/sys/class/power_supply").glob("*")):
        if read(device / "type") != "Battery" or read(device / "scope") == "Device":
            continue
        power = battery_magnitude(device / "power_now")
        if power is None:
            current = battery_magnitude(device / "current_now")
            voltage = highest([device / "voltage_now"])
            if current is not None and voltage:
                power = current * voltage / 1e6
        health = None
        for unit in ("energy", "charge"):
            full = highest([device / (unit + "_full")])
            design = highest([device / (unit + "_full_design")])
            if full and design:
                health = round(100 * full / design)
                break
        yield dict(name=device.name, capacity=highest([device / "capacity"]),
                   status=read(device / "status"), cycles=highest([device / "cycle_count"]),
                   health=health, watts=round(power / 1e6, 1) if power is not None else None)


@lru_cache(maxsize=256)
def username(uid):
    try:
        return pwd.getpwuid(uid).pw_name
    except KeyError:
        return str(uid)


def process_stat(line):
    # comm is parenthesized and can contain spaces, newlines and ")".
    prefix, _, rest = line.rpartition(")")
    fields = rest.split()
    if len(fields) < 22:
        return None
    return dict(name=prefix.partition("(")[2].replace("\n", " "), state=fields[0],
                parent=int(fields[1]), ticks=int(fields[11]) + int(fields[12]),
                threads=int(fields[17]), start=int(fields[19]), virtual=int(fields[20]),
                memory=int(fields[21]) * PAGE_SIZE)


def can_signal(pid, uid):
    return uid == os.getuid() and pid > 1 and pid not in (os.getpid(), os.getppid())


def process_request(action, pid, start):
    """Read the selected command on demand or signal a confirmed process identity."""
    directory = Path("/proc") / str(pid)
    try:
        # Pin the target before checking stat. A reused PID can't redirect the
        # subsequent signal to the new occupant, even if it exits mid-request.
        handle = os.pidfd_open(pid)
        try:
            if directory.stat().st_uid != os.getuid():
                return {"error": "denied"}
            entry = process_stat(read(directory / "stat"))
            if not entry or entry["start"] != start:
                return {"error": "exited"}
            if action == "command":
                with (directory / "cmdline").open("rb") as stream:
                    raw = stream.read(8193)
                # Recheck after the separate procfs read as well.
                current = process_stat(read(directory / "stat"))
                if not current or current["start"] != start:
                    return {"error": "exited"}
                argv = raw[:8192].decode(errors="replace").removesuffix("\0").split("\0")
                return {"command": shlex.join(argv) if raw else "", "truncated": len(raw) > 8192}
            signals = {"quit": signal.SIGTERM, "forceQuit": signal.SIGKILL}
            if action not in signals or not can_signal(pid, directory.stat().st_uid):
                return {"error": "denied"}
            signal.pidfd_send_signal(handle, signals[action])
            return {}
        finally:
            os.close(handle)
    except (FileNotFoundError, ProcessLookupError):
        return {"error": "exited"}
    except PermissionError:
        return {"error": "denied"}
    except OSError:
        return {"error": "requestFailed"}


def process_io(path):
    values = {}
    for line in read(path, 4096).splitlines():
        key, _, value = line.partition(": ")
        if key in ("read_bytes", "write_bytes") and value.isdigit():
            values[key] = int(value)
    if len(values) == 2:
        return values["read_bytes"], values["write_bytes"]
    return None


def processes(previous, total_ticks, elapsed):
    rows, current = [], {}
    user = os.getuid()
    for directory in os.scandir("/proc"):
        if not directory.name.isdigit():
            continue
        if previous is not None:
            try:
                uid = directory.stat().st_uid
            except OSError:
                continue
        # Both stat and io fit in one page. A bounded read avoids a second
        # syscall for EOF on every accessible procfs file.
        entry = process_stat(read(directory.path + "/stat", 4096))
        if not entry:
            continue
        pid = int(directory.name)
        key = (pid, entry["start"])
        ticks = entry.pop("ticks")
        io = process_io(directory.path + "/io")
        current[key] = ticks, io
        if previous is None:
            continue
        entry.update(pid=pid, user=username(uid), mine=uid == user, canSignal=can_signal(pid, uid),
                     seconds=round(ticks / TICKS, 1))
        if io:
            entry.update(readBytes=io[0], writeBytes=io[1])
        if key in previous:
            old_ticks, old_io = previous[key]
            # Like the CPU gauge, a process using the entire machine is 100%.
            if total_ticks > 0 and ticks >= old_ticks:
                entry["cpu"] = min(100, round(100 * (ticks - old_ticks) / total_ticks, 1))
            rates = counter_rates(old_io, io, elapsed) if io else None
            if rates:
                entry.update(read=round(rates[0]), write=round(rates[1]))
        rows.append(entry)
    return rows, current


class Sampler:
    def __init__(self):
        self.cpu = None
        self.links = {}
        self.devices = {}
        self.timestamp = time.monotonic()
        self.sensors = list(cpu_sensors())
        self.intel = IntelActivity()
        self.cores = {}
        self.process_times = {}
        self.processor = None

    def sample(self, gpu=False, detailed=False):
        now = time.monotonic()
        elapsed = now - self.timestamp
        first, _, remaining = read("/proc/stat").partition("\n")
        cpu = cpu_times(first)
        links = interfaces()
        devices = disks()
        result = memory(detailed)
        result.update(time=round(now * 1000), cpu=cpu_usage(self.cpu, cpu), temperature=highest(self.sensors, 1000),
                      adapter=default_interface(links), links={}, btop=bool(shutil.which("btop")))
        for name, counts in links.items():
            rates = counter_rates(self.links.get(name), counts, elapsed)
            link = {"sent": counts[0], "received": counts[1]}
            if rates:
                link.update(upload=round(rates[0]), download=round(rates[1]))
            result["links"][name] = link
        drives = [] if detailed else None
        result.update(disk_usage(self.devices, devices, elapsed, drives))
        # Some discrete GPUs wake on a sensor read. Only query them on request.
        if detailed or gpu:
            cards = list(graphics(self.intel, now))
            if self.intel.refresh and not any(card["driver"] in ("i915", "xe") for card in cards):
                # A reattached device may reuse both PCI address and client ID.
                self.intel = IntelActivity()
            for key in ("gpu", "gpuTemperature", "frequency"):
                result[key] = max((card[key] for card in cards if card[key] is not None), default=None)
        elif self.intel.refresh:
            self.intel = IntelActivity()
        if detailed:
            if self.processor is None:
                self.processor = next((line.partition(":")[2].strip() for line in read("/proc/cpuinfo").splitlines()
                                       if line.startswith("model name")), "")
            cores = {}
            for line in remaining.splitlines():
                if not line.startswith("cpu"):
                    break
                cores[line.split()[0]] = cpu_times(line)
            total = cpu[0] - self.cpu[0] if result["cpu"] is not None else 0
            if total > 0:
                result["user"] = round(100 * (cpu[2] - self.cpu[2]) / total)
                result["system"] = max(0, result["cpu"] - result["user"])
            rows, self.process_times = processes(self.process_times, total, elapsed)
            power = list(batteries())
            result["details"] = dict(processes=rows, processor=self.processor, drives=drives, volumes=list(volumes()),
                                     cores={name: cpu_usage(self.cores.get(name), counts)
                                            for name, counts in cores.items()},
                                     cards=cards, batteries=power, uptime=int(time.clock_gettime(time.CLOCK_BOOTTIME)),
                                     ticksPerSecond=TICKS, load=os.getloadavg())
            self.cores = cores
            result["battery"] = power[0]["capacity"] if power else None
        else:
            self.cores.clear()
            self.process_times.clear()
        self.timestamp, self.cpu, self.links, self.devices = now, cpu, links, devices
        return result


def snapshot(mode, interval):
    # Keep the baseline in this process. Sending a large first table to a
    # sleeping client can fill the pipe and distort the sampling interval.
    if mode == "processes":
        start = time.monotonic()
        before = cpu_times(read("/proc/stat").partition("\n")[0])
        _, previous = processes(None, 0, 0)
    else:
        sampler = Sampler()
        sampler.sample(gpu=mode == "gpu", detailed=mode == "viewer")
        start = sampler.timestamp

    time.sleep(max(0, start + interval / 1000 - time.monotonic()))
    if mode == "processes":
        elapsed = time.monotonic() - start
        after = cpu_times(read("/proc/stat").partition("\n")[0])
        total = after[0] - before[0] if cpu_usage(before, after) is not None else 0
        return processes(previous, total, elapsed)[0]
    return sampler.sample(gpu=mode == "gpu", detailed=mode == "viewer")


def stream_samples(sampler, requests):
    previous_time = None
    previous = {}
    for request in requests:
        mode, _, base = request.strip().partition(" ")
        reading = sampler.sample(gpu=mode == "gpu", detailed=mode == "viewer")
        if mode == "viewer":
            rows = reading["details"]["processes"]
            # Only the receiver holding this exact table can use row indices.
            # Full equality includes process start time, ownership and permissions.
            if base == previous_time:
                encoded = []
                for row in rows:
                    index, old = previous.get(row["pid"], (None, None))
                    encoded.append(index if old == row else row)
                reading["details"]["processes"] = encoded
            previous = {row["pid"]: (index, row) for index, row in enumerate(rows)}
            previous_time = str(reading["time"])
        else:
            previous.clear()
            previous_time = None
        yield reading


if __name__ == "__main__":
    if len(sys.argv) == 4 and sys.argv[1] == "--snapshot":
        print(json.dumps(snapshot(sys.argv[2], int(sys.argv[3])), separators=(",", ":")))
        sys.exit()
    if len(sys.argv) == 4:
        print(json.dumps(process_request(sys.argv[1], int(sys.argv[2]), int(sys.argv[3]))))
        sys.exit()
    for reading in stream_samples(Sampler(), sys.stdin):
        print(json.dumps(reading, separators=(",", ":")), flush=True)
