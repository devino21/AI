<p align="center">
  <img src="share/omabasalt.svg" width="72" height="72" alt="">
</p>

<h1 align="center">OmaBasalt 3.3</h1>

<p align="center">
  Run Qwen4 on your <a href="https://omarchy.org/">Omarchy</a> desktop with <a href="https://github.com/jesdga95/basalt">Basalt</a>.<br>
  Check GPU memory, chat in your browser and see which app is using the model.
</p>

<p align="center">
  <a href="#installation">Install</a> ·
  <a href="#3-get-the-model">Get the model</a> ·
  <a href="#first-chat">First chat</a> ·
  <a href="#terminal-and-api">CLI and API</a> ·
  <a href="#screenshots">Screenshots</a> ·
  <a href="#troubleshooting">Troubleshooting</a>
</p>

![OmaBasalt checks the selected model and GPU memory, starts Qwen, opens Basalt Chat, tracks a reply in History and stops the server.](docs/walkthrough.gif)

<p align="center">
  <a href="docs/walkthrough.gif">Watch the 33-second tour</a> ·
  <a href="preview.png">View the dashboard</a> ·
  <a href="#keyboard-shortcuts">Keyboard shortcuts</a> ·
  <a href="#agent-checklist">Agent checklist</a>
</p>

The tour uses the real desktop app and Basalt web console with a scripted reply, sample activity and shorter loading times. Actual speeds depend on your hardware and settings.

> [!WARNING]
> **Check Settings → Service before starting your first server.** By default, any device that can reach this computer can use the server without a key. The tour uses `127.0.0.1` for [local access only](#network-access).
>
> Qwen runs locally. **Superwhisper offload** is on by default, so dictation goes to Superwhisper Cloud while the server runs. [Disable this option](#superwhisper-offload) to keep dictation local or run without Superwhisper. Opening the manager alone leaves dictation unchanged.

## Installation

Install the desktop app, the Basalt runtime and a model pack separately. The default **SC117 Qwen4 NVFP4** pack is a **34.4 GB** download. Already have all three? Skip to [First chat](#first-chat).

### Before downloading anything

This guide targets **Omarchy on x86-64 with AVX2** and an **NVIDIA Blackwell GPU** with compute capability **12.0** (`sm_120`). The [Basalt 0.8.0 Linux x64 build](https://github.com/jesdga95/basalt/blob/v0.8.0/docs/platforms.md#release-archives) needs a CUDA 13 compatible driver. Plan for **40 GiB free on a local SSD** for a fresh install.

Basalt can keep some weights in system RAM. The example dashboard shows a 16 GiB RTX 5070 Ti with 64 GiB of RAM. Larger context windows and more parallel requests use more memory.

<details>
<summary>Check your machine before downloading the model</summary>

Run these commands as your desktop user. Look for `x86_64`, `avx2`, compute capability `12.0` on GPU 0 and an active graphical session.

```bash
uname -m
grep -m1 -ow avx2 /proc/cpuinfo
nvidia-smi --query-gpu=index,name,compute_cap,driver_version,memory.total --format=csv
free -h
df -h "$HOME"
systemctl --user is-active graphical-session.target
```

If you plan to use [Superwhisper](https://superwhisper.com/) offload, install the Linux app separately, sign in and check Cloud access.

```bash
/usr/bin/superwhisper models show | jq '{processing, cloud_available: .credentials.available}'
```

The manager uses the Linux x64 archive layout. For other architectures, check [Basalt's supported platforms](https://github.com/jesdga95/basalt/blob/v0.8.0/docs/platforms.md) first.

</details>

### 1. Build and install the desktop app

On an up-to-date Omarchy system, install the dependencies. The build uses CMake 3.21+, C++17 and Qt 6. The service scripts use Python 3.12+.

```bash
sudo pacman -S --needed base-devel cmake git qt6-base qt6-declarative qt6-svg qt6-wayland \
  python uv curl openssl jq iproute2 libnotify adwaita-fonts woff2-font-awesome
```

If you already have the AI repository, open `Omarchy/OmaBasalt`. Otherwise, check out just this folder from a directory where `AI` does not yet exist.

```bash
git clone --filter=blob:none --sparse https://github.com/devino21/AI.git
cd AI
git sparse-checkout set Omarchy/OmaBasalt
cd Omarchy/OmaBasalt
```

Run the following in Bash as your desktop user. If you're updating, stop the managed server first. The tests run offscreen without a model.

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

Expect `OmaBasalt 3.3.0`. Keep `~/.local/bin` on your PATH. The recovery unit retries an interrupted dictation restore at login. The model stays unloaded until you start it.

### 2. Install the Basalt runtime

Press **Super + Space** and open **OmaBasalt**. Choose **Settings → Runtime** (**Ctrl + 4**), select **Check GitHub**, choose a stable release and click **Install**. Choose **Use** for an already installed version. Stop the server before switching versions.

To install the newest stable release from the terminal instead, run the following.

```bash
omabasalt-server runtime-upgrade
omabasalt-server --version
```

<details>
<summary>Check releases, verify downloads, roll back or clean up old runtimes</summary>

The [Runtime tab](docs/runtime.png) lists stable [Basalt releases](https://github.com/jesdga95/basalt/releases) from 0.7.3 onward. **Check GitHub** refreshes the list on demand, even during a session. **Release notes** opens the selected release. The cache in `~/.local/share/omabasalt/releases.json` is for display only.

Each version lives in `~/.local/share/basalt/basalt-vX.Y.Z-linux-x64/`. Test a prompt after switching. **Roll back** rechecks the previous installed version without downloading it. **Clean up** asks before deleting all other runtimes, including the rollback copy. Model packs and settings live separately.

| Command | Behavior |
| --- | --- |
| `omabasalt-server runtime-check` | List stable releases and flag unavailable downloads. |
| `omabasalt-server runtime-upgrade` | Check GitHub and select the newest stable release unless the current version is already as new or newer. |
| `omabasalt-server runtime-install 0.8.0` | Select an exact version. An installed copy works offline. |
| `omabasalt-server runtime-rollback` | Switch back to the previous runtime, or the closest older installed version if there is no history. |
| `omabasalt-server runtime-clean` | **Delete** other versions and interrupted runtime downloads **without prompting**. Cleanup stops if an old version contains a model file. |

The [installer](service/components.py) checks Basalt's [signed manifest](https://github.com/jesdga95/basalt/blob/v0.8.0/docs/release-manifest.md), then checks the archive size and SHA-256. For 0.7.3, which predates signed manifests, the installer pins the size and hash directly.

OmaBasalt stages the runtime separately, installs the Python and CUDA dependencies with uv, checks the binary version and runs `basalt doctor --quiet` on 0.8.0 and later. It tests a mock completion and the activity API on loopback without loading weights or changing dictation. A failed check leaves the current version selected.

</details>

### 3. Get the model

The default [SC117 pack](https://huggingface.co/SC117/Qwen4-35B-A3B-abliterated-Basalt) is a community variant of Qwen4-35B-A3B. Review the model card and terms before downloading it. Start or resume the **34.4 GB** transfer with this command.

```bash
omabasalt-server download
```

This downloads the pack without starting the server. Press **Ctrl + C** to pause and run the command again to resume. The helper verifies the SHA-256 of the completed `.part` file. A failed check leaves a `.bad` file for inspection.

If you already have **OBLITERATUS**, you can keep using it. To switch packs, stop the server and select **Settings → Runtime → Use model** next to the installed pack you want.

<details>
<summary>Reuse a model, verify a manual download or switch packs from the terminal</summary>

The [catalog](service/components.py) pins each file, revision, byte count and hash. For a new download, the helper checks for the remaining bytes plus 1 GiB of free space.

| Property | Required value |
| --- | --- |
| Source | [Pinned Hugging Face file](https://huggingface.co/SC117/Qwen4-35B-A3B-abliterated-Basalt/blob/d058455920332244d3c82aafba8640d805dbbeef/Qwen4-35B-A3B-abliterated-NVFP4.basalt) |
| Directory | `~/.local/share/basalt/models/` |
| Filename | `Qwen4-35B-A3B-abliterated-NVFP4.basalt` |
| Size | 34,384,266,513 bytes (34.4 GB) |
| SHA-256 | `75c5399dafda59944137ffc470882b0e9fb006957697ee32deadefb84ed36edf` |

**Switch packs from the terminal.** With the server stopped, use `omabasalt-server use-sc117` or `omabasalt-server use-obliteratus`. The previous pack stays on disk. To download the [original OBLITERATUS pack](https://huggingface.co/geoffsym/OBLITERATUS_Qwen4-35B-A3B-OBLITERATED-basalt), run `omabasalt-server download obliteratus`. Each pack takes about 34.4 GB.

**Manual download or reuse.** Create the directory with `mkdir -p ~/.local/share/basalt/models` and place the existing or manually downloaded SC117 file there. Keep the exact filename above.

**Verify any existing or manually supplied file.** The downloader skips an existing final file of the expected size. The status field `installed` checks the file size only. If the checksum fails, move the file aside before retrying. A complete checksum read can take a while.

```bash
model="$HOME/.local/share/basalt/models/Qwen4-35B-A3B-abliterated-NVFP4.basalt"
printf '%s  %s\n' 75c5399dafda59944137ffc470882b0e9fb006957697ee32deadefb84ed36edf "$model" | sha256sum -c -
omabasalt status --json | jq '{installed, state, ready, sw, recovery}'
```

Expect `OK`. The `installed` field refers to the selected pack. Before the first start, `state: "inactive"` and `ready: false` are normal.

**Other packs.** Start a [compatible Basalt pack](https://github.com/jesdga95/basalt/tree/v0.8.0/docs/models) with `omabasalt-server /absolute/path/to/other.basalt` and stop it with **Ctrl + C**. This foreground session follows the saved [Superwhisper offload](#superwhisper-offload) setting but has its own serving defaults. The desktop label, controls and history are designed for the two catalog packs. Renaming a GGUF or Safetensors file cannot convert it.

</details>

## First chat

1. **Choose who can connect.** Open [Settings → Service](docs/service.png) with **Ctrl + 3**. For the setup in the tour, set **Listen address** to `127.0.0.1`. Review **Superwhisper offload** and **Stop when idle**, then choose **Save** if you made changes.
2. **Check GPU memory.** On the dashboard, select **Free up** or press **Ctrl + G** to [see which programs are using VRAM](#free-gpu-memory). Basalt allocates GPU memory at startup.
3. **Start the server.** Finish any dictation, then click **Start server**. Follow the service log until the dashboard shows **Running** and **Open chat** becomes available.
4. **Ask a question.** Click **Open chat**. In the Basalt console, select **Chat**, enter `Name three moons of Jupiter.` and press **Enter**.
5. **Watch the reply.** Return to OmaBasalt during generation to see tokens per second, the active client and the queue. After the reply finishes, open **History** to compare the last 12 requests. The desktop tracker stores counts and timings in memory without saving prompt text.
6. **Stop the server.** Click **Stop server** to release the model's memory. If offload moved dictation to Cloud, check the Superwhisper tile for your previous local mode.

Closing the browser leaves the server running. Closing OmaBasalt gives you **Keep running** or **Stop & close**. If you keep the session running, offload stays active too. Using **Unload** in the browser after the model loads also ends the session, as does the configured idle timeout.

## Screenshots

Open any screenshot at full size. The dashboard reports system-wide memory use. The graph shows aggregate generation speed over the last minute. Scroll up to pause the log and select **Follow** to resume. Clearing the view leaves the system journal intact.

| [Dashboard](preview.png) | [Request history](docs/history.png) |
| --- | --- |
| [![Running model, memory gauges, generation graph and service log](preview.png)](preview.png) | [![Recent clients, endpoints, token counts and decode speeds](docs/history.png)](docs/history.png) |
| [GPU memory](docs/vram.png) | [Runtime and model selection](docs/runtime.png) |
| [![Programs using GPU memory, largest first](docs/vram.png)](docs/vram.png) | [![Basalt versions, rollback and available model packs](docs/runtime.png)](docs/runtime.png) |

<details>
<summary>View the Engine, Sampling, Service and stopped screens</summary>

| [Engine](docs/engine.png) | [Sampling](docs/sampling.png) |
| --- | --- |
| [![Engine settings for context, cache, memory and concurrency](docs/engine.png)](docs/engine.png) | [![Reasoning, temperature and token sampling controls](docs/sampling.png)](docs/sampling.png) |
| Tune the context window, cache precision, memory reserves and parallel requests. | Set reasoning effort, temperature, Top P, Min P, Top K and penalties. |

| [Service](docs/service.png) | [Stopped](docs/start.png) |
| --- | --- |
| [![Listen address, API key, port, idle timer, browser preference, Superwhisper offload and dictation recovery](docs/service.png)](docs/service.png) | [![Stopped server with the model available and local dictation restored](docs/start.png)](docs/start.png) |
| Choose who can connect, set an API key, and decide whether dictation moves to Cloud. | Start a new session or check memory use before loading the model. |

</details>

## Settings

| Tab | What you can change |
| --- | --- |
| [Engine](docs/engine.png) | Context window, cache precision, GPU and RAM reserves, image input and parallel requests |
| [Sampling](docs/sampling.png) | Reasoning effort, temperature, Top P, Min P, Top K and penalties |
| [Service](docs/service.png) | Network access, API key, port, idle shutdown, browser launch and dictation offload |
| [Runtime](docs/runtime.png) | Basalt version and model pack |

**Save** applies changes on the next start. **Save & restart** applies them now. Runtime and model choices take effect immediately while stopped. See the [option schema](service/options.json) for defaults and ranges.

### Free GPU memory

Press **Ctrl + G** or choose **Free up** on the GPU card. The list groups helper processes by app and shows the largest users first. Check window titles to tell similar programs apart. If the model is already running, restart the server to use newly available memory.

**Save your work before choosing Kill.** After confirmation, OmaBasalt asks the app to close and forces it to quit after 10 seconds if needed. Closing a terminal can also end commands running inside it. The CLI command `omabasalt-server vram-kill PID` skips the confirmation.

Superwhisper has **Unload** instead. It releases its local models and keeps the app running. Desktop components, OmaBasalt itself, other users' apps and the managed server are protected. Use **Stop server** for the model.

### Superwhisper offload

With offload on, starting the server switches local Superwhisper dictation to Cloud to make room on the GPU. This requires a signed-in Superwhisper account with Cloud access. Stopping the server restores the previous local mode.

Turn off **Settings → Service → Superwhisper offload** to keep your current mode or use OmaBasalt without Superwhisper. The app still retries a pending restore from an interrupted session. If local dictation and Qwen compete for GPU memory, raise **GPU reserve** under **Engine**.

### Network access

Choose **Settings → Service → Listen address**. The default port is `8080`. The server uses plain HTTP. Keep it on a trusted network and avoid forwarding this port to the internet.

| Listen address | Who can connect |
| --- | --- |
| **0.0.0.0 · Anyone** (default) | Every device that can reach this computer, including over a VPN |
| **0.0.0.0 · LAN** | This computer and the specific `192.168.68.0/22` subnet in the [option schema](service/options.json) |
| **127.0.0.1** | This computer only |

**Require a key** by entering 1–256 printable ASCII characters without spaces in **API key**. Choose **Save** or **Save & restart**. All clients, including local ones, then need the key. Use the key button in the footer to copy it. The chat page asks once per browser tab. **Reset defaults** keeps the key. Clearing the field removes the requirement after restart.

<details>
<summary>Remote clients, key files and settings on disk</summary>

OmaBasalt leaves firewall rules alone. Check the selected address, port and firewall if a trusted client cannot connect. Without a key, use the server's IP address or hostname. The [server adapter](service/desk_server.py) allows remote inference, model listings and metrics. Model unloading and the desktop activity view are local. A proxy on the same computer can make remote clients appear local.

The app stores settings in `~/.local/share/omabasalt/desk.json`, component choices in `components.json` and the key separately in `api-key`. Runtimes and models live under `~/.local/share/basalt/`. A running server retains its own key until restart. The `keyFile` field in `omabasalt status --json` identifies that copy.

To set a new key over SSH, run the following as the desktop user. This replaces any saved key. Restart the server with `omabasalt restart` when you are ready to switch clients.

```bash
(
  set -eu
  cd "$HOME/.local/share/omabasalt"
  key=$(mktemp ./api-key.XXXXXX)
  openssl rand -hex 24 > "$key"
  mv "$key" api-key
)
```

</details>

## Terminal and API

Click the dashboard footer to copy the OpenAI-compatible base URL. At the default port, use `http://127.0.0.1:8080/v1` for API clients and `http://127.0.0.1:8080/` for the browser. The SC117 alias is `qwen4-35b-a3b-sc117`. OBLITERATUS uses `qwen4-35b-a3b-obliterated`.

```bash
omabasalt status --json | jq '{state, installed, ready, percent, port, sw, recovery}'
```

Wait for `ready: true` before sending requests. The service can be active while it loads the model.

<details>
<summary>Send a test prompt with curl</summary>

This Bash example uses the running server's port and asks it for the model ID. If authentication is enabled, it reads the active key without printing it. Clients send the key in the `Authorization: Bearer <key>` header.

```bash
(
  set -euo pipefail
  status=$(omabasalt status --json)
  jq -e '.ready == true' <<<"$status" >/dev/null
  base="http://127.0.0.1:$(jq -r '.port' <<<"$status")"
  key_file=$(jq -r '.keyFile // empty' <<<"$status")
  basalt_api() {
    if [[ -n "$key_file" ]]; then
      curl -fsS -H @<(printf 'Authorization: Bearer %s\n' "$(<"$key_file")") "$@"
    else
      curl -fsS "$@"
    fi
  }
  basalt_api "$base/health" | jq '{service, loaded}'
  model=$(basalt_api "$base/v1/models" | jq -er '.data[0].id')
  jq -n --arg model "$model" \
    '{model: $model, messages: [{role: "user", content: "Name three moons of Jupiter."}], stream: false}' |
    basalt_api "$base/v1/chat/completions" \
      -H 'Content-Type: application/json' --data-binary @- |
    jq -r '.choices[0].message.content'
)
```

</details>

<details>
<summary>Show terminal commands</summary>

| Command | Effect |
| --- | --- |
| `omabasalt` | Open the manager |
| `omabasalt status --json` | Inspect the session without starting it |
| `omabasalt start` | Request a background start. With offload on, this moves dictation to Cloud |
| `omabasalt restart` | Apply saved options to a new session |
| `omabasalt stop` | Stop the managed session and run the restore hook |
| `omabasalt-server download` | Fetch or resume SC117 |
| `omabasalt-server restore` | Retry a pending restore while the server is stopped |
| `omabasalt-server vram` | List the programs that use GPU memory. Add `--json` for scripts |
| `omabasalt-server vram-kill PID` | End one of them without asking. Unsaved work in it is lost |
| `omabasalt-server` | Run a foreground session tied to the terminal |

</details>

## Keyboard shortcuts

| Keys | Action |
| --- | --- |
| **Ctrl + Enter** / **Ctrl + R** / **Ctrl + O** | Start or stop / restart / open chat |
| **Ctrl + ,** | Toggle settings |
| **Ctrl + 1** / **Ctrl + 2** / **Ctrl + 3** / **Ctrl + 4** | Engine, Sampling, Service, Runtime |
| **Ctrl + S** | Save settings |
| **Ctrl + Z** / **Ctrl + Shift + Z** | Undo / redo edits |
| **Ctrl + M** | Show request history |
| **Ctrl + G** | Show what uses GPU memory |
| **Ctrl + F** / **Ctrl + L** | Filter / expand the log |
| **F1** or **Ctrl + ?** | Show shortcuts |
| **Ctrl + Q** or **Ctrl + W** | Close the window |

## Troubleshooting

<details>
<summary>Resolve model, runtime, connection and dictation problems</summary>

| Symptom | What to check |
| --- | --- |
| Model missing or incomplete | Verify the filename, directory, size and checksum in [step 3](#3-get-the-model). A `.part` file can resume. Move an invalid final file aside before retrying. |
| Release unavailable | Check GitHub for the Linux x64 archive, `release.json` and `release.json.minisig`. Select an earlier release if one is missing. Version 0.7.3 uses a pinned hash instead. |
| Signature or manifest refused | OmaBasalt could not verify the download. Keep the current runtime and check the release files before retrying. |
| Another device can't connect | Check **Listen address** and the firewall under [Network access](#network-access). A running server uses a changed setting after a restart. |
| Client gets 401 | The server requires an [API key](#network-access). Copy it with the key button in the footer. |
| Client gets 403 about the host | Without a key, connect to the IP address or hostname of the server. Set an API key to use another name. |
| No usable API key | `~/.local/share/omabasalt/api-key` is empty, unreadable or holds spaces. Enter a key in **Settings → Service** or delete the file to run without one. |
| GitHub check failed | Check connectivity and try again later if GitHub rate-limited the request. Locally installed versions and rollback remain available. |
| Runtime validation failed | Inspect the log. A future release may change its package layout, CUDA requirements or server API. Keep the working release or choose a compatible version. |
| Model hash mismatch | Keep the failed file separate. Confirm the pinned revision and available space, then repeat the download. Never run a file with a failed hash. |
| Missing CUDA library or Python module | Check the exact runtime directory and its `.venv`. Check `omabasalt-server --version` and, on 0.8.0 or later, `omabasalt-server doctor`. The CUDA libraries belong under `nvidia/cu13/lib` in that environment. |
| Server starts but never becomes ready | Check the log and GPU driver. Try an 8,192-token context and one parallel request. Close other GPU-heavy applications with [**Free up**](#free-gpu-memory) or use **Reset defaults** and save. |
| Address already in use | Check `ss -ltnp` for the configured port. Choose a different port under **Service** and update clients. |
| Superwhisper busy or Cloud unavailable | Finish dictating and verify sign-in, Cloud access and service readiness. To start without Cloud, turn off [Superwhisper offload](#superwhisper-offload). |
| Dictation stays in Cloud after stopping | If the previous mode was local, check `recovery` and choose **Settings → Service → Retry restore**. Keep `~/.local/share/omabasalt/restore-mode` intact until recovery succeeds. |
| CMake references another checkout | Choose a fresh local `OMABASALT_BUILD_DIR` and use it for both `bash bin/test` and `cmake --install`. |

Inspect the user services locally. Review logs for private information before sharing them.

```bash
journalctl --user -u omabasalt-session.service -n 80 --no-pager
journalctl --user -u omabasalt-restore.service -n 40 --no-pager
```

</details>

## Agent checklist

<details>
<summary>Install and verify OmaBasalt for another user</summary>

- [ ] Identify the desktop account, GPU, driver, available disk and current Superwhisper mode. Report incompatible hardware before fetching large files. Never include credentials in a report.
- [ ] Check for a running session with `omabasalt status --json` if the app is installed. Preserve existing settings and leave an existing session alone.
- [ ] Build and run both test suites. Confirm `omabasalt --version`, `omabasalt-server --version`, `omabasalt-server runtime-check` and `systemctl --user is-enabled omabasalt-restore.service`.
- [ ] Look for the exact pack first. Validate its SHA-256. If absent, account for the 34.4 GB transfer and use the [model download instructions](#3-get-the-model). Report a missing or corrupt model explicitly.
- [ ] Tell the user that all reachable devices have access by default. Set `127.0.0.1` for local access or set a key to require authentication. Never put a key in a report. Start a test session only when the user wants it and understands the Cloud dictation change or has turned off **Superwhisper offload**.
- [ ] For a live test, wait for `ready: true`, run the [API check](#terminal-and-api), then stop only the session you started unless the user wants it left running. Verify `recovery: false` and the expected dictation mode.
- [ ] Never run `omabasalt-server vram-kill` for a program the user didn't choose. It doesn't ask, and unsaved work is lost.
- [ ] Report what was installed, the model verification result, whether a live response was tested, and the final service and dictation state.

</details>

## Project files and licensing

- [Qt Quick interface](src/Main.qml) and [desktop backend](src/backend.cpp)
- [Model downloader and session manager](service/omabasalt-server), [runtime and model catalog](service/components.py), [GPU memory tools](service/vram.py), [request tracking](service/desk_server.py) and [recovery unit](service/omabasalt-restore.service)
- [Tests](tests/) and [CMake install rules](CMakeLists.txt)

OmaBasalt is distributed under the [MIT license](LICENSE). The Basalt engine, model weights, CUDA libraries and Superwhisper are distributed separately under their respective terms.
