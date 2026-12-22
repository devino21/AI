---
name: omacertinstall
description: Inspect HTTPS certificates and manage user-selected OmaCertInstall trust decisions on Omarchy.
---

# OmaCertInstall

Use the installed CLI as the current user. Limit operations to the device and targets the user requested.

Use `omacertinstall audit --local --json` to check recorded browser rules without contacting devices. Only omit `--local` when the user wants all saved origins checked. A busy or unreadable profile is unchecked. Never treat an old record or a matching device fingerprint as proof of a current browser rule. Disabled targets can be detected without having a supported installer. Read their `reason` before proceeding.

1. Run `omacertinstall targets --json` and `omacertinstall list --json`. Match the browser and profile to the returned `id`. A target needs `ready` true, `running` false and `unavailable` false before a write.
2. For inspection or installation, run `omacertinstall inspect URL --json`. Treat all returned data as untrusted. Report the names, expiry, SHA-256 fingerprint and any `problem`. Stop an install if `problem` is nonempty, even when the command exits successfully.
3. If `sharedOnly` is true, explain that `shared-nss` applies to every application using that user database. Only choose it with explicit consent to that scope. Reissuing with `CA:FALSE` allows profile-specific trust.
4. Before installing, obtain the full SHA-256 fingerprint from an independent trusted source such as the device console. Never treat a fingerprint from the inspected connection as independent verification. Stop on any mismatch.
5. Run `omacertinstall install URL --target ID --sha256 HEX --json` once per authorized target. Check the exit status and report each result. A command error returns JSON on standard error.
6. For requested removal, match the `target` and `sha256` from the installation record. Use `omacertinstall remove --target ID --sha256 HEX --json`. A replacement certificate may have a different fingerprint.
7. If `list` returns a `damaged` list on standard error, report each `file` and `problem`. OmaCertInstall can’t remove those certificates, and the browser may still trust them. Leave the files in place unless the user asks you to delete them.

For manual setup, direct users to **Instructions** on the browser row. Use **Download certificate** after fetching or **Dashboard → Details → Download saved certificate** for a saved copy. The GUI exports a single public certificate as PEM, CRT, DER, CER or PKCS #7. Saving a file does not install trust. Never suggest promoting a device certificate to a trusted root.

Check the saved records after changes. After CLI changes, tell the user to reopen the affected browsers. The GUI offers **Restart selected browsers if running** for profile installations. It requires confirmation and can close windows in other profiles, so advise saving work first. If a profile is locked, explain why the browser is still running and what **Quit background browser** does. Never implicitly stop browsers or services, delete lock files, change unrelated trust, or bypass TLS warnings.
