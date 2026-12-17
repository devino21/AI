"""Desktop integration for the managed single-model Basalt 0.7.3 server."""

from collections import deque
from ipaddress import ip_address, ip_network
from pathlib import Path
import re
import runpy
import socket
import subprocess
import sys
import threading

GENERATE = {
    "/v1/chat/completions", "/v1/completions", "/v1/responses", "/v1/messages",
    "/api/v1/generate", "/api/extra/generate/stream",
}
LAN_POST = GENERATE | {
    "/tokenize", "/detokenize", "/apply-template", "/api/extra/tokencount", "/v1/messages/count_tokens",
}
LAN_GET = {
    "", "/health", "/api/health", "/v1/models", "/models", "/api/extra/version",
    "/api/state/stream", "/metrics",
}


def source(address, destination):
    ip, port = address
    result = {"peer": ip, "source": ip}
    if not ip_address(ip).is_loopback:
        return result
    result["source"] = socket.gethostname()
    # Match the client end of this connection, never an unrelated idle browser.
    try:
        out = subprocess.check_output(
            ["/usr/bin/ss", "-Htnp", "state", "established",
             f"( src {ip}:{port} and dst {destination[0]}:{destination[1]} )"],
            timeout=0.2, stderr=subprocess.DEVNULL,
        )
        match = re.search(rb'users:\(\("([a-zA-Z0-9_. +:-]{1,64})"', out)
        if match:
            result["source"] += " · " + match[1].decode()
    except (OSError, subprocess.SubprocessError):
        pass
    return result


def active_peers(states, slots, peers):
    # A worker waiting for an engine slot is also marked busy. Match the exact
    # start value copied by Basalt into each slot, including after preemption.
    running = {slot["started"] for slot in slots if slot["is_processing"]}
    return [peers.get(s.get("thread"), {}) for s in states
            if s.get("busy") and s.get("started") in running]


def install(network):
    # Import from the pinned runtime. Keep its files and ordinary CLI untouched.
    from serve import handler, service

    original = handler.make_handler
    peers = {}
    lock = threading.Lock()
    recent = deque(maxlen=12)

    class DeskService(service.Service):
        def _note_best(self, row):
            # Both generation paths call this on the serving thread under status_lock.
            record = {k: row.get(k) for k in (
                "time", "path", "prompt_tokens", "output_tokens", "decode_tok_s", "duration_s",
            )}
            with lock:
                record.update(peers.get(threading.get_ident(), {}))
                recent.appendleft(record)
            super()._note_best(row)

    def make_handler(router):
        class DeskHandler(original(router)):
            def setup(self):
                super().setup()
                self.local = ip_address(self.client_address[0]).is_loopback

            def parse_request(self):
                if not super().parse_request():
                    return False
                if self.local:
                    return True
                route = handler.request_path(self.path)
                if self.command == "GET" and (
                    route in LAN_GET or route.startswith(("/web/", "/fonts/", "/v1/models/", "/models/"))
                ):
                    return True
                if self.command == "POST" and route in LAN_POST:
                    return True
                if self.command == "OPTIONS" and route in LAN_POST:
                    return True
                self.send_error(403, "Local access only")
                return False

            def do_POST(self):
                route = handler.request_path(self.path)
                if route not in GENERATE:
                    return super().do_POST()
                identity = source(self.client_address, self.connection.getsockname())
                thread = threading.get_ident()
                with lock:
                    peers[thread] = identity
                try:
                    return super().do_POST()
                finally:
                    with lock:
                        peers.pop(thread, None)

            def do_GET(self):
                if handler.request_path(self.path) != "/desk/activity":
                    return super().do_GET()
                if not self._authorized() or not self.local:
                    return
                if not router.services:
                    return self._json(503, {"error": "starting"})
                svc = router.shown()
                data = router.metrics(svc, include_slots=True)
                with svc.status_lock, lock:
                    states = [s for s, _ in svc.live_reqs.values()] or [svc.status]
                    clients = active_peers(states, data["slots"], peers)
                    requests = list(recent)
                live = data["live"]
                return self._json(200, dict(
                    clients=clients, requests=requests, queued=live["queued"],
                    rate=live["tok_s"] if clients else None,
                    series=data["history"].get("tok_s", [])[-60:],
                ), {"Cache-Control": "no-store"})

        return DeskHandler

    class DeskServer(handler.Server):
        def verify_request(self, request, address):
            peer = ip_address(address[0])
            return (peer.is_loopback or peer in network) and super().verify_request(request, address)

    handler.Server = DeskServer
    handler.make_handler = make_handler
    service.Service = DeskService


if __name__ == "__main__":
    runtime = Path.cwd()
    sys.path[:0] = [str(runtime), str(runtime / "tools")]
    install(ip_network(sys.argv.pop(1)))
    runpy.run_module("serve.server", run_name="__main__")
