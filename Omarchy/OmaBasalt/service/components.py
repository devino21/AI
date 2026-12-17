"""Discover stable Basalt releases and switch validated local runtimes and models."""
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
from urllib.request import ProxyHandler, Request, build_opener, urlopen

BASE = Path.home() / ".local/share/omabasalt"
ENGINE = Path.home() / ".local/share/basalt"
PREFS = BASE / "components.json"
UPSTREAM = "jesdga95/basalt"
VERSION = re.compile(r"(?:0|[1-9][0-9]{0,8})(?:\.(?:0|[1-9][0-9]{0,8})){2}")
MINIMUM = (0, 7, 3)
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


def local_versions():
    versions = (p.name.removeprefix("basalt-v").removesuffix("-linux-x64")
                for p in ENGINE.glob("basalt-v*-linux-x64"))
    return sorted((v for v in versions if number(v) >= MINIMUM and available(v)), key=number, reverse=True)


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
                previous=previous(current, local), runtimeReady=available(current))


def github(suffix):
    with urlopen(f"https://api.github.com/repos/{UPSTREAM}/releases{suffix}", timeout=15) as response:
        return json.load(response)


def release_info(entry):
    if not isinstance(entry, dict) or entry.get("draft") is not False or entry.get("prerelease") is not False:
        return None
    tag = entry.get("tag_name")
    if not isinstance(tag, str) or not tag.startswith("v") or number(tag[1:]) < MINIMUM:
        return None
    version = tag[1:]
    name = root(version).name + ".tar.gz"
    assets = [a for a in (entry.get("assets") or []) if isinstance(a, dict) and a.get("name") == name]
    digest = assets[0].get("digest") if len(assets) == 1 else None
    if isinstance(digest, str) and re.fullmatch("sha256:[0-9a-fA-F]{64}", digest):
        return version, digest[7:].lower()
    return version, None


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
    write_json(BASE / "releases.json", {v: bool(sha) for v, sha in releases.items()})
    versions = sorted(releases, key=number, reverse=True)
    print("Stable releases: " + ", ".join(v if releases[v] else v + " (unavailable)" for v in versions))
    latest = versions[0]
    status = "" if releases[latest] else " (missing Linux x64 archive or SHA-256)"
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
    # Exercise our real router and activity hooks without loading weights or changing dictation.
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    cmd = [path / ".venv/bin/python", Path(__file__).with_name("desk_server.py"), "127.0.0.1",
           "--mock-engine", "--host", "127.0.0.1", "--port", str(port)]
    http = build_opener(ProxyHandler({}))
    with sp.Popen(cmd, cwd=path, env=env, stdout=sp.DEVNULL) as proc:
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


def install(version, digest=None):
    target = root(version)
    if target.exists():
        validate(target, version)
        return
    if not digest:
        info = release_info(github(f"/tags/v{version}"))
        if not info or info[0] != version or not info[1]:
            raise RuntimeError("No stable Linux x64 release with a SHA-256 checksum for this version.")
        digest = info[1]
    ENGINE.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=ENGINE, prefix=".upgrade-") as tmp:
        archive = Path(tmp) / "engine.tar.gz"
        path = Path(tmp) / target.name
        url = f"https://github.com/{UPSTREAM}/releases/download/v{version}/{target.name}.tar.gz"
        print(f"Downloading Basalt {version}…", flush=True)
        sp.run(["curl", "-fsSL", "--proto", "=https", "--retry", "3", "--max-time", "300",
                "-o", archive, url], check=True)
        with archive.open("rb") as stream:
            if hashlib.file_digest(stream, "sha256").hexdigest() != digest:
                raise RuntimeError("Runtime checksum mismatch. Current installation kept.")
        print("Verified SHA-256. Installing Python and CUDA dependencies…", flush=True)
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


def change(command, version=None):
    BASE.mkdir(parents=True, exist_ok=True)
    with (BASE / "components.lock").open("w") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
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
            digest = None
            if command == "runtime-upgrade":
                version, digest = check_latest()
                if available(current) and number(version) <= number(current):
                    print(f"Basalt {current} is already up to date.")
                    return
                if not digest:
                    raise RuntimeError("Latest release lacks a Linux x64 archive or SHA-256 checksum.")
            elif command == "runtime-rollback":
                if not prior:
                    raise RuntimeError("No previous runtime installed.")
                version = prior
            elif command != "runtime-install":
                raise ValueError("Unknown component command")
            if command == "runtime-rollback":
                validate(root(version), version)
            else:
                install(version, digest)
            if current != version and available(current):
                prior = current
            selected["runtime"] = version
        require_stopped()
        write_json(PREFS, dict(selected, previous=prior if prior != selected["runtime"] else ""))
        runtime = f"Basalt {selected['runtime']}" if selected["runtime"] else "No runtime installed"
        print(f"{runtime}  ·  {MODELS[selected['pack']]['name']}", flush=True)
