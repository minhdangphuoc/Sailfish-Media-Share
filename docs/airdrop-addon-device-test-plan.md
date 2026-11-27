# AirDrop: owner-run device test plan

Updated 2026-11-12. Replaces the earlier approval request. Everything described here
is **unverified on the phone**. All code, patches and builds referenced were produced
and tested offline only (unit tests, compiles, patch application, module
symbol checks). The agent never connected to the phone.

How to use this file: work top to bottom. Each phase has a gate (what must be true
before you start), steps as checkboxes with an expected result, what to record, and a
decision rule. Stop at the first failed gate or safety item. Write results into the
record tables or into a private note next to the logs; keep logs and device names
local and private.

## 0. Ground rules and owner approval gates

- [ ] Owner is at the phone. USB route to `root@192.168.2.16` works. Known-good
      backups of the working kernel module and of the installed binaries exist.
- [ ] **Gate A (user space).** Owner approves deploying the new `mediashare-airdropd`,
      `media-shared` and UI (phases 1 to 5, 7). No driver change, no permanent install.
- [ ] **Gate B (Shared option).** Owner approves editing `/etc/owly/radio.toml` and
      restarting owlyd for the Shared A/B (phase 4). Needs the rebuilt `owlyd` from
      owly patch 0011.
- [ ] **Gate C (kernel-next, per stage).** Owner approves each stage of phase 6
      separately, at the phone, with guarded boot and automatic rollback. A stage is
      never started because the previous one passed; you decide each time.
- Never: live-reload the module, install a module permanently during these tests,
  write registers, unlock the phone remotely, leave the add-on enabled afterwards
  without a further explicit decision.
- Stop at once on panic, boot loop, or Wi-Fi that does not recover. Recovery is in
  section 8.
- Report what you saw separately from what you expected. A transfer that finishes is
  not a throughput claim until the table below has the numbers.

### Artifacts to build and check before any deploy (offline, on the PC)

- [ ] Add-on: `cd addons/airdrop/airdropd`, release musl build with the toolchain
      environment from the README. Record `sha256sum` of
      `target/aarch64-unknown-linux-musl/release/mediashare-airdropd`.
- [ ] Rebuild `owlyd` and `owly` (CLI) from `~/Work/airdrop-work/owly` (patches
      0001 to 0012 are applied there) only if you test Shared or the iPad logging
      of `owlyd`; the add-on binary already links the patched radio and AirDrop crates.
- [ ] App: `sfdk build` of the RPM (daemon, UI). The new unit file
      `addons/airdrop/packaging/mediashare-airdropd.service` sets `TMPDIR` to the
      state directory; confirm the RPM spec ships it.
- [ ] Kernel-next modules in `~/Work/airdrop-work/out/kernel-next-awdl/`:
      `sha256sum -c SHA256SUMS` must print OK for all entries. Stripped hashes:
      0011-0013 `b2fc2ab0...06f1`, 0011-0014 `1a705249...0936` (full values in
      `addons/airdrop/kernel/BUILD.md`).

## 1. Preflight on the phone (no radio touched)

- [ ] `df /tmp; findmnt /tmp; df /var/lib/mediashare-airdropd` Record whether `/tmp`
      is tmpfs and the free space on the state partition. Expected: the state
      partition has more free space than the largest test archive (25 MiB, plus
      room for a bigger one). Decision: if the state partition is tight, say so
      before running the 25 MiB case.
- [ ] After installing the unit: `systemctl show mediashare-airdropd -p Environment`
      lists `TMPDIR=/var/lib/mediashare-airdropd/tmp` and the directory exists
      (mode 0700 parent). Expected: yes. If the directory is missing the service
      does not start; read `journalctl -u mediashare-airdropd`.
- [ ] Probe over D-Bus (`busctl call org.mediashare.AirDrop /org/mediashare/AirDrop
      org.mediashare.AirDrop1 Probe`). Expected: `available:true`, or an honest
      `reasonCode`. Note `station.channel` and `hintCode`.
- [ ] Media Share shows AirDrop `Experimental`, off by default. LocalSend and Quick
      Share still discover and transfer as before (one small file each).

## 2. Transfer matrix against a Mac (Fixed, current driver)

Set up: Mac Wi-Fi and Bluetooth on, AirDrop to Everyone, Finder AirDrop window may be
closed. Create incompressible test files so the add-on's compression does not hide
the real size. On the phone and on the Mac use identical files (copy them over once
by another route and verify the hash before the test):

```sh
head -c 73728    /dev/urandom > t72k.bin     # 72 KB
head -c 5242880  /dev/urandom > t5m.bin      # 5 MiB
head -c 26214400 /dev/urandom > t25m.bin     # 25 MiB
sha256sum t72k.bin t5m.bin t25m.bin          # phone;  Mac: shasum -a 256 <file>
```

Use `RUST_LOG=info` (default). Note the time of Accept on the receiver and of the
final result; the app's "Finishing" label (all bytes written, receiver still working)
should appear at 100% and switch to Done only on success.

Run each cell three times (alone, same router, nothing else active on the phone),
direction phone to Mac first, then Mac to phone:

- [ ] 72 KB phone to Mac, x3
- [ ] 5 MiB phone to Mac, x3
- [ ] 25 MiB phone to Mac, x3
- [ ] 72 KB Mac to phone, x3
- [ ] 5 MiB Mac to phone, x3
- [ ] 25 MiB Mac to phone, x3

Expected: every run ends delivered/received, receiver SHA-256 equals the sender's.
Progress reaches the true original byte total, never the archive size.

| Dir | Size | Run | Accept to end (s) | MB/s | Result | SHA-256 matches | Notes (stall, retry, channel) |
|---|---|---|---|---|---|---|---|

Decision rules:

- Any hash mismatch: stop; keep both files; this is a data-integrity bug. Do not
  continue to throughput questions.
- All hashes match: compare to the earlier measurement (25 MiB took 101.6 s and
  139.8 s, about 1.5 to 2.1 Mbit/s, on the previous build). The new add-on changes only
  scheduling around the transfer, so a large improvement is not expected. Record
  honestly if there is none.
- Spread between three runs larger than 30 percent: note who was AWDL master and the
  announced sequences (phase 3), because the master's schedule changes between runs.
- 72 KB takes more than 10 s: look at discovery and TCP connect time before blaming
  throughput (`journalctl -u mediashare-airdropd`, `phase` timing lines).

## 3. Router, channel and overlap measurement

The phone follows its access point's channel (Fixed mode). Apple devices announce
channels 6, 44 and 149 in their sequences; shared slots are the only time frames can
flow. Measure, do not assume.

Set up: `RUST_LOG=info,owly_awdl=debug` for `owlyd` (a drop-in as in
`docs/airdrop-ipad-diagnosis.md` section 4.0, owner's decision, remove afterwards).
For each configuration below, associate the phone to the AP, start AirDrop, wait for
the Mac to be found, then collect for 60 s:

```sh
journalctl -b -u owlyd.service | grep -E "CHANNELDIAG|add peer|remove peer|STATS" | tail -40
```

Configurations (one change at a time):

- [ ] C1: phone and Mac on the same router, AP on 149.
- [ ] C2: same router, AP on 44.
- [ ] C3: same router, AP on 6.
- [ ] C4: AP on another channel (for example 36 or 100): expect the Probe `hintCode`
      `weak-channel`, a Degraded AirDrop state with the "works best on channel 44; 6
      and 149 also work" wording, and the hint label on the Nearby and Send pages.
- [ ] C5: phone on one router, Mac on a different router or hotspot (different
      subnets). AWDL does not use the router, so this should behave like C1, but only
      the phone's AP channel matters.

Per configuration record: phone channel, master address, each peer's announced
sequence, `announced_overlap_slots` (of 16), time from start to peer valid, whether
the Mac listed the phone, and one 5 MiB phone to Mac transfer (time, SHA match).

Decision rules:

- Overlap 0 of 16 with the Mac: expect discovery or transfer to fail; this proves
  channel mismatch, not a protocol bug. Move the AP.
- Rank channels by measured transfer time and overlap. If 44 is clearly best, the
  app's hint text (44 best) is right; if not, change the hint. If 6, 44 and 149 give the
  same result, the overlap theory is weak and the rate theory (phase 6, stage 3)
  becomes the lead.
- C4 working fine would mean the hint is too pessimistic; record the exact result.

## 4. Shared versus Fixed A/B (owly patch 0011, UNTESTED)

Needs Gate B. Shared changes presence and ACK policy together, so a difference cannot
be attributed to one of them. Do the A/B on one router and one channel (44, 6 or 149;
Shared refuses other channels with a `not_now` error, which is expected).

- [ ] Baseline Fixed runs: phase 2 on the chosen channel (already recorded).
- [ ] Back up `/etc/owly/radio.toml`. Add `presence = "shared"`, restart `owlyd`,
      start AirDrop. Probe JSON must show `presence: shared`.
- [ ] Discovery: does the Mac see the phone, does the phone see the Mac, time to first
      valid peer (3 runs).
- [ ] Transfers: 72 KB, 5 MiB, 25 MiB, phone to Mac and Mac to phone, hashes (3 runs
      each for 5 MiB; one for the others).
- [ ] Wi-Fi: gateway ping and a download during the session; watch for the
      "Wi-Fi channel changed during shared mode" message.
- [ ] Look for stalls: ACK-on unicast through vendor command 91 might block the TX
      queue (Fixed used no-ACK to avoid this).
- [ ] `overlap_slots` / `NO OVERLAP` text in the log against the Mac (and iPad, phase 5).
- [ ] Restore `radio.toml`, restart `owlyd`, confirm Probe says `fixed` again.

| Mode | Peer | Size | Dir | Time (s) | Stalls | Valid-peer time (s) | SHA ok | Wi-Fi ok |
|---|---|---|---|---|---|---|---|---|

Decision rules:

- Shared fails to discover or transfer, or Wi-Fi breaks: keep Fixed, record the
  failure text, leave the option undocumented in the app.
- Shared works and is at least 30 percent faster over three runs with equal hashes:
  worth keeping as an opt-in; plan a separate ACK override to split the causes
  (open item).
- Shared similar to Fixed: no reason to pursue it.

## 5. iPad and iPhone diagnosis

Follow `docs/airdrop-ipad-diagnosis.md`, section 4 (procedures 0, A, B, C) and the
decision table in section 5. Needs the add-on built with owly patch 0012, or the log
lines do not exist. Do it with the Mac's Wi-Fi off for the first run.

- [ ] A: iPad lists the phone (sheet open 60 s). Record: add/remove peer cadence,
      CHANNELDIAG overlap, first mDNS query, first TCP connection, TLS result,
      `/Discover` answer, whether the phone appears in the iPad sheet.
- [ ] B: phone lists the iPad (Everyone for 10 minutes, sheet closed and open, locked
      and unlocked). Record each `/Discover` probe result.
- [ ] C: iPad alone vs with the Mac; AP on 44 vs 149.

Expected: nothing specific. This is a diagnosis; the table in that document maps each
observation to the next action. Record which row you ended on.

## 6. Kernel-next (patches 0011 to 0014), guarded boot, owner gates

Reference: `docs/airdrop-kernel-next.md` (design, risks) and
`addons/airdrop/kernel/TEST-PLAN.md` (stage steps with exact commands and pass
criteria). Artifacts in `~/Work/airdrop-work/out/kernel-next-awdl/`. None of it was
ever loaded.

Process for every stage:

1. [ ] Gate C approved for this stage, owner at the phone, USB recovery and the
       guarded boot service (`addons/airdrop/kernel/airdrop-boot-test-rollback.service`)
       ready, working module saved as the rollback target.
2. [ ] Check the SHA-256 of the module on the phone against `SHA256SUMS` before loading.
3. [ ] Guarded boot with automatic rollback. No live module swap. Use the procedure
       in `docs/airdrop-codex-handoff.md`, section "Completed device-test procedure"
       (steps 1 to 6) with `addons/airdrop/tools/boot-test-rollback.sh`: the service
       restores the working module on disk and reboots after 180 s unless you stop it.
       Before every stage, copy the module that is installed and working **now**
       (the permanently installed one, see `docs/airdrop-permanent-install.md`) to the
       rollback path the script names and compare its SHA-256 with the installed file;
       an older backup at that path is not the rollback target. Once the candidate
       has booted with working Wi-Fi, stop the rollback service: that puts the working
       module back on disk while the candidate stays loaded, so any reboot or power
       cycle returns to the working driver. The timer cannot help if the phone hangs
       before the service starts; that case needs the owner and USB/recovery mode,
       so do not start a stage without them.
4. [ ] Run the stage steps from TEST-PLAN.md; record the module hash, the `dmesg` lines
       containing `AWDL`, Wi-Fi state (association, channel, gateway ping) before and
       after, and the result of the rollback boot.
5. [ ] Stop at the first failure. A later stage never runs after a failed one.

Stages and the question each answers:

- [ ] **Stage 0, module 0011-0013, current user space.** Does the module load, does
      Wi-Fi associate, do discovery and a small transfer in each direction behave as
      with the current module, and does the driver NOT auto-disable the monitor
      (`reason=3`) for five minutes while the daemon runs? Fail: `insmod` errors or
      `reason=3` while the daemon is alive and reading. This means the 15 s
      no-reader rule is wrong for the current user space; do not go on.
- [ ] **Stage 1, session watchdog (0012).** Kill the daemon (monitor off about 20 s
      later, `reason=3`); disconnect Wi-Fi (`reason=4`); unrenewed lease (`reason=2`);
      then send 93 with 0 and see success. Also test suspend with a session active
      (the watchdog runs on the ordinary workqueue). Fail: the monitor stays on or
      Wi-Fi does not recover.
- [ ] **Stage 2, RX records (0013).** No more RX drops than before; record 0xa004
      carries the real channel, plausible RSSI, rising timestamps. Note the unit of the
      MAC timestamp. Fail: more drops, or garbage fields.
- [ ] **Stage 3, TX batch and rate (0011).** Needs a user-space build that sends
      subcommand 94 op 1 (not written yet; see open items). Batch at the default rate
      must equal subcommand 91; then DATA at 24 and 54 Mbit/s OFDM, then HT MCS. Record
      transfer time and SHA-256 for each, and capture the on-air rate of today's build
      with a second monitor device if you have one.
- [ ] **Stage 4, off-channel visit (0014, module 0011-0014).** Highest risk; the
      Wi-Fi firmware may crash. One 100 ms visit to 44 while pinging the gateway,
      switch latency from the 0xa005 events, which frames arrive, watchdog return after
      killing the daemon, then repeated visits for one minute. Fail: firmware reset,
      gateway ping loss that does not recover.

Decision rules:

- Stage 3 shows a clear speed-up at a higher rate: that is the cheapest gain; build the
  batch/rate support in the add-on before any channel work, and re-run phase 2.
- Stage 3 shows no change: the firmware ignores the rate or the bottleneck is elsewhere;
  go back to phase 3 numbers.
- Stage 4 visits are refused with `-EBUSY` always, or switch latency is tens of
  milliseconds: off-channel following is not worth continuing on this firmware.
- Any stage passing proves only that stage. None is a throughput promise.

## 7. App and add-on behaviour introduced in this round (Gate A)

Each item was only tested with mocks or unit tests offline.

- [ ] **Send returns quickly.** Start a send with the Mac found. The transfer appears
      within 3 s of tapping Send; the BLE advert joins a few seconds later and the Mac
      still wakes. Expected: no "could not start AirDrop send" message even if BlueZ is
      slow. If the Mac does not wake, the BLE-after-knock ordering is wrong: record it.
- [ ] **Slowed announcements during a send.** During a long send, look at `awdl0`
      frame rate (for example `tcpdump` is not available; use the owlyd STATS line) or
      the add-on log. The add-on changes the burst in place with `set_burst`; no mDNS
      goodbye should be sent. Expected: the Mac keeps listing the phone through the
      send and afterwards, and a new transfer from the Mac works right after.
- [ ] **Stall watchdog.** Start a send, accept on the Mac, then stall the Mac (leave
      Wi-Fi range or suspend it). Expected: the session ends `failed` about 45 s after
      the last progress, reason "the upload stalled", and the app shows it.
- [ ] **Long send.** A send longer than 90 s (25 MiB is enough): afterwards the Mac is
      still in the list without waiting for rediscovery.
- [ ] **Probe during start, stop and a session.** It never reports `radio-busy` for
      our own session.
- [ ] **Probe blip mid-transfer.** During a large send briefly make the Probe fail
      (for example another owlyd client holds the radio, or toggle Wi-Fi for a second
      without losing association). Expected: the transfer continues; the protocol shows
      Limited with the reason; AirDrop stops only after the session ends or the probe
      recovers.
- [ ] **Genuine add-on loss mid-transfer.** `systemctl stop mediashare-airdropd`
      during a send. Expected: the session fails, AirDrop stops cleanly and does not
      stay in "Stopping".
- [ ] **Stop during a send** and **Stop while the BLE advert is registering.** Expected:
      session ends `cancelled`, Wi-Fi and Bluetooth return to prior state, `awdl0` gone.
- [ ] **Cancel during the slow-Send window.** Expected: no orphan send continues on the
      add-on (check `journalctl`).
- [ ] **Daemon shutdown delivers Stop.** `systemctl --user stop media-shared` (or log
      out) with AirDrop running. Expected: the add-on is stopped within about 8 s, the
      monitor and radio are off.
- [ ] **"Finishing" after 100 percent.** AirDrop send to a Mac: the Transfer page and
      the cover say "Finishing"/"Waiting for ... to finish" until the Mac is done, then
      Done. LocalSend and Quick Share pages and covers look as before. Check portrait
      and landscape; the QML layout was never rendered.
- [ ] **Channel hint.** With the AP on a channel other than 6, 44 and 149 (phase 3, C4)
      the Nearby page and the Send page (for an AirDrop-reachable peer) show the hint
      label, and Settings and the Protocol page show the new wording with the real
      channel. On 6, 44, 149 no hint.
- [ ] **Slow `Start`/`Send` timeouts.** Note the real time of `Start` (60 s limit in
      the client) and of `Stop` (20 s limit; the add-on needs about 0.3 s plus the
      lease release).
- [ ] **Temporary file location.** During the 25 MiB send, `ls -l
      /var/lib/mediashare-airdropd/tmp` is empty (the spool is unlinked) and `df` of the
      state partition shows the space used while sending.
- [ ] **Receive path unchanged.** Mac to phone offer: Accept and Reject both work;
      unanswered offers are noted (an unanswered offer holds AirDrop in Limited if the
      probe fails; check it ends).

## 8. Recovery

- Wi-Fi or radio stuck: `systemctl stop mediashare-airdropd owlyd`, then toggle Wi-Fi
  in Settings. If still broken, reboot (`/tmp` is cleared; stage anything persistent in
  `/var/lib`).
- Bad module or boot loop: let the guarded boot rollback service restore the working
  module (it acts 180 s after boot); otherwise use the saved known-good module and USB
  recovery. Never attempt a live reload. The AirDrop services are enabled at boot, so
  they will start on the candidate module; `systemctl stop mediashare-airdropd owlyd`
  first if the stage is about the module alone.
- Shared left on: restore `/etc/owly/radio.toml`, restart `owlyd`.
- Debug drop-ins from section 3 and `docs/airdrop-ipad-diagnosis.md`: remove them,
  `systemctl daemon-reload`, restart services.
- Keep every capture, hash and device identifier local and private.

## 9. Open items this plan cannot close

- `owlyd` does not yet expose `overlap_slots`, `dominant_channel` and `sync_master` per
  peer, so the add-on cannot show "NO OVERLAP". Read them from the log instead.
- No user-space code uses kernel subcommand 94 (TX batch, session lease, status,
  off-channel). Stages 3 and 4 need a small test tool first.
- The add-on's `flags` (0x089) and receive port (8771) are fixed in code, so the
  iPad flags and port experiments in the diagnosis document need the CLI path.
