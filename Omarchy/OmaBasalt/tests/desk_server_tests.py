from pathlib import Path
import hashlib
import io
import runpy
import tarfile
import sys
import unittest
import tempfile
import json
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "service"))
import components
from desk_server import active_peers, source


class ComponentTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        folder = Path(temp.name)
        self.enterContext(patch.multiple(components, BASE=folder, ENGINE=folder, PREFS=folder / "prefs.json"))
        self.stopped = self.enterContext(patch.object(components, "require_stopped"))
        self.installed = self.enterContext(patch.object(components, "installed", return_value=False))
        self.github = self.enterContext(patch.object(components, "github", side_effect=AssertionError("offline")))

    def local(self, version):
        for name in ("bin/basalt", ".venv/bin/python"):
            path = components.root(version) / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.touch(mode=0o755)

    def release(self, version, digest="a" * 64, **overrides):
        entry = dict(tag_name="v" + version, draft=False, prerelease=False, assets=[
            dict(name=f"basalt-v{version}-linux-x64.tar.gz", digest="sha256:" + digest)])
        entry.update(overrides)
        return entry

    def test_defaults_and_legacy_upgrade(self):
        self.assertEqual(components.selection(), {"pack": "sc117", "runtime": ""})
        self.installed.side_effect = lambda k: k == "obliteratus"
        self.local("0.7.3")
        self.assertEqual(components.selection(), {"pack": "obliteratus", "runtime": "0.7.3"})
        with self.assertRaisesRegex(RuntimeError, "download sc117"):
            components.change("use-sc117")
        self.assertFalse(components.PREFS.exists())

    def test_discovery_and_offline_cache(self):
        self.github.side_effect = [[self.release("2.0.0", prerelease=True)] * 100, [
            self.release("0.9.0"), self.release("0.10.0"), self.release("1.0.0", draft=True),
            self.release("3.0.0-rc"), self.release("0.7.2"), self.release("0.11.0", assets=[])]]
        self.assertEqual(components.check_latest(), ("0.11.0", None))
        self.github.assert_called_with("?per_page=100&page=2")
        self.github.side_effect = OSError("offline")
        with self.assertRaises(OSError):
            components.check_latest()
        self.local("0.8.0")
        info = components.runtime_info("0.8.0")
        self.assertEqual(info["versions"], ["0.11.0", "0.10.0", "0.9.0", "0.8.0"])
        self.assertEqual(info["blocked"], ["0.11.0"])

    def test_rollback_preserves_model_and_remembers_actual_previous(self):
        for version in ("0.7.3", "0.8.0", "0.10.0"):
            self.local(version)
        self.installed.return_value = True
        self.assertEqual(components.runtime_info("0.8.0")["previous"], "0.7.3")
        with patch.object(components, "validate") as validate:
            components.change("runtime-install", "0.7.3")
            components.change("use-obliteratus")
            components.change("runtime-rollback")
            validate.assert_called_with(components.root("0.10.0"), "0.10.0")
        self.assertEqual(components.selection(), {"pack": "obliteratus", "runtime": "0.10.0"})
        self.assertEqual(components.runtime_info("0.10.0")["previous"], "0.7.3")
        self.github.assert_not_called()

    def test_never_implicitly_downgrade(self):
        self.local("1.0.0")
        self.github.side_effect = [[self.release("0.10.0")]]
        with patch.object(components, "install") as install:
            components.change("runtime-upgrade")
            install.assert_not_called()
        self.assertEqual(components.selection()["runtime"], "1.0.0")

    def test_running_service_and_invalid_versions(self):
        self.stopped.side_effect = RuntimeError("Stop the server")
        with self.assertRaisesRegex(RuntimeError, "Stop the server"):
            components.change("runtime-upgrade")
        self.stopped.side_effect = None
        for version in ("../1.0.0", "0.8.0-rc", "0.1.0", "0.8.0 extra", "v1.0.0"):
            with self.assertRaises(ValueError):
                components.change("runtime-install", version)
        self.github.assert_not_called()
        with self.assertRaisesRegex(RuntimeError, "No previous"):
            components.change("runtime-rollback")

    def test_exact_install_rechecks_metadata(self):
        self.github.side_effect = [self.release("0.9.0", prerelease=True), self.release("0.9.1"),
                                   self.release("0.9.0", digest="bad"), self.release("0.9.0", assets=[])]
        with patch("components.sp.run") as run:
            for _ in range(4):
                with self.assertRaisesRegex(RuntimeError, "SHA-256"):
                    components.change("runtime-install", "0.9.0")
            run.assert_not_called()
        self.github.assert_called_with("/tags/v0.9.0")

    def test_checksum_failure_cannot_switch_runtime(self):
        previous = {"runtime": "0.7.3", "pack": "sc117"}
        components.PREFS.write_text(json.dumps(previous))
        self.github.side_effect = [[self.release("0.8.0")]]

        def fake_download(args, **kwargs):
            Path(args[args.index("-o") + 1]).write_bytes(b"corrupted")
        with patch("components.sp.run", side_effect=fake_download):
            with self.assertRaisesRegex(RuntimeError, "checksum"):
                components.change("runtime-upgrade")
        self.assertEqual(components.selection(), previous)
        self.assertFalse(components.root("0.8.0").exists())

    def test_future_archive_validation_and_activation(self):
        self.local("0.8.0")
        data = io.BytesIO()
        target = components.root("0.10.0")
        with tarfile.open(fileobj=data, mode="w:gz") as tar:
            tar.addfile(tarfile.TarInfo(target.name + "/bin/basalt"))
        release = self.release("0.10.0", hashlib.sha256(data.getvalue()).hexdigest())
        self.github.side_effect = [[release], [release]]

        def fake_download(args, **kwargs):
            self.assertEqual(args[-1], "https://github.com/jesdga95/basalt/releases/download/"
                             "v0.10.0/basalt-v0.10.0-linux-x64.tar.gz")
            Path(args[args.index("-o") + 1]).write_bytes(data.getvalue())
        with patch("components.sp.run", side_effect=fake_download), patch("components.dependencies"), \
                patch("components.validate", side_effect=[RuntimeError("incompatible"), None]):
            with self.assertRaisesRegex(RuntimeError, "incompatible"):
                components.change("runtime-upgrade")
            self.assertFalse(target.exists())
            self.assertEqual(components.selection()["runtime"], "0.8.0")
            components.change("runtime-upgrade")
        self.assertTrue(target.exists())
        self.assertEqual(components.selection()["runtime"], "0.10.0")
        self.assertEqual(components.preferences()["previous"], "0.8.0")
        self.assertFalse(list(components.ENGINE.glob(".upgrade-*")))

    def test_pack_aliases(self):
        launcher = runpy.run_path(str(ROOT / "service" / "omabasalt-server"))
        for key, suffix in (("sc117", "sc117"), ("obliteratus", "obliterated")):
            self.assertEqual(launcher["arguments"]({}, key), ["--alias", "qwen4-35b-a3b-" + suffix])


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
