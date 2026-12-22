"""Show which programs use GPU memory, and end one of them on request."""

import contextlib
import json
import os
from pathlib import Path
import re
import select
import signal
import subprocess as sp
import time
from xml.etree import ElementTree

PROC = Path("/proc")
SERVER = "omabasalt-session.service"
GRACE = 10  # Seconds a program gets to close by itself.
# Ending one of these takes the session, the bar or every X11 window along.
DESKTOP = {"Hyprland", "Xwayland", "quickshell"}
# These run programs of other names, so their own name and folder say little.
RUNTIMES = ("python", "node", "electron", "java", "wine")
NOTES = {
    "server": "the OmaBasalt server, ends with omabasalt-server stop",
    "app": "the OmaBasalt window",
    "desktop": "part of the desktop",
    "foreign": "runs as another user",
    "superwhisper": "vram-kill only unloads its models",
}


class Process:
    def __init__(self, pid):
        folder = PROC / str(pid)
        name, rest = (folder / "stat").read_text(errors="replace").split("(", 1)[1].rsplit(")", 1)
        fields = rest.split()
        self.pid, self.parent, self.started = pid, int(fields[1]), int(fields[19])
        self.owner = int(re.search(r"^Uid:\s+(\d+)", (folder / "status").read_text(errors="replace"), re.M)[1])
        self.units = (folder / "cgroup").read_text(errors="replace").strip().split("/")
        self.command = plain((folder / "cmdline").read_bytes().decode(errors="replace"))
        self.exe = None
        with contextlib.suppress(OSError):
            self.exe = Path(os.readlink(folder / "exe").removesuffix(" (deleted)"))
        # The kernel's own name stops at 15 characters.
        self.name = plain(self.exe.name if self.exe and not self.exe.name.startswith(RUNTIMES) else name)


def plain(text):
    """One printable line. Programs and web pages choose their own names and titles."""
    return " ".join("".join(c if c.isprintable() else " " for c in text).split())


def process(pid):
    """A running process, or None once it is gone."""
    try:
        return Process(pid)
    except (OSError, IndexError, TypeError, ValueError):
        return None


def together(child, parent):
    """Whether both belong to one application, which would only start the child again."""
    if parent.owner != child.owner or not child.exe or not parent.exe:
        return False
    if "--type=" in child.command:  # A helper of a browser or an Electron app.
        return child.exe == parent.exe
    # Unrelated programs share folders like /usr/bin. An application can have /opt/name/bin to itself.
    folder = child.exe.parent
    own = folder.name not in ("bin", "sbin", "lib", "libexec") or folder.parts[1] == "opt"
    return own and folder == parent.exe.parent and not child.exe.name.startswith(RUNTIMES)


def program(member):
    """The main process of the application."""
    while (parent := process(member.parent)) and together(member, parent):
        member = parent
    return member


def kind(main):
    if SERVER in main.units and main.name.startswith(("basalt", "python")):
        return "server"
    if main.owner != os.getuid():
        return "foreign"
    if main.name in DESKTOP:
        return "desktop"
    return {"omabasalt": "app", "superwhisper": "superwhisper"}.get(main.name, "program")


def titles():
    """Window titles by program. They tell two terminals apart."""
    found = {}
    with contextlib.suppress(OSError, sp.SubprocessError, ValueError, KeyError, TypeError):
        for window in json.loads(sp.check_output(["hyprctl", "clients", "-j"], timeout=1, stderr=sp.DEVNULL)):
            owner = process(window["pid"])
            if owner and (title := plain(window["title"])):
                found.setdefault(program(owner).pid, []).append(title)
    return found


def card():
    try:
        report = ElementTree.fromstring(sp.check_output(["nvidia-smi", "-i", "0", "-q", "-x"], timeout=5))
        found = report.find("gpu")
        if found is None:
            raise ValueError("no GPU in its answer")
        return found
    except (OSError, sp.SubprocessError, ElementTree.ParseError, ValueError) as error:
        raise RuntimeError(f"Could not read GPU memory: {error}") from error


def mib(text):
    number = (text or "").split(" ")[0]
    return int(number) if number.isdigit() else 0


def usage():
    """The card's memory in MiB, and the programs that use it with the biggest first."""
    gpu = card()
    found = {}
    for entry in gpu.iterfind("processes/process_info"):
        member = process(int(entry.findtext("pid")))
        if member:
            main = program(member)
            row = found.setdefault(main.pid, dict(main=main, members=[], memory=0))
            row["members"].append(member)
            row["memory"] += mib(entry.findtext("used_memory"))
    memory = {name: mib(gpu.findtext(f"fb_memory_usage/{name}")) for name in ("used", "free", "total")}
    return memory, sorted(found.values(), key=lambda row: -row["memory"])


def show(as_json):
    memory, rows = usage()
    windows = titles()
    programs = [
        dict(
            key=f"{row['main'].pid}:{row['main'].started}",
            pid=row["main"].pid,
            name="Basalt" if kind(row["main"]) == "server" else row["main"].name,
            detail=" · ".join(windows.get(row["main"].pid, [])) or row["main"].command,
            memory=row["memory"],
            kind=kind(row["main"]),
        )
        for row in rows
    ]
    if as_json:
        print(json.dumps(dict(**memory, programs=programs)))
        return
    print("GPU memory: {used:.1f} of {total:.1f} GiB in use, {free:.1f} GiB free\n".format(
        **{name: size / 1024 for name, size in memory.items()}))
    print("     PID     MiB  Program")
    for row in programs:
        note = NOTES.get(row["kind"], row["detail"])
        print(f"{row['pid']:>8}  {row['memory']:>6}  {row['name']:<20}  {note}"[:150].rstrip())
    print("\nEnd a program with omabasalt-server vram-kill PID. Unsaved work in it is lost.")


def service(main):
    """The user service this process runs, if any. systemd could start it again after a plain kill."""
    for unit in main.units:
        if unit.endswith(".service") and not unit.startswith("user@"):
            pid = sp.run(["systemctl", "--user", "show", "-P", "MainPID", "--", unit],
                         capture_output=True, text=True, timeout=4).stdout.strip()
            if pid == str(main.pid):
                return unit
    return None


def running(watched, seconds):
    """The processes that are still there after waiting this long."""
    until = time.monotonic() + seconds
    while watched and (left := until - time.monotonic()) > 0:
        gone = select.select(watched, [], [], left)[0]
        watched = [one for one in watched if one not in gone]
    return watched


def send(one, number):
    with contextlib.suppress(ProcessLookupError):
        signal.pidfd_send_signal(one.fileno(), number)


def unload_superwhisper():
    # With its offload on, the server can't start without Superwhisper. So it only gives up its memory.
    result = sp.run(["/usr/bin/superwhisper", "models", "unload"], capture_output=True, text=True, timeout=30)
    if result.returncode:
        raise RuntimeError(plain(result.stderr) or "Superwhisper could not unload its models.")
    print("Superwhisper unloaded its models.")


def end(target):
    """End a program from the list, by its PID or its key. The key never matches a later process."""
    pid, _, started = target.partition(":")
    for row in usage()[1]:
        main = row["main"]
        if str(main.pid) == pid and started in ("", str(main.started)):
            break
    else:
        raise RuntimeError("This program no longer uses GPU memory.")
    what = kind(main)
    if what == "superwhisper":
        return unload_superwhisper()
    if what != "program":
        raise RuntimeError(f"{main.name} stays: {NOTES[what]}.")
    unit = service(main)
    with contextlib.ExitStack() as stack:
        watched = []
        for one in {one.pid: one for one in (main, *row["members"])}.values():
            with contextlib.suppress(ProcessLookupError):
                handle = stack.enter_context(os.fdopen(os.pidfd_open(one.pid), "rb", buffering=0))
                # The handle stays with this process, so check once that it is still the listed one.
                if (now := process(one.pid)) and now.started == one.started:
                    watched.append(handle)
        if unit:
            sp.run(["systemctl", "--user", "stop", "--", unit], check=True)
        elif watched:
            # The main process comes first and takes its helpers along.
            send(watched[0], signal.SIGTERM)
        for one in (stubborn := running(watched, GRACE)):
            send(one, signal.SIGKILL)
        if running(stubborn, 5):
            raise RuntimeError(f"{main.name} did not close.")
    print(f"{main.name} closed.")
