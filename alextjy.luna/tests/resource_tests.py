"""Regression checks for the Linux counters used by the taskbar."""
from pathlib import Path
import sys
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import resource_monitor as monitor


class ResourceTests(unittest.TestCase):
    def test_cpu_guest_and_io_wait(self):
        self.assertEqual(monitor.cpu_times("cpu 30 5 10 40 5 5 3 2 15 5"), (100, 45, 35))
        self.assertEqual(monitor.cpu_usage((100, 45), (200, 65)), 80)
        self.assertIsNone(monitor.cpu_usage(None, (100, 45)))
        self.assertIsNone(monitor.cpu_usage((100, 45), (100, 45)))

    def test_memory_uses_available_and_handles_no_swap(self):
        meminfo = "MemTotal:  100 kB\nMemFree: 5 kB\nMemAvailable:  30 kB\nSwapTotal: 0 kB\nSwapFree: 0 kB"
        with patch.object(monitor, "read", return_value=meminfo):
            self.assertEqual(monitor.memory(), {"memory": 70, "memoryUsed": 71680, "memoryTotal": 102400})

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

    def test_process_counters_and_pid_reuse(self):
        stat = "12 (a ) b) S 10 0 0 0 0 0 0 0 0 0 90 10 0 0 0 0 3 0 500 0 8"
        entry = SimpleNamespace(name="12", path="/proc/12", stat=lambda: SimpleNamespace(st_uid=0))
        with (patch.object(monitor.os, "scandir", return_value=[entry]),
              patch.object(monitor, "read", return_value=stat),
              patch.object(monitor, "process_io", return_value=(1000, 500))):
            rows, counters = monitor.processes({(12, 500): (60, (0, 100))}, 200, 2)
            self.assertEqual(counters, {(12, 500): (100, (1000, 500))})
            self.assertEqual(rows[0]["cpu"], 20)
            self.assertEqual(rows[0]["memory"], 8 * monitor.PAGE_SIZE)
            self.assertEqual(rows[0]["name"], "a ) b")
            self.assertEqual(rows[0]["threads"], 3)
            self.assertEqual(rows[0]["parent"], 10)
            self.assertEqual((rows[0]["read"], rows[0]["write"]), (500, 200))
            rows, _ = monitor.processes({(12, 400): (60, (0, 100))}, 200, 2)
            self.assertNotIn("cpu", rows[0])
            self.assertNotIn("read", rows[0])
        self.assertIsNone(monitor.process_stat(""))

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
