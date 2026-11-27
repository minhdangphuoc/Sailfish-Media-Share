# UI wording review — 15 November 2026

The screen text was reviewed in Nearby, Send, Transfers, Settings, protocol
details, About, receive modes and the system share sheet. This is a source and
build review; the revised screens have not yet been visually checked on the
phone in this update.

Changes:

- AirDrop guidance now covers connected and disconnected use, with Wi-Fi left
  on. The outdated channel recommendation is removed. The experimental and
  transfer-reliability warnings remain.
- Empty-device guidance limits the same-network requirement to LocalSend and
  Quick Share. Apple receiving instructions remain separate.
- First-use guidance is reduced to sending, accepting notifications and the
  Receive control. Settings and transfer explanations are shorter.
- Visible labels use “Sharing methods” and “Setup check” in place of “Protocols”
  and “Self-test”. The setup check explicitly does not test another device.
- Protocol details show the specific failure reason without adding a second
  generic explanation of “Limited”.

Navigation, transfer acceptance, receive visibility settings and protocol
selection behavior were preserved. No root `src/` or `share-plugin/` files were
changed.

Verification: Sailfish SDK AArch64 UI build passed. All 382 translations compiled,
and the existing translation checker reported 340 used IDs with zero problems.
The host has no working QML lint executable; runtime layout and text wrapping
still need visual confirmation. No new tests were added for these copy changes.

## Connected discovery report

The owner reported that toggling AirDrop restored discovery briefly, Finder's
phone entry flickered at roughly ten-second intervals, and eventually vanished.
Read-only USB evidence is saved in
`scratchpad/out/awdl-ui-discovery-readonly-20261115T120402Z`.

Verified in the existing phone session:

- Router association stayed on channel 36 (5180 MHz).
- The phone identified “MacBook Pro von Minh” at 14:03:28 EET and answered the
  Mac's discovery requests during the session.
- AWDL peer removals and additions occurred around ten seconds apart.
- At 14:04:01 the installed add-on failed its monitor-state check, withdrew its
  advertisement and released the radio lease. This session lasted about 35
  seconds. The exact cause of the observed Finder flicker is not proven.
- Installed add-on SHA256 was `509b3f78e9d24400a8691d54c7e1ae1a68b286a33fa1489108a4e157e17a00e5`,
  the older version that immediately stops on that monitor interruption.

The scan-recovery candidate
`304a5458f5bc2cb8c877d1996c2db071a57b42dfe2b7d770c01561d7dc921d51`
was previously only staged temporarily. It waits for safe kernel cleanup and
allows a bounded recovery attempt. This addresses the immediate-stop behavior;
it is not proof that Finder flicker or connected receive loss is fixed. Its 20
host tests passed again. See [candidate evidence](airdrop-scan-recovery-20261113.md).

The owner explicitly approved installing the rebuilt UI and this add-on. The
bundle, file manifest, passive backup path and installation evidence are under
`scratchpad/out/airdrop-app-update-20261115`. Driver 0026, owlyd and radio settings
are excluded from the update. No reboot, receive-aggregation change or sniffer
experiment is part of the installation.

## Installation result — 14:10 EET

The approved update is installed. All 15 destination hashes match the bundle.
The running add-on's `/proc/10781/exe` hash matches the scan-recovery candidate.
Both services are active; both reported idle immediately after installation.
Wi-Fi remains associated with the router on channel 36. Driver 0026, owlyd and
radio configuration hashes are unchanged. Passive originals are saved under
`/var/lib/mediashare-airdrop-install/app-update-20261115`; no automatic rollback
or reboot was configured or performed.

The first install attempt refused a newly active session before replacing files.
The second closed the app, checked for transfers again, stopped the add-on and
completed successfully. No transfer was active. The app remains closed for the
owner to reopen. Revised screen layout and discovery after this installation
are unverified; Finder flicker and connected receive loss are not marked fixed.
