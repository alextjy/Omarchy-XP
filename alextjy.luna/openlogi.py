"""Read and apply the selected device's settings through OpenLogi's JSON API."""
from collections import Counter
import json
import shutil
import subprocess
import sys


class DeviceError(Exception):
    pass


def api(command, device=None, *changes):
    args = ["openlogi", "api", command]
    if device is not None:
        args.extend(["--device", device])
    if changes:
        args.extend([*changes, "--save"])
    try:
        result = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=8)
    except FileNotFoundError:
        raise DeviceError("missing") from None
    except (OSError, subprocess.TimeoutExpired):
        raise DeviceError("failed") from None
    try:
        reply = json.loads(result.stdout)
    except ValueError:
        raise DeviceError("version") from None
    if not isinstance(reply, dict) or reply.get("schema_version") != 1:
        raise DeviceError("version")
    if reply.get("ok") is not True or result.returncode:
        error = reply.get("error")
        if not isinstance(error, dict):
            raise DeviceError("failed")
        if error.get("persistence") == "not_saved":
            raise DeviceError("unsaved")
        if error.get("persistence") == "saved":
            raise DeviceError("reload")
        raise DeviceError({
            "agent_unavailable": "stopped", "version_mismatch": "version",
            "handshake_failed": "version", "unsupported_feature": "unsupported",
            "device_offline": "offline", "device_not_found": "offline",
            "ambiguous_device": "ambiguous", "link_override": "override",
            "identity_unavailable": "identity", "inventory_not_ready": "scanning",
            "config_busy": "conflict", "config_conflict": "conflict",
        }.get(error.get("code"), "failed"))
    data = reply.get("data")
    if not isinstance(data, dict) or (device is not None and data.get("device") != device):
        raise DeviceError("failed")
    if changes and data.get("persistence") != "saved":
        raise DeviceError("unsaved")
    return data


def inventory():
    data = api("devices")
    if data.get("inventory") == "scanning":
        raise DeviceError("scanning")
    rows = data.get("devices")
    if data.get("inventory") != "ready" or not isinstance(rows, list):
        raise DeviceError("failed")
    if not all(isinstance(row, dict) and isinstance(row.get("id"), str | None) for row in rows):
        raise DeviceError("failed")
    # An offline pairing can still make an online route ambiguous.
    counts = Counter(row.get("id") for row in rows)
    devices = []
    for row in rows:
        route = row.get("id")
        problem = ""
        if row.get("online") is not True:
            problem = "offline"
        elif not route or counts[route] != 1:
            problem = "ambiguous"
        name = row.get("name") or ""
        capabilities = row.get("capabilities") or {}
        if not isinstance(name, str) or not isinstance(capabilities, dict):
            raise DeviceError("failed")
        devices.append({
            "id": route, "name": name, "kind": row.get("kind"),
            "battery": row.get("battery"), "problem": problem,
            "capabilities": capabilities,
        })
    return devices


def features(device):
    caps = device["capabilities"]
    kind = device["kind"]
    pointer = kind in ("mouse", "trackball", "unknown", None)
    keyboard = kind in ("keyboard", "numpad", "unknown", None)
    if caps.get("pointer", pointer):
        yield "dpi"
    # SmartShift has no inventory flag. Its read is the capability probe.
    if pointer or caps.get("pointer"):
        yield "smartshift"
    if caps.get("report_rate", pointer or keyboard):
        yield "report-rate"
    if caps.get("fn_lock", keyboard):
        yield "fn-lock"


def read_settings(device):
    values, choices = {}, {}
    warning = ""
    for feature in features(device):
        try:
            data = api(feature, device["id"])
        except DeviceError as error:
            if str(error) == "unsupported":
                continue
            if str(error) != "failed":
                raise
            warning = "readFailed"
            continue
        if feature == "smartshift":
            mode = data.get("mode")
            threshold = data.get("auto_disengage")
            if mode not in ("free", "ratchet") or type(threshold) is not int or not 1 <= threshold <= 255:
                raise DeviceError("failed")
            if mode == "ratchet":
                mode = "fixed" if threshold == 255 else "auto"
            values["wheel"] = mode
            # A permanently ratcheted wheel has no stored automatic threshold.
            values["threshold"] = 16 if threshold == 255 else threshold
        elif feature == "fn-lock":
            if not isinstance(data.get("fn_lock"), bool):
                raise DeviceError("failed")
            values["fn"] = data["fn_lock"]
        else:
            current = data.get("current")
            supported = data.get("supported")
            if not isinstance(supported, list) or not all(
                type(value) is int and 0 < value <= 65535 for value in supported
            ):
                raise DeviceError("failed")
            supported = sorted(set(supported))
            if len(supported) > 1 and type(current) is int and current in supported:
                choices[feature] = supported
                values[feature] = current
    return {"values": values, "choices": choices, "warning": warning}


def wheel_command(draft, before):
    mode = draft["wheel"]
    if mode == "fixed":
        return ("smartshift", "--mode", "ratchet", "--auto-disengage", "255")
    if mode == "free":
        # Preserve the current threshold unless it is below OpenLogi's save floor.
        if before["threshold"] < 8:
            return ("smartshift", "--mode", "free", "--auto-disengage", "8")
        return ("smartshift", "--mode", "free")
    threshold = draft["threshold"]
    if mode != "auto" or type(threshold) is not int or not 8 <= threshold <= 254:
        raise DeviceError("conflict")
    return ("smartshift", "--mode", "ratchet", "--auto-disengage", str(threshold))


def changes(settings, before, draft):
    """Check the entire edit against a fresh read before the first write."""
    values = settings["values"]
    expected = {key: value for key, value in draft.items() if value != before[key]}
    if draft.get("wheel") != "auto":
        expected.pop("threshold", None)
    commands = []
    for key in ("dpi", "report-rate", "fn"):
        if key not in expected:
            continue
        if values.get(key) != before[key]:
            raise DeviceError("conflict")
        if key == "fn":
            if not isinstance(draft[key], bool):
                raise DeviceError("conflict")
            commands.append(("fn-lock", "--set", "on" if draft[key] else "off"))
        else:
            if type(draft[key]) is not int or draft[key] not in settings["choices"][key]:
                raise DeviceError("conflict")
            commands.append((key, "--set", str(draft[key])))
    if "wheel" in expected or "threshold" in expected:
        if values.get("wheel") != before["wheel"] or values["threshold"] != before["threshold"]:
            raise DeviceError("conflict")
        commands.append(wheel_command(draft, before))
        expected["wheel"] = draft["wheel"]
        if draft["wheel"] == "auto":
            expected["threshold"] = draft["threshold"]
    return commands, expected


def panel(request):
    if request.get("start"):
        try:
            subprocess.run(["systemctl", "--user", "start", "openlogi-agent.service"],
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=10, check=True)
        except (OSError, subprocess.SubprocessError):
            raise DeviceError("startFailed") from None
        # Type=simple returns before the agent is listening. Let the panel poll.
        return {"warning": "scanning"}
    if request.get("desktop"):
        # The GUI would otherwise spawn an agent inside its private display.
        # Keep the service (including its overlay) in the desktop session.
        api("status")
        if not shutil.which("openlogi-desktop"):
            raise DeviceError("missingDesktop")
        if not shutil.which("Xvfb"):
            raise DeviceError("missingDisplay")
        return {"ready": True}
    devices = inventory()
    route = request.get("id")
    selected = next((i for i, row in enumerate(devices) if route and row["id"] == route), None)
    if selected is None:
        if "draft" in request:
            raise DeviceError("offline")
        selected = next((i for i, row in enumerate(devices) if not row["problem"]), 0)
    result = {"devices": devices, "selected": selected}
    if not devices or devices[selected]["problem"]:
        return result
    device = devices[selected]
    result.update(read_settings(device))
    if "draft" not in request:
        return result
    if device["name"] != request["name"] or device["kind"] != request["kind"]:
        result["warning"] = "conflict"
        return result
    try:
        commands, expected = changes(result, request["before"], request["draft"])
    except DeviceError as error:
        result["warning"] = str(error)
        return result
    if not commands:
        return result
    # OpenLogi commits one setting at a time. Re-read after a failure rather
    # than repeating writes that may already have reached the hardware.
    warning = ""
    for index, (feature, *args) in enumerate(commands):
        try:
            api(feature, route, *args)
        except DeviceError as error:
            result["partial"] = index > 0
            warning = str(error)
            break
    try:
        result.update(read_settings(device))
    except DeviceError as error:
        if str(error) in ("offline", "ambiguous"):
            device["problem"] = str(error)
        result.update(values={}, choices={}, warning=str(error))
    if warning:
        result["warning"] = warning
    elif not result["warning"]:
        if expected.items() <= result["values"].items():
            result["saved"] = True
        else:
            result["warning"] = "conflict"
            # A mode or threshold may be included only to verify the other.
            # Count only edits confirmed by the device.
            result["partial"] = any(
                value != request["before"][key] and result["values"].get(key) == value
                for key, value in expected.items()
            )
    return result


def main():
    try:
        result = panel(json.loads(sys.argv[1]))
    except DeviceError as error:
        result = {"warning": str(error)}
    except (ValueError, KeyError, TypeError, OSError, subprocess.SubprocessError):
        result = {"warning": "failed"}
    print(json.dumps(result))


if __name__ == "__main__":
    main()
