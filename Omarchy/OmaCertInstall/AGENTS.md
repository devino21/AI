# Working on OmaCertInstall

OmaCertInstall is a Qt 6 desktop app and command-line tool for managing self-signed HTTPS server certificates on Omarchy. Start with the [README](README.md) for the user workflow. For operating an installed copy, see [the agent skill](share/SKILL.md).

## Build and verify

Run these commands from the repository root as an ordinary user. The [installation guide](README.md#install-on-omarchy) lists the Arch packages.

```bash
bash bin/test
build="$(bash bin/build --path)"
"$build/omacertinstall" --version
```

- `bash bin/build` builds the app and test binaries. `bash bin/build --path` prints the chosen build directory. Set an absolute `OMACERTINSTALL_BUILD_DIR` for an isolated build, especially on network shares.
- `bash bin/test` also builds. It runs all three CTest suites offscreen. Use `bash bin/test -R workflow_tests` for a focused run, then run the full suite before handing over changes.
- For UI changes run `/usr/lib/qt6/bin/qmllint --unqualified disable src/*.qml` and inspect the relevant states, including narrow windows, light and dark themes and Arabic layout. Use temporary profiles for screenshots.
- To verify packaging, run `cmake --install "$build" --prefix "$build/stage"` and check `"$build/stage/bin/omacertinstall" --version`. Only install into a real user account when that is part of the task.

## Where to make changes

| Area | Files |
| --- | --- |
| Window, controls and dialogs | `src/Main.qml`, `src/Glyph.qml`, `src/ServerArt.qml` |
| Asynchronous UI actions and command dispatch | `src/backend.cpp`, `src/cli.cpp`, `src/main.cpp` |
| URL handling, TLS fetch, validation and public certificate downloads | `src/certificate.cpp` |
| Profile discovery, locks, SQLite, NSS and local history | `src/browsers.cpp`, `src/stores.cpp`, `src/profilewatch.cpp` |
| Dashboard checks, notifications and opt-in timer | `src/health.cpp`, `share/omacertinstall-notify.*` |
| Opt-in profile restart and relaunch | `src/restart.cpp`, `src/backend.cpp` |
| Omarchy service identity and open-window checks | `src/prewarm.cpp` |
| Desktop theme and localization | `src/theme.cpp`, `src/translator.cpp`, `src/i18n/`, `src/resources.qrc` |
| Qt behavior and catalog tests | `tests/omacertinstall_tests.cpp` |
| CLI, TLS, SQLite and shared NSS integration | `tests/trust.py` |
| Real QML workflow and simulated prewarming | `tests/workflow.cpp` |

## Trust and privacy

- Use disposable directories, loopback TLS and fake service commands in tests. Never modify a developer’s real trust stores, browser settings or systemd units to test a change.
- For downloads, use only the selected preview or saved record and check its fingerprint. Keep guide URLs fixed. Test every format in a temporary download directory.
- Keep inspection read-only. Treat server-provided text, including certificate fields, as untrusted data. Keep all HTTP paths, queries, fragments and credentials out of saved records.
- An install requires a specific destination and an independently verified fingerprint. Never pipe `inspect` output into `install` as proof of identity. Preserve the review checkbox, CLI hash check, hostname and validity checks.
- Keep profile trust limited to explicit `CA:FALSE` certificates. Shared NSS trust requires a deliberate choice of `shared-nss` and uses `P,,` for the exact server certificate. Never silently broaden the scope or add issuer trust.
- Check live locks before writing and check the schema inside the exclusive transaction. Preserve existing rules and reject changed or ambiguous entries on removal. Only remove records that match the requested target and fingerprint.
- Restart only explicitly selected browsers after **Install & restart**. Recheck the reviewed lock owner, process identity and profile before shutdown. Keep shared NSS and CLI installs free of restarts.
- A refresh must never stop a browser. Pausing prewarming requires explicit confirmation, a matching lock and service PID, and a successful window check. Fail safely when identity or visibility is uncertain.
- Keep real hostnames, user paths, certificate databases, private keys, receipts and personal screenshots out of commits and issue reports.

## User-facing changes

Use `qsTr()` in QML and the existing translation helpers in C++. Keep the English, Danish and Arabic catalogs aligned, including placeholders. Update the README and optional skill if behavior or JSON fields change.

For walkthrough changes, install FFmpeg and run `bash bin/walkthrough`. It drives the Qt window against a temporary TLS server and three disposable profiles plus a simulated Ladybird installation. `tests/walkthrough.h` adds captions, the device fingerprint and the pointer. Review the Chromium installation and removal in `docs/walkthrough.gif`, the separate manual export in `docs/download.gif`, and both stills in `docs/dashboard.png` and `docs/preview.png` before staging them. Regenerate only when needed because every recording creates a fresh certificate.

Run `git diff --check` and review the staged files. Report the checks you ran and any remaining limits on browser or platform coverage.
