"""Regression checks for the Linux counters used by the taskbar."""
from pathlib import Path
import sys
from types import SimpleNamespace
import unittest
from unittest.mock import mock_open, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import resource_monitor as monitor


class ResourceTests(unittest.TestCase):
    def test_viewer_reuses_only_identical_rows_from_the_acknowledged_sample(self):
        first = {"pid": 1, "start": 10, "cpu": 0}
        second = {"pid": 2, "start": 12, "cpu": 10}
        changed = [second, dict(first, start=20)]
        sampler = SimpleNamespace(sample=lambda **options: next(samples))
        samples = iter({"time": n, "details": {"processes": rows}} for n, rows in enumerate(
            [[first, second], changed, changed, changed], 1))
        requests = ["viewer", "viewer 1", "viewer 1", "viewer"]
        tables = [item["details"]["processes"] for item in monitor.stream_samples(sampler, requests)]
        self.assertEqual(tables, [[first, second], [1, changed[1]], changed, changed])

    def test_process_query_samples_counters_without_probing_hardware(self):
        before = "cpu 20 0 10 70 0 0 0 0"
        after = "cpu 40 0 20 140 0 0 0 0"
        baseline = {(12, 500): (10, None)}
        rows = [{"pid": 12, "start": 500, "cpu": 5}]
        with (patch.object(monitor, "read", side_effect=[before, after]) as read,
              patch.object(monitor, "processes", side_effect=[([], baseline), (rows, {})]) as processes,
              patch.object(monitor, "graphics") as graphics,
              patch.object(monitor.time, "monotonic", side_effect=[1, 1.125, 1.5]),
              patch.object(monitor.time, "sleep") as sleep):
            self.assertEqual(monitor.snapshot("processes", 500), rows)
        self.assertEqual([call.args[0] for call in read.call_args_list], ["/proc/stat", "/proc/stat"])
        self.assertEqual(processes.call_args.args, (baseline, 100, 0.5))
        sleep.assert_called_once_with(0.375)
        graphics.assert_not_called()

    def test_cpu_guest_and_io_wait(self):
        self.assertEqual(monitor.cpu_times("cpu 30 5 10 40 5 5 3 2 15 5"), (100, 45, 35))
        self.assertEqual(monitor.cpu_usage((100, 45), (200, 65)), 80)
        self.assertIsNone(monitor.cpu_usage(None, (100, 45)))
        self.assertIsNone(monitor.cpu_usage((100, 45), (100, 45)))

    def test_cpu_counter_rollback_resets_the_baseline_for_the_viewer(self):
        stat = "cpu 20 0 10 65 5 0 0 0"
        with (patch.object(monitor, "cpu_sensors", return_value=[]),
              patch.object(monitor, "read", side_effect=lambda path: stat if path == "/proc/stat" else ""),
              patch.object(monitor, "processes", return_value=([], {})) as processes,
              patch.object(monitor, "batteries", return_value=[]),
              patch.object(monitor, "graphics", return_value=[])):
            sampler = monitor.Sampler()
            sampler.sample(detailed=True)
            # The total still increases, even though iowait went backwards.
            stat = "cpu 24 0 10 65 4 0 0 0"
            reset = sampler.sample(detailed=True)
            self.assertIsNone(reset["cpu"])
            self.assertNotIn("user", reset)
            self.assertNotIn("system", reset)
            self.assertEqual(processes.call_args.args[1], 0)
            stat = "cpu 26 0 14 69 4 0 0 0"
            sample = sampler.sample(detailed=True)
            self.assertEqual((sample["cpu"], sample["user"], sample["system"]), (60, 20, 40))

    def test_memory_uses_available_and_handles_no_swap(self):
        meminfo = "MemTotal:  100 kB\nMemFree: 5 kB\nMemAvailable:  30 kB\nSwapTotal: 0 kB\nSwapFree: 0 kB"
        with patch.object(monitor, "read", return_value=meminfo):
            self.assertEqual(monitor.memory(), {"memory": 70, "memoryUsed": 71680, "memoryTotal": 102400})

    def test_battery_power_accepts_signed_discharge_readings(self):
        values = {"type": "Battery", "status": "Discharging", "voltage_now": "12000000"}
        with (patch.object(Path, "glob", return_value=[Path("/sys/class/power_supply/BAT0")]),
              patch.object(monitor, "read", side_effect=lambda path: values.get(path.name, ""))):
            for power, current, watts in (("-12500000", "-2000000", 12.5), ("", "-2000000", 24),
                                          ("0", "-2000000", 0), ("", "", None)):
                with self.subTest(power=power, current=current):
                    values.update(power_now=power, current_now=current)
                    battery = next(monitor.batteries())
                    self.assertEqual((battery["status"], battery["watts"]), ("Discharging", watts))

    def test_network_direction_elapsed_time_and_reset(self):
        counters = "lo: 100 0 0 0 0 0 0 0 200\nwlan0: 1300 0 0 0 0 0 0 0 750"
        with patch.object(monitor, "read", return_value=counters):
            self.assertEqual(monitor.interfaces(), {"wlan0": (750, 1300)})
        self.assertEqual(monitor.counter_rates((250, 100), (750, 1300), 2), [250, 600])
        self.assertIsNone(monitor.counter_rates(None, (750, 1300), 1))
        self.assertIsNone(monitor.counter_rates((750, 1300), (0, 1400), 1))
        self.assertIsNone(monitor.counter_rates((250, 100), (750, 1300), 0))

    def test_automatic_adapter_prefers_lowest_active_default_route(self):
        links = {"wlan0": (40, 10), "eth0": (10, 20)}
        routes = ("wlan0 00000000 01000001 0003 0 0 600 00000000\n"
                  "eth0 00000000 01000001 0003 0 0 100 00000000\n"
                  "wlan0 00000000 01000001 0000 0 0 1 00000000")
        with patch.object(monitor, "read", return_value=routes):
            self.assertEqual(monitor.default_interface(links), "eth0")
        ipv6 = "0 00 0 00 0 00000001 0 0 00000003 eth0"
        with patch.object(monitor, "read", side_effect=["", ipv6]):
            self.assertEqual(monitor.default_interface(links), "eth0")

    def test_disk_rates_ignore_new_removed_and_reset_devices(self):
        before = {"sda": (10, 40, 0), "sdb": (0, 0, 0), "sdc": (80, 10, 30), "sdd": (1, 2, 3)}
        after = {"sda": (50, 50, 500), "sdb": (10, 80, 600), "sdc": (0, 100, 100), "sde": (99, 99, 99)}
        self.assertEqual(monitor.disk_usage(before, after, 2), {"read": 25, "write": 45, "disk": 30})
        self.assertEqual(monitor.disk_usage({}, after, 2), {})
        drives = []
        with patch.object(monitor, "read", return_value=""):
            monitor.disk_usage({}, {"sda": (1000, 250, 10)}, 1, drives)
        self.assertEqual((drives[0]["readBytes"], drives[0]["writeBytes"]), (1000, 250))
        self.assertNotIn("read", drives[0])

    def test_process_counters_and_pid_reuse(self):
        stat = "12 (a ) b) S 10 0 0 0 0 0 0 0 0 0 90 10 0 0 0 0 3 0 500 1048576 8"
        entry = SimpleNamespace(name="12", path="/proc/12", stat=lambda: SimpleNamespace(st_uid=0))
        with (patch.object(monitor.os, "scandir", return_value=[entry]),
              patch.object(monitor, "read", return_value=stat),
              patch.object(monitor, "process_io", return_value=(1000, 500))):
            rows, counters = monitor.processes({(12, 500): (60, (0, 100))}, 200, 2)
            self.assertEqual(counters, {(12, 500): (100, (1000, 500))})
            self.assertEqual(rows[0]["cpu"], 20)
            self.assertEqual(rows[0]["memory"], 8 * monitor.PAGE_SIZE)
            self.assertEqual(rows[0]["virtual"], 1048576)
            self.assertEqual((rows[0]["readBytes"], rows[0]["writeBytes"]), (1000, 500))
            self.assertEqual(rows[0]["mine"], monitor.os.getuid() == 0)
            self.assertEqual(rows[0]["name"], "a ) b")
            self.assertEqual(rows[0]["threads"], 3)
            self.assertEqual(rows[0]["parent"], 10)
            self.assertEqual((rows[0]["read"], rows[0]["write"]), (500, 200))
            rows, _ = monitor.processes({(12, 400): (60, (0, 100))}, 200, 2)
            self.assertNotIn("cpu", rows[0])
            self.assertNotIn("read", rows[0])
        self.assertIsNone(monitor.process_stat(""))

    def test_intel_activity_deduplicates_clients_and_handles_reset(self):
        sampler = monitor.IntelActivity()
        xe = "drm-driver: xe\ndrm-pdev: gpu0\ndrm-client-id: 7\ndrm-cycles-rcs: {}\ndrm-total-cycles-rcs: {}"
        i915 = ("drm-driver: i915\ndrm-pdev: gpu1\ndrm-client-id: 7\n"
                "drm-engine-capacity-video: 2\ndrm-engine-video: {} ns")
        files = {"a": xe.format(22, 100), "b": xe.format(22, 100), "c": i915.format(100)}
        with (patch.object(monitor, "graphics_descriptors", return_value=files.keys()),
              patch.object(monitor, "read", side_effect=files.get)):
            self.assertEqual(sampler.sample(1), {})
            files.update(a=xe.format(39, 200), b=xe.format(39, 200), c=i915.format(500000100))
            self.assertEqual(sampler.sample(2), {"gpu0": 17, "gpu1": 25})
            files.update(a=xe.format(1, 2), b="", c="drm-driver: i915")
            self.assertEqual(sampler.sample(3), {})
            files.update(a=xe.format(11, 102))
            self.assertEqual(sampler.sample(4), {"gpu0": 10})

    def test_intel_activity_survives_closing_one_duplicate_descriptor(self):
        sampler = monitor.IntelActivity()
        client = "drm-driver: i915\ndrm-pdev: gpu0\ndrm-client-id: 7\ndrm-engine-render: {} ns"
        files = {"a": client.format(0), "b": client.format(0)}
        with (patch.object(monitor, "graphics_descriptors", return_value=files.keys()),
              patch.object(monitor, "read", side_effect=files.get)):
            self.assertEqual(sampler.sample(1), {})
            files.update(a="", b=client.format(500000000))
            self.assertEqual(sampler.sample(2), {"gpu0": 50})

    def test_xe_duplicate_fd_reused_by_another_client(self):
        sampler = monitor.IntelActivity()

        def counters(client, busy, total):
            return (f"drm-driver: xe\ndrm-pdev: gpu0\ndrm-client-id: {client}\n"
                    f"drm-cycles-rcs: {busy}\ndrm-total-cycles-rcs: {total}")

        files = {"a": counters(7, 10, 100), "b": counters(7, 10, 100)}
        with (patch.object(monitor, "graphics_descriptors", return_value=files.keys()),
              patch.object(monitor, "read", side_effect=files.get)):
            self.assertEqual(sampler.sample(1), {})
            files.update(a=counters(7, 20, 200), b=counters(8, 80, 200))
            self.assertEqual(sampler.sample(2), {"gpu0": 10})
            files.update(a=counters(7, 30, 300), b=counters(8, 120, 300))
            self.assertEqual(sampler.sample(3), {"gpu0": 50})

    def test_nvidia_missing_sensors_and_timeout(self):
        with patch.object(monitor.subprocess, "check_output", return_value="75, N/A, 1125, 128, 4096\n") as query:
            self.assertEqual(monitor.nvidia_readings("gpu0"),
                             {"gpu": 75, "frequency": 1125, "vram": 128 << 20, "vramTotal": 4096 << 20})
            query.side_effect = monitor.subprocess.TimeoutExpired("nvidia-smi", 0.8)
            self.assertEqual(monitor.nvidia_readings("gpu0"), {})

    def test_gpu_hotplug_discards_removed_client_counters(self):
        present = True

        def graphics(intel, now):
            if not present:
                return []
            return [{"driver": "i915", "gpu": intel.sample(now).get("gpu0"), "gpuTemperature": None, "frequency": None}]

        info = "drm-driver: i915\ndrm-pdev: gpu0\ndrm-client-id: 7\ndrm-engine-render: {} ns"
        ticks = 0
        with (patch.object(monitor.time, "monotonic", side_effect=range(6)),
              patch.object(monitor, "cpu_sensors", return_value=[]),
              patch.object(monitor, "graphics", graphics),
              patch.object(monitor, "graphics_descriptors", return_value=["fd"]),
              patch.object(monitor, "read", side_effect=lambda path: info.format(ticks) if path == "fd" else "")):
            sampler = monitor.Sampler()
            self.assertIsNone(sampler.sample(gpu=True)["gpu"])
            present = False
            self.assertIsNone(sampler.sample(gpu=True)["gpu"])
            present = True
            ticks = 3000000000
            self.assertIsNone(sampler.sample(gpu=True)["gpu"])
            ticks += 500000000
            self.assertEqual(sampler.sample(gpu=True)["gpu"], 50)

    def test_gpu_preview_reopens_after_an_empty_client_scan(self):
        def graphics(intel, now):
            return [{"driver": "i915", "gpu": intel.sample(now).get("gpu0"), "gpuTemperature": None, "frequency": None}]

        info = "drm-driver: i915\ndrm-pdev: gpu0\ndrm-client-id: 7\ndrm-engine-render: {} ns"
        ticks = 0
        with (patch.object(monitor.time, "monotonic", side_effect=range(5)),
              patch.object(monitor, "cpu_sensors", return_value=[]),
              patch.object(monitor, "graphics", graphics),
              patch.object(monitor, "graphics_descriptors", side_effect=[[], ["fd"]]),
              patch.object(monitor, "read", side_effect=lambda path: info.format(ticks) if path == "fd" else "")):
            sampler = monitor.Sampler()
            self.assertIsNone(sampler.sample(gpu=True)["gpu"])
            sampler.sample()
            self.assertIsNone(sampler.sample(gpu=True)["gpu"])
            ticks = 500000000
            self.assertEqual(sampler.sample(gpu=True)["gpu"], 50)

    def test_selected_command_is_bounded_and_identity_checked(self):
        stat = "12 (app) S 1 0 0 0 0 0 0 0 0 0 1 0 0 0 0 0 1 0 500 10 1"
        with (patch.object(monitor.os, "pidfd_open", return_value=19),
              patch.object(monitor.os, "close") as close,
              patch.object(Path, "stat", return_value=SimpleNamespace(st_uid=monitor.os.getuid())),
              patch.object(monitor, "read", return_value=stat) as read,
              patch.object(Path, "open", mock_open(read_data=b"app\0two words\0"))):
            self.assertEqual(monitor.process_request("command", 12, 500),
                             {"command": "app 'two words'", "truncated": False})
            close.assert_called_once_with(19)
            with patch.object(Path, "open", mock_open(read_data=b"app\0--title\0\0")):
                self.assertEqual(monitor.process_request("command", 12, 500),
                                 {"command": "app --title ''", "truncated": False})
            with patch.object(Path, "open", mock_open(read_data=b"x" * 9000)):
                result = monitor.process_request("command", 12, 500)
                self.assertTrue(result["truncated"])
                self.assertEqual(len(result["command"]), 8192)
            read.side_effect = [stat, stat.replace("500", "501")]
            self.assertEqual(monitor.process_request("command", 12, 500), {"error": "exited"})

    def test_signal_only_pinned_live_same_user_process(self):
        uid = monitor.os.getuid()
        info = SimpleNamespace(st_uid=uid)
        with (patch.object(monitor.os, "pidfd_open", return_value=19),
              patch.object(monitor.os, "close") as close,
              patch.object(monitor.os, "getpid", return_value=20),
              patch.object(monitor.os, "getppid", return_value=10),
              patch.object(Path, "stat", return_value=info),
              patch.object(monitor, "read", return_value=""),
              patch.object(monitor, "process_stat", return_value={"start": 500}),
              patch.object(monitor.signal, "pidfd_send_signal") as send):
            for pid in (1, 10, 20):
                self.assertEqual(monitor.process_request("quit", pid, 500), {"error": "denied"})
            self.assertEqual(monitor.process_request("quit", 12, 499), {"error": "exited"})
            self.assertEqual(monitor.process_request("other", 12, 500), {"error": "denied"})
            info.st_uid = uid + 1
            self.assertEqual(monitor.process_request("forceQuit", 12, 500), {"error": "denied"})
            send.assert_not_called()
            self.assertEqual(close.call_count, 6)
            info.st_uid = uid
            self.assertEqual(monitor.process_request("quit", 12, 500), {})
            send.assert_called_once_with(19, monitor.signal.SIGTERM)
            send.side_effect = ProcessLookupError()
            self.assertEqual(monitor.process_request("forceQuit", 12, 500), {"error": "exited"})
            send.assert_called_with(19, monitor.signal.SIGKILL)
            self.assertEqual(close.call_count, 8)
        with patch.object(monitor.os, "pidfd_open", side_effect=OSError()):
            self.assertEqual(monitor.process_request("quit", 10, 500), {"error": "requestFailed"})

    def test_local_volumes_skip_duplicate_and_unavailable_mounts(self):
        mounts = (r"/dev/nvme0n1p1 /data\040drive ext4 rw 0 0" "\n"
                  "/dev/nvme0n1p1 /copy ext4 rw 0 0\n"
                  "remote:/public /mnt nfs rw 0 0\n"
                  "/dev/sda1 /removed ext4 rw 0 0")
        usage = SimpleNamespace(total=4096, free=1024)
        with (patch.object(monitor, "read", return_value=mounts),
              patch.object(monitor.shutil, "disk_usage", side_effect=[usage, OSError]) as disk_usage):
            self.assertEqual(list(monitor.volumes()), [
                {"path": "/data drive", "device": "/dev/nvme0n1p1", "total": 4096, "free": 1024}
            ])
            self.assertEqual(disk_usage.call_count, 2)
            self.assertEqual(disk_usage.call_args_list[0].args, ("/data drive",))

    def test_volume_paths_preserve_unicode_spaces_and_mount_escapes(self):
        mounts = "/dev/sda1 /media/Photos\u30002026\\040A\\012B\\134012 ext4 rw 0 0\n"
        path = "/media/Photos\u30002026 A\nB\\012"
        usage = SimpleNamespace(total=4096, free=1024)
        with (patch.object(monitor, "read", return_value=mounts),
              patch.object(monitor.shutil, "disk_usage", return_value=usage) as disk_usage):
            self.assertEqual([volume["path"] for volume in monitor.volumes()], [path])
            disk_usage.assert_called_once_with(path)

    def test_details_only_while_viewing(self):
        stats = ["cpu 20 0 10 70 0 0 0 0\ncpu2 10 0 5 35 0 0 0 0",
                 "cpu 40 0 20 140 0 0 0 0\ncpu2 30 0 5 65 0 0 0 0"]
        with (patch.object(monitor, "cpu_sensors", return_value=[]),
              patch.object(monitor, "processes", return_value=([], {(12, 500): (10, None)})) as processes,
              patch.object(monitor, "batteries", return_value=[]),
              patch.object(monitor, "graphics", return_value=[]) as graphics,
              patch.object(monitor, "read", side_effect=lambda path: stats[0] if path == "/proc/stat" else "")):
            sampler = monitor.Sampler()
            self.assertNotIn("details", sampler.sample())
            self.assertIsNone(sampler.sample(detailed=True)["details"]["cores"]["cpu2"])
            stats.pop(0)
            sample = sampler.sample(detailed=True)
            self.assertEqual((sample["cpu"], sample["user"], sample["system"]), (30, 20, 10))
            self.assertEqual(sample["details"]["cores"]["cpu2"], 40)
            self.assertNotIn("details", sampler.sample())
            self.assertEqual(processes.call_count, 2)
            self.assertEqual(graphics.call_count, 2)
            self.assertFalse(sampler.process_times)
            self.assertFalse(sampler.cores)


if __name__ == "__main__":
    unittest.main()
