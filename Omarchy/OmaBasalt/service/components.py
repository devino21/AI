"""Discover stable Basalt releases and switch validated local runtimes and models."""
import base64
import contextlib
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import socket
import subprocess as sp
import tarfile
import tempfile
import time
from urllib.error import HTTPError
from urllib.request import ProxyHandler, Request, build_opener, urlopen

BASE = Path.home() / ".local/share/omabasalt"
ENGINE = Path.home() / ".local/share/basalt"
PREFS = BASE / "components.json"
UPSTREAM = "jesdga95/basalt"
VERSION = re.compile(r"(?:0|[1-9][0-9]{0,8})(?:\.(?:0|[1-9][0-9]{0,8})){2}")
MINIMUM = (0, 7, 3)
# Basalt signs the manifest of every release since 0.8.0 with this minisign key.
# See docs/release-manifest.md in the runtime.
SIGNING_KEY = "RWRhA2IaIZdjqpYwsI09d0kn79OedZqql6BE0BIpxuM49IRvLdET+a65"
# 0.7.3 predates the signatures, so the size and SHA-256 of its archive are pinned here.
UNSIGNED = {"0.7.3": (84640150, "800395a6520157e02096d9397548e8da0f492077e13b4c8fbc409659132852a3")}
MODELS = {
    "sc117": dict(
        name="SC117", alias="qwen4-35b-a3b-sc117", file="Qwen4-35B-A3B-abliterated-NVFP4.basalt",
        repo="SC117/Qwen4-35B-A3B-abliterated-Basalt", rev="d058455920332244d3c82aafba8640d805dbbeef",
        size=34384266513, sha="75c5399dafda59944137ffc470882b0e9fb006957697ee32deadefb84ed36edf",
    ),
    "obliteratus": dict(
        name="OBLITERATUS", alias="qwen4-35b-a3b-obliterated",
        file="OBLITERATUS_Qwen4-35B-A3B-OBLITERATED-NVFP4.basalt",
        repo="geoffsym/OBLITERATUS_Qwen4-35B-A3B-OBLITERATED-basalt",
        rev="27de0b10262c6fbca5b8ea7d68f1f42742c96043", size=34397893974,
        sha="d2c0296b7cf6a55ad3423ec133bfb2badd0c7e4bc58ae181ba7af147ef7ed69f",
    ),
}


def pack(key):
    return ENGINE / "models" / MODELS[key]["file"]


def installed(key):
    path = pack(key)
    return path.is_file() and path.stat().st_size == MODELS[key]["size"]


def number(version):
    if not isinstance(version, str) or not VERSION.fullmatch(version):
        return ()
    return tuple(map(int, version.split(".")))


def root(version):
    if number(version) < MINIMUM:
        raise ValueError("Choose a Basalt version in X.Y.Z format, starting at 0.7.3.")
    return ENGINE / f"basalt-v{version}-linux-x64"


def available(version):
    if not version:
        return False
    path = root(version)
    return all(os.access(path / item, os.X_OK) for item in ("bin/basalt", ".venv/bin/python"))


def folders():
    """Every version with a folder here, newest first, even one that no longer works."""
    versions = (p.name.removeprefix("basalt-v").removesuffix("-linux-x64")
                for p in ENGINE.glob("basalt-v*-linux-x64"))
    return sorted((v for v in versions if number(v) >= MINIMUM), key=number, reverse=True)


def local_versions():
    return [v for v in folders() if available(v)]


def unused(current):
    return [v for v in folders() if v != current]


def preferences():
    saved = json.loads(PREFS.read_text()) if PREFS.exists() else {}
    if not isinstance(saved, dict):
        raise ValueError("Invalid component preferences")
    return saved


def selection():
    saved = preferences()
    default = "obliteratus" if installed("obliteratus") and not installed("sc117") else "sc117"
    key = saved.get("pack", default)
    version = saved["runtime"] if "runtime" in saved else next(iter(local_versions()), "")
    if key not in MODELS or (version != "" and number(version) < MINIMUM):
        raise ValueError("Unknown model or runtime in components.json")
    return dict(pack=key, runtime=version)


def previous(current, local):
    saved = preferences()
    if "previous" in saved:
        prior = saved["previous"]
        return prior if prior in local and prior != current else ""
    # Before the updater tracked history, the older installation was the rollback.
    return next((v for v in local if number(v) < number(current)), "")


def write_json(path, data):
    BASE.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=BASE, mode="w", delete=False) as tmp:
        tmp.write(json.dumps(data) + "\n")
    Path(tmp.name).replace(path)


def runtime_info(current):
    local = local_versions()
    try:
        cached = json.loads((BASE / "releases.json").read_text())
        if not isinstance(cached, dict):
            raise ValueError
        releases = {v: ok for v, ok in cached.items() if number(v) >= MINIMUM and isinstance(ok, bool)}
    except (OSError, ValueError):
        releases = {}
    return dict(runtimes=local, versions=sorted(set(local) | releases.keys(), key=number, reverse=True),
                target=max(releases, key=number, default=""), blocked=[v for v in releases if not releases[v]],
                previous=previous(current, local), unused=unused(current), runtimeReady=available(current))


def github(suffix):
    with urlopen(f"https://api.github.com/repos/{UPSTREAM}/releases{suffix}", timeout=15) as response:
        return json.load(response)


def release_info(entry):
    """The version of a stable release and whether it has everything install() checks."""
    if not isinstance(entry, dict) or entry.get("draft") is not False or entry.get("prerelease") is not False:
        return None
    tag = entry.get("tag_name")
    if not isinstance(tag, str) or not tag.startswith("v") or number(tag[1:]) < MINIMUM:
        return None
    version = tag[1:]
    assets = [a.get("name") for a in (entry.get("assets") or []) if isinstance(a, dict)]
    needed = [root(version).name + ".tar.gz"]
    if version not in UNSIGNED:
        needed += ["release.json", "release.json.minisig"]
    return version, all(name in assets for name in needed)


def check_latest():
    releases = {}
    page = 1
    while True:
        entries = github(f"?per_page=100&page={page}")
        if not isinstance(entries, list):
            raise RuntimeError("Unexpected GitHub release list.")
        for entry in entries:
            if info := release_info(entry):
                releases[info[0]] = info[1]
        if len(entries) < 100:
            break
        page += 1
    if not releases:
        raise RuntimeError("No stable Basalt releases found on GitHub.")
    # The UI cache never supplies checksums or URLs to the installer.
    write_json(BASE / "releases.json", releases)
    versions = sorted(releases, key=number, reverse=True)
    print("Stable releases: " + ", ".join(v if releases[v] else v + " (unavailable)" for v in versions))
    latest = versions[0]
    status = "" if releases[latest] else " (missing Linux x64 archive or signature)"
    print(f"Latest stable on GitHub: v{latest}{status}", flush=True)
    return latest, releases[latest]


def environment(path):
    venv = path / ".venv"
    lib = next(venv.glob("lib/python*/site-packages/nvidia/cu13/lib"), None)
    if not lib or not (venv / "bin/python").is_file():
        raise RuntimeError(f"Missing Python or CUDA libraries in {venv}")
    return dict(os.environ, PATH=f"{venv}/bin:{os.environ['PATH']}",
                LD_LIBRARY_PATH=str(lib), PYTHONUNBUFFERED="1")


def probe_server(path, env):
    # Exercise our real router, API key and activity hooks without loading weights or changing dictation.
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    key = tempfile.NamedTemporaryFile("w")
    key.write("probe\n")
    key.flush()
    cmd = [path / ".venv/bin/python", Path(__file__).with_name("desk_server.py"), "127.0.0.1",
           "--mock-engine", "--host", "127.0.0.1", "--port", str(port), "--api-key-file", key.name]
    http = build_opener(ProxyHandler({}))
    with key, sp.Popen(cmd, cwd=path, env=env, stdout=sp.DEVNULL) as proc:
        try:
            deadline = time.monotonic() + 15
            while proc.poll() is None and time.monotonic() < deadline:
                try:
                    with http.open(f"http://127.0.0.1:{port}/health", timeout=1) as response:
                        if json.load(response).get("loaded"):
                            break
                except OSError:
                    pass
                time.sleep(.1)
            else:
                raise RuntimeError("Basalt failed the local server startup check.")
            request = Request(f"http://127.0.0.1:{port}/v1/completions",
                              data=b'{"model":"basalt","prompt":"OK","max_tokens":1}',
                              headers={"Content-Type": "application/json"})
            try:
                with http.open(request, timeout=5):
                    raise RuntimeError("Basalt answered a request without the API key.")
            except HTTPError as refused:
                refused.close()
            http.addheaders = [("Authorization", "Bearer probe")]
            with http.open(request, timeout=5) as response:
                if not json.load(response).get("choices"):
                    raise RuntimeError("Basalt failed the mock completion check.")
            with http.open(f"http://127.0.0.1:{port}/desk/activity", timeout=3) as response:
                activity = json.load(response)
                if not activity.get("requests") or not {"clients", "queued", "rate", "series"} <= activity.keys():
                    raise RuntimeError("Incompatible Basalt activity API.")
        finally:
            proc.terminate()
            try:
                proc.wait(timeout=3)
            except sp.TimeoutExpired:
                proc.kill()


def validate(path, version):
    print(f"Checking Basalt {version} and the local server…", flush=True)
    env = environment(path)
    exe = path / "bin/basalt"
    actual = sp.check_output([exe, "--version"], text=True, env=env, cwd=path, timeout=15).strip()
    if actual != "v" + version:
        raise RuntimeError(f"Unexpected engine version: {actual}")
    if number(version) >= (0, 8, 0):
        sp.run([exe, "doctor", "--quiet"], cwd=path, env=env, check=True, timeout=45)
    probe_server(path, env)


def dependencies(path):
    env = {k: v for k, v in os.environ.items() if k not in ("UV_PROJECT_ENVIRONMENT", "VIRTUAL_ENV")}

    def uv(*args):
        sp.run(["uv", "--quiet", *args], check=True, cwd=path, env=env, timeout=600)

    uv("venv", "--relocatable", "--python", "/usr/bin/python3", ".venv")
    extra = []
    if (path / "uv.lock").is_file() and (path / "pyproject.toml").is_file():
        uv("sync", "--locked", "--no-dev")
    elif (path / "requirements.txt").is_file():
        extra = ["-r", "requirements.txt", "nvidia-cuda-runtime==13.5.76"]
    else:
        raise RuntimeError("Unsupported Basalt Python dependency layout.")
    uv("pip", "install", "--python", ".venv/bin/python", *extra,
       "nvidia-cublas==13.11.0.59", "nvidia-cuda-nvrtc==13.5.79")


def fetch(version, path, limit):
    """Download a release's file under its own name, giving up on one larger than limit."""
    url = f"https://github.com/{UPSTREAM}/releases/download/v{version}/{path.name}"
    sp.run(["curl", "-fsSL", "--proto", "=https", "--retry", "3", "--max-time", "300",
            "--max-filesize", str(limit), "-o", path, url], check=True)


def verify(manifest, signature):
    """Raise unless Basalt's key signed the manifest. openssl does the check, and curl already needs it."""
    key = base64.b64decode(SIGNING_KEY)
    try:
        signed = base64.b64decode(signature.read_text().splitlines()[1], validate=True)
    except (IndexError, ValueError):
        signed = b""
    # minisign's format: two bytes for the algorithm, eight for the key's number, then the
    # Ed25519 signature or public key. ED signs the BLAKE2b hash of the file.
    if len(signed) != 74 or signed[:2] != b"ED" or signed[2:10] != key[2:10]:
        raise RuntimeError("Basalt's signature is missing or unreadable. Current installation kept.")
    parts = {
        "key": bytes.fromhex("302a300506032b6570032100") + key[10:],
        "hash": hashlib.blake2b(manifest.read_bytes()).digest(),
        "signature": signed[10:],
    }
    with tempfile.TemporaryDirectory() as tmp:
        for name, data in parts.items():
            (Path(tmp) / name).write_bytes(data)
        checked = sp.run(["openssl", "pkeyutl", "-verify", "-pubin", "-keyform", "DER", "-inkey", "key",
                          "-rawin", "-in", "hash", "-sigfile", "signature"],
                         cwd=tmp, stdout=sp.DEVNULL, stderr=sp.DEVNULL)
    if checked.returncode != 0:
        raise RuntimeError("Basalt did not sign this release. Current installation kept.")


def expected(version, folder):
    """The size and SHA-256 of a release's archive, as Basalt signed them."""
    if version in UNSIGNED:
        return UNSIGNED[version]
    manifest, signature = folder / "release.json", folder / "release.json.minisig"
    for path in (manifest, signature):
        fetch(version, path, 2**20)
    verify(manifest, signature)
    data = json.loads(manifest.read_text())
    if data.get("schema") != 1:
        raise RuntimeError("This release has a newer manifest format. Update OmaBasalt first.")
    # An older release's files carry a good signature too, so the version has to match.
    archive = root(version).name + ".tar.gz"
    assets = [a for a in data["assets"] if a["name"] == archive]
    if (data["version"], data["tag"]) != (version, "v" + version) or len(assets) != 1:
        raise RuntimeError(f"Basalt's signed manifest is not for {archive}. Current installation kept.")
    return assets[0]["size"], assets[0]["sha256"]


def install(version, listed=False):
    target = root(version)
    if target.exists():
        validate(target, version)
        return
    if not listed and release_info(github(f"/tags/v{version}")) != (version, True):
        raise RuntimeError("No stable Linux x64 release with Basalt's signature for this version.")
    ENGINE.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=ENGINE, prefix=".upgrade-") as tmp:
        archive = Path(tmp) / f"{target.name}.tar.gz"
        path = Path(tmp) / target.name
        size, digest = expected(version, Path(tmp))
        print(f"Downloading Basalt {version}…", flush=True)
        fetch(version, archive, size)
        with archive.open("rb") as stream:
            if hashlib.file_digest(stream, "sha256").hexdigest() != digest:
                raise RuntimeError("Runtime checksum mismatch. Current installation kept.")
        print("Verified the release. Installing Python and CUDA dependencies…", flush=True)
        try:
            with tarfile.open(archive, "r:gz") as bundle:
                bundle.extractall(tmp, filter="data")
        except tarfile.TarError as error:
            raise RuntimeError("Invalid Basalt release archive.") from error
        if not (path / "bin/basalt").is_file():
            raise RuntimeError("Unsupported Basalt archive layout.")
        dependencies(path)
        validate(path, version)
        # Freeze the implicit selection before making a new directory visible.
        if "runtime" not in preferences():
            write_json(PREFS, selection())
        path.rename(target)


def require_stopped():
    state = sp.check_output(["systemctl", "--user", "show", "omabasalt-session.service",
                             "-p", "ActiveState", "--value"], text=True, timeout=5).strip()
    if state not in ("inactive", "failed"):
        raise RuntimeError("Stop the server before changing the model or runtime.")


@contextlib.contextmanager
def locked():
    """One download, switch or clean-up at a time."""
    BASE.mkdir(parents=True, exist_ok=True)
    with (BASE / "components.lock").open("w") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield


def clean():
    """Delete every version but the one in use, and what an interrupted download left behind.

    A running server uses the selected version, so it can keep running."""
    with locked():
        current = selection()["runtime"]
        if not available(current):
            raise RuntimeError("Choose a working Basalt version first. Nothing was deleted.")
        old = unused(current)
        # Basalt's own guide puts models inside its folder. They are the user's, not ours.
        for version in old:
            for model in root(version).rglob("*.basalt"):
                if not model.is_symlink():
                    raise RuntimeError(f"Basalt {version} holds a model. Move {model} first. Nothing was deleted.")
        # A download holds the same lock, so any folder of one is abandoned.
        paths = [*ENGINE.glob(".upgrade-*"), *map(root, old)]
        with tempfile.TemporaryDirectory(dir=ENGINE, prefix=".upgrade-") as tmp:
            # Moved out first, so no version is ever left half deleted.
            for path in paths:
                path.rename(Path(tmp) / path.name)
    print(f"Deleted Basalt {', '.join(old)}." if old else "No other Basalt versions to delete.", flush=True)


def change(command, version=None):
    with locked():
        require_stopped()
        selected = selection()
        current = selected["runtime"]
        prior = previous(current, local_versions())
        if command.startswith("use-") and command[4:] in MODELS:
            key = command[4:]
            if not installed(key):
                raise RuntimeError(f"Run omabasalt-server download {key} first.")
            selected["pack"] = key
        else:
            listed = False
            if command == "runtime-upgrade":
                version, listed = check_latest()
                if available(current) and number(version) <= number(current):
                    print(f"Basalt {current} is already up to date.")
                    return
                if not listed:
                    raise RuntimeError("Latest release lacks a Linux x64 archive or Basalt's signature.")
            elif command == "runtime-rollback":
                if not prior:
                    raise RuntimeError("No previous runtime installed.")
                version = prior
            elif command != "runtime-install":
                raise ValueError("Unknown component command")
            if command == "runtime-rollback":
                validate(root(version), version)
            else:
                install(version, listed)
            if current != version and available(current):
                prior = current
            selected["runtime"] = version
        require_stopped()
        write_json(PREFS, dict(selected, previous=prior if prior != selected["runtime"] else ""))
        runtime = f"Basalt {selected['runtime']}" if selected["runtime"] else "No runtime installed"
        print(f"{runtime}  ·  {MODELS[selected['pack']]['name']}", flush=True)
