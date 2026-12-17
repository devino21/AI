from pathlib import Path
import runpy
import sys
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "service"))
from desk_server import active_peers, source


class DesktopServerTests(unittest.TestCase):
    def test_binding(self):
        launcher = runpy.run_path(str(ROOT / "service" / "omabasalt-server"))
        self.assertEqual(launcher["bind_host"]({}), "127.0.0.1")
        self.assertEqual(launcher["bind_host"]({"access": "127.0.0.1"}), "127.0.0.1")
        config = {"access": "192.168.68.0/22", "port": 8080}
        self.assertEqual(launcher["bind_host"](config), "0.0.0.0")
        self.assertNotIn("--access", launcher["arguments"](config))

    def test_waiting_thread_is_not_counted_twice(self):
        states = [{"busy": True, "thread": i, "started": 123.4 + i} for i in range(2)]
        peers = {0: {"source": "first"}, 1: {"source": "second"}}
        slots = [{"is_processing": True, "started": s["started"]} for s in states]
        self.assertEqual(active_peers(states, slots, peers), list(peers.values()))
        slots[0]["is_processing"] = False
        self.assertEqual(active_peers(states, slots, peers), [peers[1]])
        self.assertEqual(active_peers(states, [], peers), [])

    @patch("desk_server.subprocess.check_output")
    def test_peer_attribution(self, lookup):
        destination = ("127.0.0.1", 8080)
        self.assertEqual(source(("192.168.68.4", 38000), destination)["source"], "192.168.68.4")
        lookup.assert_not_called()
        lookup.return_value = b'users:(("curl",pid=100,fd=4))'
        client = ("127.0.0.1", 38000)
        self.assertTrue(source(client, destination)["source"].endswith(" · curl"))
        lookup.side_effect = FileNotFoundError()
        self.assertEqual(source(client, destination)["peer"], "127.0.0.1")


if __name__ == "__main__":
    unittest.main()
