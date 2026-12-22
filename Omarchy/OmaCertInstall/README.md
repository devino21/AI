<p align="center">
  <img src="share/omacertinstall.svg" alt="" width="76" height="76">
</p>

<h1 align="center">OmaCertInstall 1.3</h1>

<p align="center">
  Trust a self-signed HTTPS certificate in the browser profiles you choose.<br>
  Check for changes, track expiry dates and remove old rules from your <a href="https://omarchy.org/">Omarchy</a> desktop.
</p>

<p align="center">
  <a href="#install-on-omarchy">Install</a> ·
  <a href="#trust-a-device">First device</a> ·
  <a href="#which-trust-store-should-i-use">Trust scope</a> ·
  <a href="#downloads-and-manual-setup">Downloads</a> ·
  <a href="#dashboard-and-alerts">Dashboard</a> ·
  <a href="#cli-and-agents">CLI</a> ·
  <a href="#troubleshooting">Troubleshooting</a>
</p>

![OmaCertInstall fetches a certificate, selects one Chromium profile, compares the device fingerprint, installs the rule, checks it and removes it.](docs/walkthrough.gif)

<p align="center">
  <a href="docs/walkthrough.gif">Watch the 30-second tour</a> ·
  <a href="docs/preview.png">Certificate preview</a> ·
  <a href="docs/dashboard.png">Dashboard</a> ·
  <a href="docs/download.gif">Watch a PEM download</a>
</p>

Use OmaCertInstall for a NAS, router or home lab dashboard you manage. For example, you can trust your NAS in a dedicated Chromium profile and leave your everyday profile alone. The app runs as your desktop user and leaves system trust settings alone. It follows your Omarchy theme, text size and corner rounding, and supports English, Danish and Arabic.

> [!IMPORTANT]
> **Verify the full SHA-256 fingerprint on the device before installing.** Fetch shows the certificate presented over the network. Confirm it independently through the device console or another trusted management connection. If the fingerprints differ or you cannot check, cancel.

The recordings use the real Qt interface, a temporary HTTPS server and disposable browser profiles. The green **Device console** panel in the tour illustrates the independent check. It reads the test server's certificate directly. On your own device, you supply that comparison.

## Install on Omarchy

Install the tools for building the app and running its tests. The build uses CMake 3.21+, C++17, Qt 6, OpenSSL and SQLite. The NSS package provides `certutil` for the shared certificate database.

```bash
omarchy pkg add base-devel cmake git qt6-base qt6-declarative qt6-svg qt6-wayland openssl sqlite nss python
```

**Get the source.** If you already have the AI repository, open `Omarchy/OmaCertInstall`. For a fresh checkout of just this app, start in a directory where `AI` does not yet exist.

```bash
git clone --filter=blob:none --sparse https://github.com/devino21/AI.git
cd AI
git sparse-checkout set Omarchy/OmaCertInstall
cd Omarchy/OmaCertInstall
```

If you used **Code → Download ZIP** on GitHub, extract it and open `AI-main/Omarchy/OmaCertInstall`. If you already use sparse checkout for another app, run `git sparse-checkout add Omarchy/OmaCertInstall` from the updated repository root to keep your existing folders.

**Build, test and install** as your desktop user from the directory containing `CMakeLists.txt`. The tests use temporary profiles and local HTTPS servers.

```bash
bash bin/test &&
  cmake --install "$(bash bin/build --path)" --prefix "$HOME/.local" &&
  "$HOME/.local/bin/omacertinstall" --version
```

Expect `1.3.0`. Press **Super + Space** and search for **OmaCertInstall**, or run `~/.local/bin/omacertinstall open`. Keep `~/.local/bin` on your PATH for the launcher and CLI examples. The installed app runs independently of the source folder.

<details>
<summary>Build locations, updates and uninstalling</summary>

The build scripts use `build/` when `bin/build` is executable. For checkouts that lose executable permissions, including some network shares, the default is `$XDG_CACHE_HOME/omacertinstall/build` or `~/.cache/omacertinstall/build`. Set `OMACERTINSTALL_BUILD_DIR` to an absolute path to choose a different build directory. Use the same value for testing and installing.

To update, close OmaCertInstall, get the new source and repeat the build and install step. To uninstall, set **Dashboard → Alerts → Off** and save, then **remove any unwanted trust decisions**. Uninstalling the application leaves browser trust and installation records in place.

For the per-user install above, the application files are `~/.local/bin/omacertinstall`, `~/.local/share/applications/omacertinstall.desktop`, `~/.local/share/icons/hicolor/scalable/apps/omacertinstall.svg`, `~/.local/share/licenses/omacertinstall/LICENSE` and the two `omacertinstall-notify` files in `~/.local/share/systemd/user/`.

</details>

## Trust a device

The tour uses a temporary server at `https://localhost:8443`. Substitute your own HTTPS address, such as `https://nas.home.arpa:8443`. Open the browser profile once before you start so its certificate database exists.

1. **Fetch.** Enter the hostname, IP address or HTTPS URL. Include the port if it differs from 443. Use brackets for IPv6 addresses. Press **Enter** or **Fetch** and check the names and validity dates in the [preview](docs/preview.png).
2. **Choose a profile.** Select the intended browser and profile, then choose **Review & install**. The example selects only Chromium's default profile. If the browser is [still in use](#browser-still-in-use), quit it first or review the optional restart. If you see only **Shared NSS store**, [check who gets trust](#which-trust-store-should-i-use) before proceeding.
3. **Compare fingerprints.** Read the SHA-256 fingerprint of the active HTTPS certificate on the device console. Compare all 64 hexadecimal characters with the review dialog. Ignore spaces, colons and letter case.
4. **Install.** If both values match and you recognize every selected destination, tick the verification box and choose **Install**. Check the result for each profile. Reopen the browser and revisit the device using a name listed on the certificate.
5. **Check the result.** Open **Dashboard → Check all**. Look for **Device → Matches** and **Browser rule → Present**. If the profile is busy, quit the browser and select **Refresh** to read the rule.
6. **Remove trust when you retire the device.** Close the browser, choose **Remove** on the matching record, verify the profile and fingerprint, then confirm. Reopen the browser to apply the change.

### Read the fingerprint on the device

On a device with OpenSSL, use the path to the public certificate configured for that HTTPS service. Run this on the device through a trusted console. A second download over the same unverified connection cannot establish the device's identity.

```bash
openssl x509 -in /path/to/server.crt -noout -fingerprint -sha256
```

For a binary DER file, add `-inform DER`. If your router or NAS displays the SHA-256 fingerprint directly, compare that value instead. See [OpenSSL's certificate options](https://docs.openssl.org/3.5/man1/openssl-x509/).

## Which trust store should I use?

Choose the narrowest destination that fits your needs. A rule covers the certificate's listed names on **any port**, even if you fetched it on a specific port. A replacement certificate needs a new verification.

OmaCertInstall can write compatible native profiles for **Brave, Chromium, Google Chrome, Microsoft Edge, Opera and Vivaldi**. For Firefox, Zen, Ladybird and other browsers with an **Instructions** button, follow [manual setup](#downloads-and-manual-setup).

| Destination | Who gets trust | When the app offers it |
| --- | --- | --- |
| Named browser profiles | Only the profiles you select | The server certificate explicitly declares `CA:FALSE` and the profile database is compatible |
| Shared NSS store | Every application using that same user database | The certificate declares `CA:TRUE` or omits basic constraints, and a compatible shared database exists |

NSS stands for Network Security Services. Several Linux browsers and other applications can read the same certificate database in your account. A shared entry is useful if you want that broader reach. **Leave it unchecked** if you need isolation. You can reissue the device certificate with `CA:FALSE` and the correct DNS names or IP addresses to enable profile selection.

To avoid trusting a server as an issuer, OmaCertInstall restricts profile writes to certificates with explicit `CA:FALSE`. For shared NSS it uses the trusted-peer flag `P,,` for the exact server certificate, without granting permission to issue other certificates. The app uses an existing `~/.pki/nssdb` directory first, otherwise `~/.local/share/pki/nssdb`. See [Chromium’s Linux certificate guide](https://chromium.googlesource.com/chromium/src/+/main/docs/linux/cert_management.md).

## Browser still in use?

**Restart selected browsers if running** is off by default. With it on, review the browser names and save your work before choosing **Install & restart**. All windows in those browser processes will close, including other profiles. Private tabs, downloads and unsaved changes can be lost. Tab recovery depends on your browser settings.

OmaCertInstall waits for the selected browsers to quit, updates the chosen profiles and reopens each affected browser once. Closed browsers stay closed. If the app cannot identify the process or confirm it has quit, close the browser manually and refresh. Shared NSS changes and the CLI always leave restarting to you.

Closing the last window can leave a background process holding the profile’s certificate database open. The app checks for live Linux file locks. Your selection stays checked while you wait.

| Status | What to do |
| --- | --- |
| **Ready** | The profile is available for review. |
| **In use · PID** | Choose **Exit** or **Quit** in the browser menu. Check background apps. Use `ps -p 12345 -o pid,comm` with the displayed PID to identify the process. |
| **Running in background** | Omarchy keeps this browser running with no windows open so it opens faster. Select the profile, wait for downloads to finish, then choose **Quit background browser** and confirm the browser name. |
| **Open the browser once, then refresh** | Launch that profile, quit the browser and press **Ctrl + R**. |

The list updates automatically. **Refresh browsers** or **Ctrl + R** checks again immediately. Leave the browser’s lock files in place.

Quitting ends background work for that browser and releases the profile so its certificates can be updated. **Quit background browser** checks again for open windows before quitting. You can reopen the browser afterward. Your startup settings stay the same. If you only need another browser, leave this profile unchecked.

## Downloads and manual setup

Use this path when your browser shows **Instructions** or you only need a file. The short example opens the Ladybird guide and saves a PEM copy. The download leaves browser trust unchanged.

![After fetching a certificate, open Ladybird instructions, choose Download certificate and save the public certificate in PEM format.](docs/download.gif)

After **Fetch**, choose **Download certificate** in the preview or press **Ctrl + S**. For an earlier installation, go to **Dashboard → Details → Download saved certificate**. This saves the certificate from that record even when the device is offline or has since changed certificates.

Choose the format your browser or device asks for. Each option saves the same public certificate in your **Downloads** folder. A repeat download gets a numbered filename. **Open Downloads** takes you to the folder.

- **PEM** (`.pem`) and **CRT** (`.crt`) contain Base64 text with certificate headers. Start with PEM if you need a text file.
- **DER** (`.der`) and **CER** (`.cer`) contain binary X.509 data.
- **PKCS #7** (`.p7b`) contains this one certificate in a binary container.

A download contains only the public certificate. It excludes private keys and the issuer chain. Compare the SHA-256 fingerprint with the device before any manual import. A downloaded server certificate should never be installed as a trusted certification authority.

<details>
<summary>Manual setup for Ladybird, Firefox and other browsers</summary>

You can read the browser guide before fetching, then download the certificate from the same panel.

- **Ladybird** has no permanent per-site import. See the [Ladybird maintainers’ instructions](https://github.com/LadybirdBrowser/ladybird/issues/18819). For a self-signed device, review the PEM bundle workaround carefully. The `--certificate` option replaces the normal bundle, so pointing it at a single download can break other sites. Native Ladybird can use [Arch Linux system trust](https://man.archlinux.org/man/update-ca-trust.8) for a separately verified private CA. This can affect other apps. [Flatpak builds may differ](https://github.com/LadybirdBrowser/ladybird/issues/18790).
- **Firefox and related browsers** can have different certificate settings. Read Mozilla’s [certificate error guide](https://support.mozilla.org/en-US/kb/error-codes-secure-websites) or [private CA instructions](https://support.mozilla.org/en-US/kb/setting-certificate-authorities-firefox). Some errors prevent site exceptions.
- **Other browsers** get general instructions. Check the browser’s own documentation for supported formats and the scope of trust. If it only accepts signing authorities, get a verified root from your lab CA.

</details>

## Dashboard and alerts

Press **Ctrl + 2** or run `omacertinstall open --dashboard`. **Device** shows whether the server presented the certificate you verified at the last check. **Browser rule** shows whether the selected store still contains the expected entry.

Select any counter to filter the list. Each installed profile counts separately, and a record can belong to more than one group.

![The Dashboard showing the certificate a device presents, the rule in Chromium and the expiry date](docs/dashboard.png)

- **Refresh** checks local records and browser rules without contacting devices. A busy profile or unreadable database is **Unchecked**. Close the browser and refresh to check it.
- **Check all** contacts each saved HTTPS address once and compares the current fingerprint with every matching installation record. The device status shows the last check. **Details** reveals both fingerprints if they differ.
- **Rule present** means the exact entry and its trust settings are present in the selected store. Browser policy and other TLS problems can still affect a connection.
- **Expires soon** includes the next 30 days. **Needs review** flags invalid certificates, missing or modified rules, changed fingerprints and unreachable devices.
- **Recheck** opens the device in Install. To restore a confirmed missing rule, check the fingerprint independently and repeat the normal review for the original profile. For a modified rule, inspect the browser’s certificate manager.
- **Remove** withdraws the recorded rule after verifying the stored certificate and settings. Reopen the browser to apply the change. See [Troubleshooting](#troubleshooting) for certificate renewals.

### Desktop notifications

Choose **Dashboard → Alerts**, select a mode and press **Save**. **Test** sends a sample notification without changing the schedule. Clicking a notification opens the dashboard.

- **Off** is the default. There are no scheduled connections or checks.
- **Local reminders** checks for missing or modified rules and sends reminders 30 days, 7 days and 1 day before expiration and again at expiration. It never contacts your devices.
- **Reminders and device checks** adds a connection to each saved HTTPS address. You get alerts for fingerprint changes, two consecutive connection failures and recovery.

The optional systemd user timer runs daily around 9 AM local time, with catch-up after a missed run. It works while the window is closed. Notifications show counts and omit hostnames and fingerprints. Checks never install or remove trust, quit a browser or change your startup settings.

## Troubleshooting

| What you see | What to do |
| --- | --- |
| No browser profile or a disabled row | Start the intended profile once, quit it and press **Ctrl + R**. Check the [supported layouts](#compatibility-and-storage). Use **Instructions** for a browser with no automatic installer. |
| **In use**, **Running in background** or **Unchecked** | [Release the browser lock](#browser-still-in-use) and refresh. Leave lock files in place. **Unchecked** means the app could not confirm the rule. |
| Fetch cannot connect | Confirm the HTTPS port, DNS name and connectivity from the desktop. Fetch uses a direct TLS connection and follows no HTTP redirects. |
| No matching subject alternative name | Use a name on the certificate. If you connect by IP, the certificate needs that IP address. Reissue it on the device if necessary. |
| Expired or not yet valid | Check the clocks on both machines. Renew an expired certificate at the source. |
| Fingerprint differs | Cancel. Check the service, port and certificate independently. A renewal can change the fingerprint. Verify the replacement before installing it. |
| **Device → Matches** but the browser still warns | Check **Browser rule**, the selected profile, the URL and the exact browser error. Reopen the browser. A matching fingerprint alone does not establish that the local rule is present. |
| **Missing** or **Modified** rule | For a missing rule, choose **Recheck** and repeat verification for the original profile. For a modified rule, inspect the browser's certificate manager. OmaCertInstall preserves outside changes. |
| Unsupported database version | Use the browser's certificate manager. OmaCertInstall refuses to write an unrecognized schema. |
| Alerts never arrive | Use **Dashboard → Alerts → Test**. After saving an enabled mode, check `systemctl --user status omacertinstall-notify.timer`. The timer is off by default. |

**After a planned certificate renewal**, use **Details** to compare the old and current fingerprints. Verify the replacement through the device console, install it for the intended profiles and remove the old rule by its original fingerprint.

**If the Dashboard reports a damaged record**, note the filename it displays. The browser may still trust the certificate. The filename ends in the original SHA-256 fingerprint and `.json`. Check the browser’s certificate manager, remove the matching rule if you intend to withdraw trust and only then remove the damaged record. Deleting a record alone leaves the browser rule in place.

## CLI and agents

Run `omacertinstall open` for the window or `omacertinstall open https://nas.home.arpa:8443` to fetch on launch. These read-only commands work without a display. Replace the example address with your device. Of these four commands, only `inspect` contacts a device.

```bash
omacertinstall targets --json
omacertinstall inspect https://nas.home.arpa:8443 --json
omacertinstall list --json
omacertinstall audit --local --json
```

| Command | What to check |
| --- | --- |
| `targets` | Use the returned `id`. A usable profile has `ready: true`, `running: false` and `unavailable: false`. A positive `lockPid` identifies the holder. Check `reason` for disabled browsers. |
| `inspect` | Check `problem` even when the command succeeds. Review `names`, `expiry`, `sharedOnly` and `sha256`. |
| `audit` | `--local` checks only browser rules. Omit it to contact all saved origins. Read `store`, `server`, `checkedAt`, `days` and `attention` separately. |
| `list` | Use the recorded `target` and `sha256` to identify a specific installation. Damaged records are left out. Standard error then has a `damaged` list with each `file` and `problem`. |

For an installation, copy the target ID from `targets`. For example, `chromium` is the default Chromium profile and `chromium-2` is Profile 2. The special ID `shared-nss` has [broader scope](#which-trust-store-should-i-use). The CLI handles one target at a time and never restarts a browser.

Read the full SHA-256 value from the [independent device check](#read-the-fingerprint-on-the-device). Never use the output of `inspect` alone as proof of identity. This Bash example accepts all 64 hexadecimal characters, with optional spaces or colons. Installation fetches the certificate again and refuses a mismatch.

```bash
read -r -p 'Enter the SHA-256 fingerprint verified on the device > ' VERIFIED_SHA256 &&
  omacertinstall install https://nas.home.arpa:8443 --target chromium --sha256 "$VERIFIED_SHA256" --json &&
  omacertinstall audit --local --json
```

To remove this rule later, use its original `sha256` and `target` from `omacertinstall list --json`, even if the device now presents a different certificate.

```bash
read -r -p 'Enter the original fingerprint from the record > ' RECORDED_SHA256 &&
  omacertinstall remove --target chromium --sha256 "$RECORDED_SHA256" --json
```

With `--json`, success returns JSON on standard output. Command errors return exit code 1 and an `error` object on standard error. Read [AGENTS.md](AGENTS.md) for the development workflow and [the optional skill](share/SKILL.md) for agent use. Running `omacertinstall skill install` copies the skill to `~/.agents/skills/omacertinstall/`.

## Compatibility and storage

- **Detection.** OmaCertInstall looks for known browser commands and Linux desktop entries advertising `WebBrowser`. Supported profiles have checkboxes. Unsupported browsers have an **Instructions** link. Disabled rows explain unavailable profiles. Refresh with **Ctrl + R** after installing or removing a browser. Portable apps without desktop entries or recognized commands may be missed.
- **Writable profiles.** Native Brave, Chromium, Google Chrome, Edge, Vivaldi and Opera can use compatible `ServerCertificate` databases in standard `Default` and `Profile N` folders. Opera’s older top-level database is also recognized. The app checks the layout before writing. Custom user-data directories and sandboxed packages have no automatic installer.
- **Manual setup.** [Firefox](https://github.com/mozilla-firefox/firefox/blob/main/security/certverifier/NSSCertDBTrustDomain.cpp), [Zen](https://docs.zen-browser.app/faq), [Ladybird](https://github.com/LadybirdBrowser/ladybird/issues/18819) and browsers with unknown stores have [manual setup guides](#downloads-and-manual-setup). The app avoids writing browser exception files or granting issuer trust as a substitute for an individual server rule.
- **Certificates.** The app requires a valid, self-signed HTTPS server certificate with a matching DNS or IP subject alternative name. For private CA deployments, get the appropriate root from your administrator. OmaCertInstall never installs private keys or grants CA trust. See the [certificate checks](src/certificate.cpp).
- **Network.** Fetch performs a direct TLS handshake. It sends no HTTP request, follows no redirects and discards URL paths, queries and fragments. Browser policies and unrelated TLS errors can still prevent access.
- **Profile storage.** The [storage code](src/stores.cpp) writes directly to Chromium’s internal version 1 `ServerCertificate` SQLite database under an exclusive transaction. It checks the schema, preserves existing rules and refuses unknown formats. Browser updates can change the [database format and certificate classification](https://github.com/chromium/chromium/blob/main/components/server_certificate_database/server_certificate_database.cc) or [trust metadata](https://github.com/chromium/chromium/blob/main/components/server_certificate_database/server_certificate_database.proto). Use the browser’s certificate manager if the format is unsupported.
- **Local history.** Each record contains the public certificate, HTTPS origin, target, label and database path. Records live in `$XDG_DATA_HOME/omacertinstall/records`, normally `~/.local/share/omacertinstall/records`. The parent directory also holds local check results, alert settings and notification history. Keep it private.

<details>
<summary>Keyboard shortcuts</summary>

| Keys | Action |
| --- | --- |
| Ctrl + L | Select the address |
| Enter | Fetch from the address field |
| Ctrl + S | Download the previewed certificate |
| Ctrl + B | Select or clear all available profiles |
| Ctrl + Enter | Review the installation |
| Ctrl + 1 / Ctrl + 2 | Switch between Install and Dashboard |
| Ctrl + R | Refresh profiles and records |
| F1 or Ctrl + ? | Show shortcuts |
| Escape | Cancel a dialog |
| Ctrl + W or Ctrl + Q | Close the app |

</details>

## Development

Run `bash bin/test` to build and run all three suites. The tests cover Qt behavior and translations, the CLI and certificate stores, and an end-to-end desktop workflow. They use a loopback TLS server, disposable profiles and simulated desktop services.

With FFmpeg installed, `bash bin/walkthrough` records both GIFs and the two screenshots from the Qt interface. It verifies the exported PEM against the test server's certificate and checks installation, device status and removal. See [AGENTS.md](AGENTS.md) for the test layout and contribution checks.

[MIT license](LICENSE)
