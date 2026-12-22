from pathlib import Path
import base64
import fcntl
import hashlib
import io
import os
import runpy
import shutil
import signal
import stat
import subprocess
import tarfile
import sys
import unittest
import tempfile
import json
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "service"))
import components
import vram
from desk_server import active_peers, source


REAL_RUN = subprocess.run


class Signer:
    """A throwaway key that signs the way minisign does."""

    def __init__(self, folder, number=b"12345678"):
        self.file, self.number = folder / f"{number.hex()}.pem", number
        subprocess.run(["openssl", "genpkey", "-algorithm", "ed25519", "-out", self.file], check=True)
        public = subprocess.check_output(["openssl", "pkey", "-in", self.file, "-pubout", "-outform", "DER"])
        self.public = base64.b64encode(b"Ed" + number + public[-32:]).decode()

    def sign(self, data):
        digest = self.file.with_suffix(".hash")
        digest.write_bytes(hashlib.blake2b(data).digest())
        signature = subprocess.check_output(["openssl", "pkeyutl", "-sign", "-inkey", self.file, "-rawin", "-in", digest])
        return b"untrusted comment: test\n" + base64.b64encode(b"ED" + self.number + signature) + b"\n"


class ComponentTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.signer = Signer(Path(temp.name))
        cls.stranger = Signer(Path(temp.name), b"87654321")

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        folder = Path(temp.name)
        self.enterContext(patch.multiple(components, BASE=folder, ENGINE=folder, PREFS=folder / "prefs.json",
                                         SIGNING_KEY=self.signer.public))
        self.stopped = self.enterContext(patch.object(components, "require_stopped"))
        self.installed = self.enterContext(patch.object(components, "installed", return_value=False))
        self.github = self.enterContext(patch.object(components, "github", side_effect=AssertionError("offline")))

    def local(self, version):
        for name in ("bin/basalt", ".venv/bin/python"):
            path = components.root(version) / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.touch(mode=0o755)

    def release(self, version, **overrides):
        names = (f"basalt-v{version}-linux-x64.tar.gz", "release.json", "release.json.minisig")
        entry = dict(tag_name="v" + version, draft=False, prerelease=False, assets=[dict(name=n) for n in names])
        entry.update(overrides)
        return entry

    def files(self, release, archive=b"archive", signer=None, **overrides):
        """What GitHub serves for a release, by file name."""
        name = f"basalt-v{release}-linux-x64.tar.gz"
        manifest = dict(schema=1, version=release, tag="v" + release, assets=[
            dict(name=name, size=len(archive), sha256=hashlib.sha256(archive).hexdigest())])
        manifest.update(overrides)
        data = json.dumps(manifest).encode()
        return {name: archive, "release.json": data, "release.json.minisig": (signer or self.signer).sign(data)}

    def serve(self, version, files):
        """Answer curl from these files and let openssl run. Returns the names asked for."""
        asked = []

        def run(args, **kwargs):
            if args[0] != "curl":
                return REAL_RUN(args, **kwargs)
            folder, name = args[-1].rsplit("/", 1)
            self.assertEqual(folder, f"https://github.com/jesdga95/basalt/releases/download/v{version}")
            asked.append(name)
            Path(args[args.index("-o") + 1]).write_bytes(files[name])
        self.enterContext(patch("components.sp.run", side_effect=run))
        return asked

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
        self.assertEqual(components.check_latest(), ("0.11.0", False))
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
        unsigned = self.release("0.9.0")["assets"][:2]
        self.github.side_effect = [self.release("0.9.0", prerelease=True), self.release("0.9.1"),
                                   self.release("0.9.0", assets=unsigned), self.release("0.9.0", assets=[])]
        with patch("components.sp.run") as run:
            for _ in range(4):
                with self.assertRaisesRegex(RuntimeError, "signature"):
                    components.change("runtime-install", "0.9.0")
            run.assert_not_called()
        self.github.assert_called_with("/tags/v0.9.0")

    def test_checksum_failure_cannot_switch_runtime(self):
        previous = {"runtime": "0.7.3", "pack": "sc117"}
        components.PREFS.write_text(json.dumps(previous))
        self.github.side_effect = [[self.release("0.8.0")]]
        self.serve("0.8.0", dict(self.files("0.8.0"), **{"basalt-v0.8.0-linux-x64.tar.gz": b"corrupted"}))
        with self.assertRaisesRegex(RuntimeError, "checksum"):
            components.change("runtime-upgrade")
        self.assertEqual(components.selection(), previous)
        self.assertFalse(components.root("0.8.0").exists())

    def test_only_basalts_signature_installs(self):
        good = self.files("0.9.0")
        # The same number as Basalt's key, with another key behind it.
        with tempfile.TemporaryDirectory() as tmp:
            forged = Signer(Path(tmp), self.signer.number).sign(good["release.json"])
        for change, message in (
            ({"release.json": good["release.json"] + b" "}, "did not sign"),
            ({"release.json.minisig": forged}, "did not sign"),
            (self.files("0.9.0", signer=self.stranger), "unreadable"),
            ({"release.json.minisig": b"<html>Not found</html>"}, "unreadable"),
            ({"release.json.minisig": b""}, "unreadable"),
            # Signed by Basalt, for something else.
            ({n: self.files("0.8.0")[n] for n in ("release.json", "release.json.minisig")}, "not for"),
            (self.files("0.9.0", version="0.8.0"), "not for"),
            (self.files("0.9.0", assets=[]), "not for"),
            (self.files("0.9.0", schema=2), "Update OmaBasalt"),
        ):
            with self.subTest(message), patch("components.dependencies") as dependencies:
                self.github.side_effect = [self.release("0.9.0")]
                asked = self.serve("0.9.0", dict(good, **change))
                with self.assertRaisesRegex(RuntimeError, message):
                    components.change("runtime-install", "0.9.0")
                # The archive is not even fetched.
                self.assertEqual(asked, ["release.json", "release.json.minisig"])
                dependencies.assert_not_called()
        self.assertFalse(components.root("0.9.0").exists())
        self.assertFalse(list(components.ENGINE.glob(".upgrade-*")))

    def test_unsigned_release_is_pinned(self):
        archive = "basalt-v0.7.3-linux-x64.tar.gz"
        self.github.side_effect = [self.release("0.7.3", assets=[dict(name=archive)])]
        asked = self.serve("0.7.3", {archive: b"swapped"})
        with self.assertRaisesRegex(RuntimeError, "checksum"):
            components.change("runtime-install", "0.7.3")
        self.assertEqual(asked, [archive])

    def test_future_archive_validation_and_activation(self):
        self.local("0.8.0")
        data = io.BytesIO()
        target = components.root("0.10.0")
        with tarfile.open(fileobj=data, mode="w:gz") as tar:
            tar.addfile(tarfile.TarInfo(target.name + "/bin/basalt"))
        self.github.side_effect = [[self.release("0.10.0")], [self.release("0.10.0")]]
        self.serve("0.10.0", self.files("0.10.0", data.getvalue()))
        with patch("components.dependencies"), \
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

    def test_clean_up_keeps_only_the_version_in_use(self):
        for version in ("0.7.3", "0.8.0", "0.10.0"):
            self.local(version)
        broken = components.root("0.9.0")  # Can't run anymore, but still takes up space.
        broken.mkdir()
        elsewhere = components.BASE / "elsewhere"
        linked = components.root("0.8.1")
        abandoned = components.ENGINE / ".upgrade-abandoned"
        for folder in (elsewhere, abandoned, components.ENGINE / "models", components.ENGINE / "basalt-v1.0.0-mine-linux-x64"):
            folder.mkdir()
            (folder / "file.basalt").touch()
        linked.symlink_to(broken)
        (components.root("0.7.3") / "models").mkdir()
        (components.root("0.7.3") / "models/linked.basalt").symlink_to(elsewhere / "file.basalt")
        components.write_json(components.PREFS, dict(pack="obliteratus", runtime="0.8.0", previous="0.10.0"))
        info = components.runtime_info("0.8.0")
        self.assertEqual((info["unused"], info["previous"]), (["0.10.0", "0.9.0", "0.8.1", "0.7.3"], "0.10.0"))
        for _ in range(2):  # The second time there is nothing left to do.
            components.clean()
            self.assertEqual({p.name for p in components.ENGINE.iterdir()}, {
                "basalt-v0.8.0-linux-x64", "basalt-v1.0.0-mine-linux-x64", "models", "elsewhere", "prefs.json",
                "components.lock"})
        self.assertTrue(components.available("0.8.0"))
        self.assertTrue((components.ENGINE / "models/file.basalt").exists() and (elsewhere / "file.basalt").exists())
        info = components.runtime_info("0.8.0")
        self.assertEqual((info["unused"], info["previous"]), ([], ""))
        self.assertEqual(components.selection(), {"pack": "obliteratus", "runtime": "0.8.0"})
        # A running server uses the version that stays.
        self.stopped.assert_not_called()

    def test_clean_up_follows_the_implicit_selection(self):
        for version in ("0.7.3", "0.8.0"):
            self.local(version)
        components.clean()
        self.assertEqual((components.folders(), components.selection()["runtime"]), (["0.8.0"], "0.8.0"))

    def test_clean_up_deletes_nothing_when_in_doubt(self):
        for version in ("0.7.3", "0.8.0"):
            self.local(version)
        # The selected version doesn't work, so the others may be needed.
        components.write_json(components.PREFS, dict(pack="sc117", runtime="0.10.0"))
        with self.assertRaisesRegex(RuntimeError, "Nothing was deleted"):
            components.clean()
        components.write_json(components.PREFS, dict(pack="sc117", runtime="0.8.0"))
        # Basalt's own guide downloads models into its folder.
        model = components.root("0.7.3") / "models/Qwen4.basalt"
        model.parent.mkdir()
        model.touch()
        with self.assertRaisesRegex(RuntimeError, "0.7.3 holds a model.*Nothing was deleted"):
            components.clean()
        self.assertTrue(model.exists())
        model.unlink()
        # A download or switch is running.
        with (components.BASE / "components.lock").open("w") as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            with self.assertRaises(BlockingIOError):
                components.clean()
        self.assertEqual(components.folders(), ["0.8.0", "0.7.3"])
        self.assertTrue(components.available("0.7.3"))

    def test_pack_aliases(self):
        launcher = runpy.run_path(str(ROOT / "service" / "omabasalt-server"))
        for key, suffix in (("sc117", "sc117"), ("obliteratus", "obliterated")):
            self.assertEqual(launcher["arguments"]({}, key), ["--alias", "qwen4-35b-a3b-" + suffix])


class LauncherTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.home = Path(temp.name)
        self.base = self.home / ".local/share/omabasalt"
        self.base.mkdir(parents=True)
        shutil.copy(ROOT / "service/options.json", self.base)
        with patch.dict(os.environ, HOME=temp.name, XDG_RUNTIME_DIR=temp.name):
            self.launcher = runpy.run_path(str(ROOT / "service" / "omabasalt-server"))

    def test_open_to_every_device_without_a_key(self):
        config = self.launcher["settings"]()
        self.assertEqual(config["access"], "0.0.0.0/0")
        self.assertEqual(self.launcher["bind_host"](config), "0.0.0.0")
        self.assertEqual(self.launcher["api_key"](), "")
        # Settings from an earlier version keep their meaning.
        for access, host in (("127.0.0.1", "127.0.0.1"), ("192.168.68.0/22", "0.0.0.0")):
            (self.base / "desk.json").write_text(json.dumps({"access": access}))
            config = self.launcher["settings"]()
            self.assertEqual((config["access"], self.launcher["bind_host"](config)), (access, host))
            self.assertNotIn("--access", self.launcher["arguments"](config))
        # A custom pack has no settings and stays on this computer.
        self.assertEqual(self.launcher["bind_host"]({}), "127.0.0.1")

    def test_a_broken_key_never_means_no_key(self):
        key = self.base / "api-key"
        key.write_text("sesame\n")
        self.assertEqual(self.launcher["api_key"](), "sesame")
        for broken in (b"", b"\n", b"two words\n", b"one\ntwo\n", "nøgle\n".encode(), b"x" * 257):
            key.write_bytes(broken)
            with self.subTest(broken), self.assertRaisesRegex(ValueError, "No usable API key"):
                self.launcher["api_key"]()
        key.unlink()
        key.symlink_to(self.home / "missing")
        with self.assertRaises(OSError):
            self.launcher["api_key"]()
        (self.base / "desk.json").write_text('{"api-key": "sesame"}')
        with self.assertRaisesRegex(ValueError, "Move the API key"):
            self.launcher["settings"]()

    def test_a_broken_key_leaves_a_running_server_alone(self):
        pack = self.home / "model.basalt"
        pack.write_bytes(b"BASALTMF" + bytes(8) + (24).to_bytes(8, "little"))
        (self.base / "api-key").write_text("\n")
        with patch.multiple(components, installed=lambda key: True, pack=lambda key: pack,
                            selection=lambda: {"pack": "sc117", "runtime": "0.8.0"}), patch("subprocess.run") as run:
            with self.assertRaisesRegex(ValueError, "No usable API key"):
                self.launcher["main"](["restart"])
        run.assert_not_called()

    def test_key_reaches_the_server_in_a_private_file(self):
        serve, live = self.launcher["serve"], self.home / "omabasalt.json"
        (self.base / "api-key").write_text("sesame\n")
        ours = {"access": "0.0.0.0/0", "superwhisper-offload": True}
        for config, args in ((ours, ["serve", "model.basalt"]), ({}, ["serve", "other.basalt"])):
            with patch.dict(serve.__globals__, prepare=lambda: None), \
                    patch.object(components, "selection", return_value={"pack": "sc117", "runtime": "0.8.0"}), \
                    patch.object(components, "environment", return_value={}), patch("subprocess.Popen") as popen:
                popen.return_value.poll.return_value = popen.return_value.returncode = 0
                serve(0, 8080, config, args)
            command = [str(a) for a in popen.call_args.args[0]]
            self.assertNotIn("sesame", " ".join(command))
            self.assertEqual("--api-key-file" in command, bool(config))
            if config:
                copy = Path(command[command.index("--api-key-file") + 1])
                self.assertEqual(copy.read_text(), "sesame\n")
                self.assertEqual(stat.S_IMODE(copy.stat().st_mode), 0o600)
                self.assertEqual(json.loads(live.read_text())["keyFile"], str(copy))
                self.launcher["main"](["_restore"])
                self.assertFalse(copy.exists() or live.exists())

    def session(self, config, **stand_ins):
        """Run a session without an engine. Returns what it did with Superwhisper, and whether the engine started."""
        serve, steps = self.launcher["serve"], []
        stand_ins = dict(prepare=lambda: steps.append("prepare"), restore=lambda: steps.append("restore")) | stand_ins
        with patch.dict(serve.__globals__, **stand_ins), patch("subprocess.Popen") as popen, \
                patch.object(components, "selection", return_value={"pack": "sc117", "runtime": "0.8.0"}), \
                patch.object(components, "environment", return_value={}):
            popen.return_value.poll.return_value = popen.return_value.returncode = 0
            try:
                serve(0, 8080, config, ["serve", "model.basalt"])
            except (RuntimeError, ValueError) as error:
                steps.append(str(error))
        return steps, popen.called

    def test_superwhisper_offload(self):
        config, live = self.launcher["settings"](), self.home / "omabasalt.json"
        self.assertIs(config["superwhisper-offload"], True)
        self.assertNotIn("--superwhisper-offload", self.launcher["arguments"](config))
        off = config | {"superwhisper-offload": False}
        self.assertEqual(self.session(config), (["prepare"], True))
        self.assertIs(json.loads(live.read_text())["offload"], True)
        self.assertEqual(self.session(off), (["restore"], True))
        self.assertIs(json.loads(live.read_text())["offload"], False)
        # Another model or a command of your own has no settings, so the saved choice counts.
        for custom in ({}, None):
            self.assertEqual(self.session(custom), (["prepare"], True))
        (self.base / "desk.json").write_text('{"superwhisper-offload": false}')
        for custom in ({}, None):
            self.assertEqual(self.session(custom), (["restore"], True))
        # An unreadable choice stops the start. It never sends dictation to the internet.
        (self.base / "desk.json").write_text('{"superwhisper-offload": "no"}')
        self.assertEqual(self.session({}), (["Invalid setting superwhisper-offload"], False))

    def test_superwhisper_is_not_needed_without_offload(self):
        def refuse(*_):
            raise AssertionError("Superwhisper was called")
        off = self.launcher["settings"]() | {"superwhisper-offload": False}
        real = self.launcher["restore"]
        self.assertEqual(self.session(off, whisper=refuse, restore=real), ([], True))

        def missing(*_):
            raise FileNotFoundError(2, "No such file or directory", "/usr/bin/superwhisper")
        steps, started = self.session(self.launcher["settings"](), prepare=missing)
        self.assertFalse(started)
        self.assertRegex(steps[0], "superwhisper'. You can also turn off Superwhisper offload in Settings")
        # A restore that is still pending and fails doesn't stop the server either.
        def broken():
            raise RuntimeError("Check Superwhisper")
        self.assertEqual(self.session(off, restore=broken), ([], True))
        with patch.dict(self.launcher["main"].__globals__, whisper=missing), patch("subprocess.run") as run, \
                patch("builtins.print") as say:
            run.return_value.stdout = "inactive\n"
            self.launcher["main"](["status"])
        say.assert_called_once_with("OmaBasalt inactive  |  Superwhisper unavailable")

    def test_the_terminal_says_what_happens_to_dictation(self):
        start = self.launcher["start_unit"]
        for offload in (True, False):
            (self.base / "desk.json").write_text(json.dumps({"superwhisper-offload": offload}))
            said = []
            with patch.dict(start.__globals__, say=said.append), patch("subprocess.run") as run, patch("os.execvp") as launch:
                run.return_value.returncode = 3
                start({"pack": "sc117"}, ["generate"], 0, None, False)
            launch.assert_called_once()
            with self.subTest(offload):
                self.assertEqual("will use Superwhisper Cloud" in " ".join(said), offload)

    def test_gpu_memory_commands(self):
        with patch.object(vram, "show") as show, patch.object(vram, "end") as end:
            self.launcher["main"](["vram"])
            self.launcher["main"](["vram", "--json"])
            self.launcher["main"](["vram-kill", "5:6"])
            self.assertEqual([call.args for call in show.mock_calls], [(False,), (True,)])
            end.assert_called_once_with("5:6")
            # A typo must not reach Basalt, which gets every command this helper doesn't know.
            for wrong in (["vram-kill"], ["vram-kill", "5", "6"], ["vram", "5"], ["vram-list"]):
                with self.subTest(wrong), self.assertRaisesRegex(ValueError, "--help"):
                    self.launcher["main"](wrong)
            end.assert_called_once()

    def test_address_for_other_devices(self):
        def device(name, *found):
            return {"ifname": name, "addr_info": [{"local": ip, "scope": scope} for ip, scope in found]}
        addresses = [device("lo", ("127.0.0.1", "host")), device("docker0", ("172.17.0.1", "global")),
                     device("wlan0", ("192.168.68.20", "global"))]

        def ip(args, **kwargs):
            return json.dumps([{"dev": "wlan0"}] if "route" in args else addresses)
        with patch("subprocess.check_output", side_effect=ip):
            self.assertEqual(self.launcher["lan_address"]("0.0.0.0/0"), "192.168.68.20")
            self.assertEqual(self.launcher["lan_address"]("172.16.0.0/12"), "172.17.0.1")


def nvidia(*rows):
    """What nvidia-smi reports when these (pid, memory) pairs use the GPU."""
    entries = "".join(f"<process_info><pid>{pid}</pid><used_memory>{size}</used_memory></process_info>"
                      for pid, size in rows)
    return ("<nvidia_smi_log><gpu><fb_memory_usage><total>16303 MiB</total><used>12000 MiB</used>"
            f"<free>3879 MiB</free></fb_memory_usage><processes>{entries}</processes></gpu></nvidia_smi_log>")


class VramTests(unittest.TestCase):
    """The first tests use a made-up /proc. The others only end processes they started themselves."""

    def answers(self, *rows, windows=()):
        def answer(command, **_):
            return nvidia(*rows) if command[0] == "nvidia-smi" else json.dumps(list(windows))
        self.enterContext(patch.object(vram.sp, "check_output", side_effect=answer))

    def tree(self, *processes):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.enterContext(patch.object(vram, "PROC", Path(temp.name)))
        for pid, parent, exe, command, *rest in processes:
            more = dict(zip(("name", "unit", "owner"), rest))
            folder = Path(temp.name, str(pid))
            folder.mkdir()
            name = more.get("name") or Path(exe).name[:15]
            (folder / "stat").write_text(f"{pid} ({name}) S {parent} {'0 ' * 17}{pid}7 0")
            owner = more.get("owner", os.getuid())
            (folder / "status").write_text(f"Name:\t{name}\nUid:\t{owner}\t{owner}\t{owner}\t{owner}\n")
            unit = more.get("unit") or "app-test.scope"
            (folder / "cgroup").write_text(f"0::/user.slice/user@1000.service/app.slice/{unit}\n")
            (folder / "cmdline").write_bytes(command.replace(" ", "\0").encode())
            if exe:
                (folder / "exe").symlink_to(exe)

    def listed(self):
        with patch("sys.stdout", new_callable=io.StringIO) as out:
            vram.show(True)
        return json.loads(out.getvalue())

    def child(self, code="pass"):
        """A process of our own that would otherwise run for a minute."""
        child = subprocess.Popen(
            [sys.executable, "-c", f"import signal, time\n{code}\nprint(1, flush=True)\ntime.sleep(60)"],
            stdout=subprocess.PIPE)
        self.addCleanup(child.stdout.close)
        self.addCleanup(child.wait)
        self.addCleanup(child.kill)
        child.stdout.readline()
        return child

    def test_helpers_count_for_their_application(self):
        steam = "/home/me/.local/share/Steam/steamrt64"
        self.tree(
            (10, 1, "", "systemd --user"),
            (100, 10, "/opt/brave-bin/brave", "brave"),
            (101, 100, "/opt/brave-bin/brave", "brave --type=zygote"),
            (102, 101, "/opt/brave-bin/brave (deleted)", "brave --type=gpu-process"),
            (200, 10, steam + "/steam", "steam"),
            (201, 200, steam + "/steamwebhelper", "steamwebhelper"),
            (202, 201, steam + "/steamwebhelper", "steamwebhelper --type=gpu-process"),
            (210, 200, "/games/proton/wine64-preloader", "S:\\\\Game.exe      ", "Game (2).exe"),
            (300, 10, "/opt/superwhisper/bin/superwhisper", "superwhisper daemon"),
            (301, 300, "/opt/superwhisper/bin/asr-worker", "asr-worker"),
            (302, 300, "/opt/superwhisper/bin/cleanup-worker-vulkan", "cleanup-worker-vulkan"),
            # Programs from a terminal never count for the terminal, its shell or each other.
            (400, 10, "/usr/bin/ghostty", "ghostty"),
            (401, 400, "/home/me/.cargo/bin/nu", "nu"),
            (402, 401, "/home/me/.cargo/bin/render", "render"),
            (403, 401, "/opt/conda/bin/python3.13", "python3 notebook"),
            (404, 403, "/opt/conda/bin/python3.13", "python3 kernel"),
            (500, 10, "/opt/tool/launcher", "launcher", None, None, os.getuid() + 1),
            (501, 500, "/opt/tool/viewer", "viewer"),
        )
        self.answers((102, "100 MiB"), (202, "50 MiB"), (201, "20 MiB"), (200, "5 MiB"), (210, "6000 MiB"),
                     (301, "2000 MiB"), (302, "1000 MiB"), (400, "80 MiB"), (402, "N/A"), (404, "700 MiB"), (501, "30 MiB"),
                     (999, "9 MiB"), windows=[{"pid": 201, "title": "Friends"}, {"pid": 100, "title": "News"},
                                              {"pid": 200, "title": "Steam"}, {"pid": 998, "title": "Gone"}])
        found = self.listed()
        self.assertEqual((found["used"], found["free"], found["total"]), (12000, 3879, 16303))
        self.assertEqual([(row["pid"], row["name"], row["memory"], row["kind"]) for row in found["programs"]], [
            (210, "Game (2).exe", 6000, "program"),
            (300, "superwhisper", 3000, "superwhisper"),
            (404, "python3.13", 700, "program"),
            (100, "brave", 100, "program"),
            (400, "ghostty", 80, "program"),
            (200, "steam", 75, "program"),
            (501, "viewer", 30, "program"),
            (402, "render", 0, "program"),
        ])
        rows = {row["pid"]: row for row in found["programs"]}
        self.assertEqual(rows[100]["key"], "100:1007")
        self.assertEqual((rows[100]["detail"], rows[200]["detail"]), ("News", "Friends · Steam"))
        self.assertEqual(rows[404]["detail"], "python3 kernel")

    def test_what_has_to_stay(self):
        server = "omabasalt-session.service"
        self.tree(
            (600, 1, "/usr/bin/Hyprland", "Hyprland"),
            (601, 600, "/usr/bin/Xwayland", "Xwayland"),
            (602, 600, "/usr/bin/quickshell", "quickshell"),
            (700, 1, "/basalt/bin/basalt", "basalt serve", None, server),
            (701, 1, "/usr/bin/python3.14", "python desk_server.py", None, server),
            (702, 1, "/usr/lib/firefox/firefox", "firefox", None, server),
            (800, 1, "/usr/bin/render", "render", None, None, os.getuid() + 1),
            (900, 1, "/home/me/.local/bin/omabasalt", "omabasalt"),
        )
        pids = (600, 601, 602, 700, 701, 702, 800, 900)
        self.answers(*((pid, "10 MiB") for pid in pids))
        kinds = {row["pid"]: (row["kind"], row["name"]) for row in self.listed()["programs"]}
        self.assertEqual(kinds, {
            600: ("desktop", "Hyprland"), 601: ("desktop", "Xwayland"), 602: ("desktop", "quickshell"),
            700: ("server", "Basalt"), 701: ("server", "Basalt"), 702: ("program", "firefox"),
            800: ("foreign", "render"), 900: ("app", "omabasalt"),
        })
        with patch.object(vram, "send") as send, patch.object(vram.sp, "run") as run:
            for pid in pids:
                if pid != 702:
                    with self.subTest(pid), self.assertRaisesRegex(RuntimeError, " stays: "):
                        vram.end(str(pid))
            send.assert_not_called()
            run.assert_not_called()

    def test_a_title_cannot_steer_the_terminal(self):
        self.tree((100, 1, "/usr/bin/viewer", "viewer"))
        self.answers((100, "10 MiB"), windows=[{"pid": 100, "title": "a\x1b]0;b\x07\nc\u202e"}])
        with patch("sys.stdout", new_callable=io.StringIO) as out:
            vram.show(False)
        self.assertIn("viewer                a ]0;b c\n", out.getvalue())
        self.assertIn("11.7 of 15.9 GiB in use, 3.8 GiB free", out.getvalue())

    def test_no_answer_from_the_gpu(self):
        for problem in (dict(side_effect=FileNotFoundError("nvidia-smi")), dict(return_value="broken <"),
                        dict(return_value="<nvidia_smi_log/>")):
            with self.subTest(problem), patch.object(vram.sp, "check_output", **problem):
                with self.assertRaisesRegex(RuntimeError, "Could not read GPU memory"):
                    vram.show(True)

    def test_superwhisper_only_unloads(self):
        self.tree((300, 1, "/opt/superwhisper/bin/superwhisper", "superwhisper daemon", None, "superwhisper.service"))
        self.answers((300, "3000 MiB"))
        unload = ["/usr/bin/superwhisper", "models", "unload"]
        with patch.object(vram, "send") as send, patch.object(vram.sp, "run") as run, patch("builtins.print"):
            run.return_value = subprocess.CompletedProcess(unload, 0, "", "")
            vram.end("300:3007")
            self.assertEqual([call.args[0] for call in run.mock_calls], [unload])
            run.return_value = subprocess.CompletedProcess(unload, 1, "", "Error: busy\n")
            with self.assertRaisesRegex(RuntimeError, "Error: busy"):
                vram.end("300")
            send.assert_not_called()

    def test_ends_only_the_listed_process(self):
        child, other = self.child(), self.child()
        self.answers((child.pid, "10 MiB"))
        key = f"{child.pid}:{vram.Process(child.pid).started}"
        # A process that is not in the list, and one that got the number of an earlier one.
        for target in (str(other.pid), str(os.getpid()), f"{child.pid}:1", "", ":", "x"):
            with self.subTest(target), self.assertRaisesRegex(RuntimeError, "no longer uses GPU memory"):
                vram.end(target)
        self.assertIsNone(child.poll())
        with patch("builtins.print") as say:
            vram.end(key)
        self.assertEqual(child.wait(5), -signal.SIGTERM)
        self.assertIn("closed", say.call_args.args[0])
        self.assertIsNone(other.poll())

    def test_a_program_that_ignores_the_request(self):
        child = self.child("signal.signal(signal.SIGTERM, signal.SIG_IGN)")
        self.answers((child.pid, "10 MiB"))
        with patch.object(vram, "GRACE", 0.3), patch("builtins.print"):
            vram.end(str(child.pid))
        self.assertEqual(child.wait(5), -signal.SIGKILL)

    def test_a_service_stops_through_systemd(self):
        self.tree((500, 1, "/usr/bin/render", "render", None, "render.service"),
                  (501, 500, "/usr/bin/worker", "worker", None, "render.service"))
        with patch.object(vram.sp, "run") as run:
            run.return_value.stdout = "500\n"
            self.assertEqual(vram.service(vram.process(500)), "render.service")
            # Only the main process stands for the service.
            self.assertIsNone(vram.service(vram.process(501)))
            self.assertTrue(all(call.args[0][:3] == ["systemctl", "--user", "show"] for call in run.mock_calls))
        child = self.child()
        with patch.object(vram, "PROC", Path("/proc")), patch.object(vram, "service", return_value="render.service"):
            self.answers((child.pid, "10 MiB"))
            with patch.object(vram.sp, "run", side_effect=lambda *_, **__: child.kill()) as run, \
                    patch.object(vram, "send") as send, patch("builtins.print"):
                vram.end(str(child.pid))
            self.assertEqual(run.call_args.args[0], ["systemctl", "--user", "stop", "--", "render.service"])
            send.assert_not_called()


class DesktopServerTests(unittest.TestCase):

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
