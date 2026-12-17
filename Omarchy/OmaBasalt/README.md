# <img src="share/omabasalt.svg" width="40" alt="" align="top"> OmaBasalt 3.0

Run a local Qwen server from the [Omarchy](https://omarchy.org/) desktop. OmaBasalt starts [Basalt](https://github.com/jesdga95/basalt), opens its browser chat, and shows memory use, generation speed and which client is using the model. Stop the server when you want the GPU back.

> [!IMPORTANT]
> **You need a separate model download.** New installations default to **SC117 Qwen4 NVFP4 (34.4 GB)**. You can also use an existing OBLITERATUS pack. This repository contains the manager and its service scripts. Install the [Basalt runtime](#2-install-the-basalt-runtime) and [download or reuse the model](#3-get-the-model) before starting a server.

> [!WARNING]
> **Starting the server moves Superwhisper dictation to Cloud.** The language model runs locally. Anything you dictate through Superwhisper while Cloud is active goes over the internet. Managed startup requires a working Superwhisper account with Cloud access. Opening the desktop app alone leaves dictation unchanged.

[Install](#installation) · [Model download](#3-get-the-model) · [First chat](#first-chat) · [Agent checklist](#agent-checklist) · [Screenshots](#screenshots) · [Troubleshooting](#troubleshooting)

![A guided OmaBasalt session through Engine, Sampling and Service settings, model loading, chat, live generation, request history and shutdown](docs/walkthrough.gif)

_The walkthrough and screenshots use the real Qt interface with sample logs, clients and performance data. Loading times are compressed. [View the dashboard as a still image](preview.png)._

## Before downloading anything

| Check | What this build expects |
| --- | --- |
| Desktop | Omarchy on x86-64 Linux, a CPU with AVX2, a graphical user session and a working systemd user manager |
| GPU | NVIDIA Blackwell with compute capability **12.0** (`sm_120`) and a CUDA 13 compatible driver. Check the [v0.8.0 platform requirements](https://github.com/jesdga95/basalt/blob/v0.8.0/docs/platforms.md#release-archives) before downloading weights. |
| Memory | Basalt can use system RAM for weights that exceed VRAM. Context size and parallel requests affect memory use. A 16 GiB RTX 5070 Ti with 64 GiB RAM is one example configuration. |
| Disk | Plan for **40 GiB free** on a local SSD for a fresh install. The downloader checks for the remaining model bytes plus 2 GiB. Allow extra room for any backup copies. |
| Dictation | [Superwhisper](https://superwhisper.com/) for Linux, signed in and idle, with its CLI at `/usr/bin/superwhisper` and Cloud available |
| Tools | Git, CMake 3.21+, C++17, Qt 6, Python 3.12+, uv, curl, tar, systemd, NVIDIA utilities and iproute2. The UI uses Adwaita and Font Awesome 7 Free. |

Run these checks as the **desktop user**. The first two commands should report `x86_64` and `avx2`. Check GPU 0, the default device used by this manager.

```bash
uname -m
grep -m1 -ow avx2 /proc/cpuinfo
nvidia-smi --query-gpu=index,name,compute_cap,driver_version,memory.total --format=csv
free -h
df -h "$HOME"
systemctl --user is-active graphical-session.target
/usr/bin/superwhisper models show | jq '{processing, cloud_available: .credentials.available}'
```

If this machine has a different GPU architecture, check [upstream Basalt](https://github.com/jesdga95/basalt/tree/v0.8.0) for supported platforms first. This desktop integration targets the Linux x64 archive and its exact directory layout.

## Installation

Use Bash. Run the build, runtime setup and model download under the account that will run the app. Only system package installation needs root. If you already have the AI repository, go straight to `Omarchy/OmaBasalt`.

### 1. Build and install the desktop app

On an up-to-date Omarchy system, install any missing build tools and dependencies. Set up the NVIDIA driver and Superwhisper separately before running a server.

```bash
sudo pacman -S --needed base-devel cmake git qt6-base qt6-declarative qt6-svg qt6-wayland \
  python uv curl jq iproute2 libnotify adwaita-fonts woff2-font-awesome
```

To check out just this application from the AI repository, start in a directory where `AI` does not already exist.

```bash
git clone --filter=blob:none --sparse https://github.com/devino21/AI.git
cd AI
git sparse-checkout set Omarchy/OmaBasalt
cd Omarchy/OmaBasalt
```

Start in the OmaBasalt 3.0 source directory containing `CMakeLists.txt` and `service/components.py`. Stop any active session before updating the installed service scripts.

Build and run both test suites, then install the desktop entry, icon, commands and recovery unit.

```bash
(
  set -eu
  export OMABASALT_BUILD_DIR="${XDG_CACHE_HOME:-$HOME/.cache}/omabasalt/build"
  bash bin/test
  cmake --install "$OMABASALT_BUILD_DIR" --prefix "$HOME/.local"
  systemctl --user daemon-reload
  systemctl --user enable omabasalt-restore.service
)
export PATH="$HOME/.local/bin:$PATH"
omabasalt --version
```

Keep `~/.local/bin` on your PATH. The helper and desktop app expect this install prefix. Tests run offscreen and need no model. The recovery unit retries an interrupted dictation restore at login. It does not start inference at login.

### 2. Install the Basalt runtime

Open **Settings → Runtime** with **Ctrl + 4**. Select **Check GitHub** to refresh the list of [Basalt releases](https://github.com/jesdga95/basalt/releases). Checking is safe while the server runs. It only updates the list. OmaBasalt remembers the last successful check and makes no background update requests.

1. Choose a version from the list, newest first. **Release notes** opens its GitHub page. OmaBasalt lists stable `vX.Y.Z` tags from 0.7.3 onward and skips drafts and prereleases. There is no upper version limit.
2. Stop the server and choose **Install** for a new download or **Use** for an installed version. The app keeps each runtime under `~/.local/share/basalt/basalt-vX.Y.Z-linux-x64/`. Model downloads are separate.
3. After switching, start the server and test a prompt. If a release has trouble with your model or settings, stop the server and choose **Roll back**. This rechecks the previous local version and switches back without a download. Runtime changes preserve your model selection, weights and inference settings.

For a fresh installation or an upgrade from the terminal, run these commands as your desktop user. Run the upgrade only when the server is stopped.

```bash
omabasalt-server runtime-check
omabasalt-server runtime-upgrade
omabasalt-server --version
```

| Command | Behavior |
| --- | --- |
| `omabasalt-server runtime-check` | Lists stable releases and flags unavailable downloads. |
| `omabasalt-server runtime-upgrade` | Queries GitHub again and targets the highest stable version. An equal or newer installed selection stays in place. |
| `omabasalt-server runtime-install 0.8.0` | Selects an exact version. Replace `0.8.0` with a listed version to upgrade or downgrade. An existing local copy works offline. |
| `omabasalt-server runtime-rollback` | Returns to the runtime selected before the last switch. On older installations with no history, the closest older installed version is offered. |

**What gets verified?** The [installer](service/components.py) requires an official `basalt-vX.Y.Z-linux-x64.tar.gz` asset and checks the download against the SHA-256 supplied by GitHub for that asset. It fetches release metadata for each download. The cached list in `~/.local/share/omabasalt/releases.json` is only for display. This verifies file integrity and relies on the upstream publisher and GitHub for authenticity.

OmaBasalt stages new files separately. It uses uv to set up the release’s locked Python dependencies or legacy requirements and CUDA 13 libraries. It checks the binary version, runs `basalt doctor --quiet` on 0.8.0 and later, and exercises a one-token mock completion and the activity API on loopback. This check leaves dictation alone and does not load a model. It cannot guarantee real inference with every future release. A failed download, checksum or compatibility check keeps the current runtime selected.

![Runtime settings showing the active Basalt version, rollback option and model selection](docs/runtime.png)

### 3. Get the model

The default pack for a fresh installation is listed below. Review the [publisher’s model card](https://huggingface.co/SC117/Qwen4-35B-A3B-abliterated-Basalt) and terms before using it. This is the community SC117 abliterated variant of Qwen4.

| Property | Required value |
| --- | --- |
| Source | [Pinned Hugging Face file](https://huggingface.co/SC117/Qwen4-35B-A3B-abliterated-Basalt/blob/d058455920332244d3c82aafba8640d805dbbeef/Qwen4-35B-A3B-abliterated-NVFP4.basalt) |
| Directory | `~/.local/share/basalt/models/` |
| Filename | `Qwen4-35B-A3B-abliterated-NVFP4.basalt` |
| Size | 34,384,266,513 bytes (34.4 GB) |
| SHA-256 | `75c5399dafda59944137ffc470882b0e9fb006957697ee32deadefb84ed36edf` |

**Fresh download or resume**

```bash
omabasalt-server download
```

This command only downloads the model. You can interrupt it with **Ctrl+C** and run it again to resume the `.part` file. The helper verifies SHA-256 before moving the file into place. A failed checksum leaves a `.bad` file for inspection. The [model catalog](service/components.py) pins the URL, byte count and hash.

**Upgrading from OBLITERATUS?** If that is your only model, the manager keeps it available on upgrade. To switch after downloading SC117, stop the server, then choose **Settings → Runtime → SC117 → Use model** or run `omabasalt-server use-sc117`. The previous pack stays on disk. Use `omabasalt-server use-obliteratus` to switch back. To get a fresh copy of the [original pack](https://huggingface.co/geoffsym/OBLITERATUS_Qwen4-35B-A3B-OBLITERATED-basalt), use `omabasalt-server download obliteratus`. Each pack needs another 34.4 GB.

**Already have the pack?** Use the exact path above. For a manual download, create the directory with `mkdir -p ~/.local/share/basalt/models`, open the pinned file link, select **Download** and place the file in that directory. Keep the original filename. A browser may append a duplicate suffix. Check for that before downloading another copy.

**Verify any existing or manually supplied file.** The download command skips a final file that already exists. The status field `installed` checks the file size only. If the checksum fails, move the file aside before retrying. A complete checksum read can take a while.

```bash
model="$HOME/.local/share/basalt/models/Qwen4-35B-A3B-abliterated-NVFP4.basalt"
printf '%s  %s\n' 75c5399dafda59944137ffc470882b0e9fb006957697ee32deadefb84ed36edf "$model" | sha256sum -c -
omabasalt status --json | jq '{installed, state, ready, sw, recovery}'
```

Expect `OK` and `installed: true`. Before the first start, `state: "inactive"` and `ready: false` are normal.

<details>
<summary>Can I use another model or reuse a pack on another disk?</summary>

For an identical verified file on a different local disk, copy the file to the models directory above. Prefer a regular file at the expected path. Use the exact filename for the selected pack.

For a different compatible Basalt pack, see the [upstream model guides](https://github.com/jesdga95/basalt/tree/v0.8.0/docs/models). Run it as a foreground session with `omabasalt-server /absolute/path/to/other.basalt`. This still switches dictation to Cloud. Stop it with **Ctrl+C**. Other packs use a separate launch path with their own defaults. The desktop model label, settings and history are designed for the two catalog packs. Renaming a GGUF, a Safetensors file or another pack cannot convert it.

</details>

## First chat

1. Press **Super + Space**, search for **OmaBasalt** and open it. A fresh installation shows [Stopped](docs/start.png). Opening the window reconnects to a session if one exists.
2. Check **Settings → Service**. Leave **Listen address** at `127.0.0.1` for local use. You can also set **Stop when idle** here.
3. Finish any dictation, then choose **Start server**. Watch the service log while the pack loads. **Open chat** becomes available when the model is ready.
4. Select **Open chat** and try a short prompt such as “Name three moons of Jupiter.” Return to the dashboard to see tokens per second, memory use and the active client. **History** shows the last 12 completions.
5. Select **Stop server** to free model memory and restore the previous local dictation mode. Check the Superwhisper tile. Closing the browser alone leaves the server running.

When closing the manager, **Keep running** leaves the model loaded and Superwhisper in Cloud mode. **Stop & close** shuts down the managed session. Unloading a previously loaded model from the browser or reaching the configured idle timeout also ends the session.

## Agent checklist

A desktop installation, a verified model and a responding server are three separate milestones. Use this checklist when installing on someone else's machine.

- [ ] Identify the desktop account, GPU, driver, available disk and current Superwhisper mode. Report incompatible hardware before fetching large files. Never include credentials in a report.
- [ ] Check for a running session with `omabasalt status --json` if the app is installed. Preserve existing settings and leave an existing session alone.
- [ ] Build and run both test suites. Confirm `omabasalt --version`, `omabasalt-server --version`, `omabasalt-server runtime-check` and `systemctl --user is-enabled omabasalt-restore.service`.
- [ ] Look for the exact pack first. Validate its SHA-256. If absent, account for the 34.4 GB transfer and use the [model download instructions](#3-get-the-model). Report a missing or corrupt model explicitly.
- [ ] Keep loopback access unless the user requests LAN access. Start a test session only when the user wants it and understands the Cloud dictation change.
- [ ] For a live test, wait for `ready: true`, run the API check below, then stop only the session you started unless the user wants it left running. Verify `recovery: false` and the expected dictation mode.
- [ ] Report what was installed, the model verification result, whether a live response was tested, and the final service and dictation state.

### Terminal and API

| Command | Effect |
| --- | --- |
| `omabasalt` | Open the manager |
| `omabasalt status --json` | Inspect the session without starting it |
| `omabasalt start` | Request a background start and switch dictation to Cloud |
| `omabasalt restart` | Apply saved options to a new session |
| `omabasalt stop` | Stop the managed session and run the restore hook |
| `omabasalt-server download` | Fetch or resume SC117 |
| `omabasalt-server restore` | Retry a pending restore while the server is stopped |
| `omabasalt-server` | Run a foreground session tied to the terminal |

`active` means the service is running. Wait for `ready: true` before sending a request. The default browser address is `http://127.0.0.1:8080/`. Click the dashboard footer to copy the OpenAI-compatible base URL with `/v1`. Adjust the port if you changed it.

```bash
omabasalt status --json | jq '{state, installed, ready, percent, port, sw, recovery}'
base=http://127.0.0.1:8080
curl -fsS "$base/health" | jq '{service, loaded}'
curl -fsS "$base/v1/models" | jq '.data[].id'
```

Once the model is loaded, send a short local request. The SC117 alias below is the default. When switching models, update clients to use the alias from `/v1/models`. The original OBLITERATUS pack still uses `qwen4-35b-a3b-obliterated`.

```bash
curl --fail-with-body -sS http://127.0.0.1:8080/v1/chat/completions \
  -H 'Content-Type: application/json' \
  -d '{"model":"qwen4-35b-a3b-sc117","messages":[{"role":"user","content":"Name three moons of Jupiter."}],"stream":false}' \
  | jq '.choices[0].message.content'
```

## Screenshots

Click any image to inspect the full-size capture.

| [Dashboard](preview.png) | [Request history](docs/history.png) |
| --- | --- |
| [![Running model with memory gauges, generation graph and service log](preview.png)](preview.png) | [![Recent requests with client, endpoint, token counts and decode speed](docs/history.png)](docs/history.png) |
| Follow the last minute of generation and see the active source and queue depth. | Compare completed requests without storing prompts in the desktop tracker. |

| [Engine](docs/engine.png) | [Sampling](docs/sampling.png) |
| --- | --- |
| [![Engine settings for context, cache, memory and concurrency](docs/engine.png)](docs/engine.png) | [![Reasoning, temperature and token sampling controls](docs/sampling.png)](docs/sampling.png) |
| Tune the context window, cache precision, memory reserves and parallel requests. | Set reasoning effort, temperature, Top P, Min P, Top K and penalties. |

| [Service](docs/service.png) | [Stopped](docs/start.png) |
| --- | --- |
| [![Local address, port, idle timer, browser preference and dictation recovery](docs/service.png)](docs/service.png) | [![Stopped server with the model available and local dictation restored](docs/start.png)](docs/start.png) |
| Change the port, set an idle timeout or open chat automatically. | Start a new session or check memory use before loading the model. |

**Runtime and model choices** are saved in `~/.local/share/omabasalt/components.json` immediately. **Settings** are saved in `~/.local/share/omabasalt/desk.json`. Use **Save** for the next start or **Save & restart** to apply changes to a running session. The [option schema](service/options.json) lists defaults and allowed values. Runtime files and model weights live separately in `~/.local/share/basalt/`.

**Monitoring** shows system-wide hardware usage. The chart displays aggregate generation speed. Scroll up in the log to pause, then choose **Follow** to resume. Clearing the view leaves the system journal intact. Request history lives in memory for the managed server's lifetime. Basalt's web console has a separate request monitor.

### Network access

Loopback is the default. **Settings → Service → Listen address → 0.0.0.0 · LAN** binds all interfaces. The [server adapter](service/desk_server.py) allows direct clients from the specific **192.168.68.0/22** subnet configured in this build. It does not discover your network or change firewall rules.

LAN clients can run inference over plain HTTP without an API key. Only use this on a trusted network with matching firewall restrictions. Avoid public port forwarding. A local reverse proxy can make remote users appear local to the adapter. If the subnet is wrong for your environment, keep loopback selected.

### Keyboard shortcuts

| Keys | Action |
| --- | --- |
| **Ctrl + Enter** / **Ctrl + R** / **Ctrl + O** | Start or stop / restart / open chat |
| **Ctrl + ,** | Toggle settings |
| **Ctrl + 1** / **Ctrl + 2** / **Ctrl + 3** / **Ctrl + 4** | Engine, Sampling, Service, Runtime |
| **Ctrl + S** | Save settings |
| **Ctrl + Z** / **Ctrl + Shift + Z** | Undo / redo edits |
| **Ctrl + M** | Show request history |
| **Ctrl + F** / **Ctrl + L** | Filter / expand the log |
| **F1** or **Ctrl + ?** | Show shortcuts |
| **Ctrl + Q** or **Ctrl + W** | Close the window |

## Troubleshooting

| Symptom | What to check |
| --- | --- |
| Model missing or incomplete | Verify the filename, directory, size and checksum in [step 3](#3-get-the-model). A `.part` file can resume. Move an invalid final file aside before retrying. |
| Release unavailable | Check GitHub for the Linux x64 archive and SHA-256. Select an earlier release if either is missing. |
| GitHub check failed | Check connectivity and try again later if GitHub rate-limited the request. Locally installed versions and rollback remain available. |
| Runtime validation failed | Inspect the log. A future release may change its package layout, CUDA requirements or server API. Keep the working release or choose a compatible version. |
| Model hash mismatch | Keep the failed file separate. Confirm the pinned revision and available space, then repeat the download. Never run a file with a failed hash. |
| Missing CUDA library or Python module | Check the exact runtime directory and its `.venv`. Check `omabasalt-server --version` and, on 0.8.0 or later, `omabasalt-server doctor`. The CUDA libraries belong under `nvidia/cu13/lib` in that environment. |
| Server starts but never becomes ready | Check the log and GPU driver. Try an 8,192-token context and one parallel request. Close other GPU-heavy applications or use **Reset defaults** and save. |
| Address already in use | Check `ss -ltnp` for the configured port. Choose a different port under **Service** and update clients. |
| Superwhisper busy or Cloud unavailable | Finish dictating and verify sign-in, Cloud access and service readiness. The managed server requires this integration. |
| Dictation stays in Cloud after stopping | If the previous mode was local, check `recovery` and choose **Settings → Service → Retry restore**. Keep `~/.local/share/omabasalt/restore-mode` intact until recovery succeeds. |
| CMake references another checkout | Choose a fresh local `OMABASALT_BUILD_DIR` and use it for both `bash bin/test` and `cmake --install`. |

Inspect the user services locally. Review logs for private information before sharing them.

```bash
journalctl --user -u omabasalt-session.service -n 80 --no-pager
journalctl --user -u omabasalt-restore.service -n 40 --no-pager
```

## Project files and licensing

- [Qt Quick interface](src/Main.qml) and [desktop backend](src/backend.cpp)
- [Model downloader and session manager](service/omabasalt-server), [request tracking](service/desk_server.py) and [recovery unit](service/omabasalt-restore.service)
- [Tests](tests/) and [CMake install rules](CMakeLists.txt)

OmaBasalt is distributed under the [MIT license](LICENSE). The Basalt engine, model weights, CUDA libraries and Superwhisper are distributed separately under their respective terms.
