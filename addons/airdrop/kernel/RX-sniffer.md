# AWDL RX — the gen4m firmware "ICS" sniffer (`/dev/fw_log_ics`)

No driver patch is needed for RX. The stock gen4m driver exposes the firmware MAC "ICS"
(in-chip sniffer) log on `/dev/fw_log_ics`. This file is the implementation spec for the
receive path. Reference implementation: `addons/airdrop/tools/icsdump.c` (writes a radiotap
pcap; `-R raw.bin` decodes a saved stream offline on any host).

Labels: **VERIFIED** = observed on the Jolla Phone (MT6858, kernel 6.12, 2026-11-11) and/or
read in the gen4m source (jp2601-vendor_mediatek_kernel_modules); **UNVERIFIED** = inferred.

## 1. Enable / disable (VERIFIED)

1. SNIFFER private command: `ioctl(sock, 0x89F1 /*SIOCDEVPRIVATE+1*/, &ifr)`, `ifr.ifr_name="wlan0"`,
   `ifr.ifr_data=&cmd`, with the **inline** struct
   `struct { char buf[512]; int used_len; int total_len /*=512*/; }`,
   `buf = "SNIFFER=2-1-0-0-1-0-0-0-0-0"`. Format `SNIFFER=<module>-<action>-<filter>-<op>-<c0>-...-<c5>`;
   module 2 = MAC ICS; action 1/0 = on/off; c0: 0 TMAC (TX), 1 RMAC (RX), 2 both, 3 PHY ICS;
   c1 = band index. The reply text says `Error executing command` (async OID) — ignore it.
2. `fd = open("/dev/fw_log_ics", O_RDONLY|O_NONBLOCK)`;
   `ioctl(fd, 0x4004fc01 /*SET_LEVEL*/, 1)`; `ioctl(fd, 0x4004fc00 /*ON_OFF*/, 1)`.
   The int is passed **by value** as the ioctl argument.
   Note (source, gl_ics.c): ON_OFF itself sends `SNIFFER 2-<on>-0-0-2-<band>` for **every band**
   (TMAC+RMAC), so ON_OFF(1) alone already enables TX+RX capture; step 1 is belt-and-braces.
3. `poll(POLLIN)` + `read()`.
4. Stop: `ioctl(fd, 0x4004fc00, 0)` then `SNIFFER=2-0-0-0-1-0-0-0-0-0`.

Filter/operation fields: `ucFilter` and `ucOperation` are passed to firmware untouched (no
driver semantics). Tried filter 1/255 and operation 1/255: no visible change in what is
captured (VERIFIED, 8 s each). Use the default `2-1-0-0-1-0-0-0-0-0`.

## 2. Stream framing (VERIFIED)

`read()` returns a **byte stream**, not records: the driver ring (128 KiB) copies
`min(count, available)` bytes, so one read can hold many records (seen up to 12800 B / read)
and a record can be split across reads (verified with 100-byte reads: stream stays in sync).
Writers put whole records or drop them (ring full → `RX_ICS_DROP_COUNT`). Keep a reassembly
buffer; parse complete records; keep the tail.

All integers little-endian. Each record:

| off | size | field | value |
|----:|----:|---|---|
| 0 | 4 | magic | `0x44D9C99A` (bytes `9a c9 d9 44`) |
| 4 | 1 | ver | 1 |
| 5 | 1 | rsv | 0 |
| 6 | 2 | seq | driver counter |
| 8 | 4 | timestamp | 0 |
| 12 | 2 | msg_id | 12 = ICS frame record; 0x110 = time-sync (payload u64 host time) |
| 14 | 2 | len | payload length |
| 16 | len | payload | |

Next record starts at `16 + len`. If the magic does not match, advance 1 byte and rescan.
Ignore every msg_id other than 12.

## 3. msg_id 12 payload = firmware ICS aggregate (VERIFIED by observation)

Payload starts with an 8-byte aggregate header:

| off | size | field |
|----:|----:|---|
| 0 | 2 | rxByteCount (== payload len) |
| 2 | 2 | bits 0-4 frameCount (number of blocks), bits 11-15 pktType (=12) |
| 4 | 2 | reserved |
| 6 | 2 | pseFid |

Then `frameCount` blocks back to back from payload offset 8. Each block starts with a 4-byte
header whose **byte 3 is the block type** (byte 1 is a running counter) and a u32 firmware
timestamp (µs; AP beacons arrive 307200 µs = 3 × 102.4 ms apart) at block offset 4. Block
sizes are fixed by type (no length field):

| type (byte 3) | size | meaning |
|---|---:|---|
| 0x20 | 80 | RX vector — RSSI |
| 0x28 | 96 | RX descriptor + **64-byte frame snapshot** |
| 0x38 | 120 | extra RX vector (unused) |
| 0x08 | 40 | TX status (unused) |
| 0x10 | 120 | TX descriptor + 60-byte frame snapshot (own transmissions) |

Observed records: RX = `[0x20, 0x28, 0x38]` (304 B payload), TX = `[0x08, 0x10]` (168 B).
Unknown type → stop parsing that record.

### RX frame (block type 0x28), offsets relative to the block start

| off | size | field |
|----:|----:|---|
| 13 | 2 | `mpdu_len`: on-air MPDU length **including FCS** (ACK/CTS 14, RTS 20, QoS-null 30, BA 32/56 — VERIFIED) |
| 21 | 1 | flags; **bit 0x20 set = FCS/receive error** (all garbage frames carry it; drop them) |
| 32 | 64 | first 64 bytes of the MPDU (802.11 MAC header onward) |

- `mpdu_len < 14` (seen as 0, with an all-zero snapshot): no MPDU — skip (~20 % of records).
- 802.11 bytes = `block[32 .. 32 + min(64, mpdu_len - 4)]`. If `mpdu_len - 4 <= 64` the frame
  is complete and FCS-free; otherwise it is **truncated to 64 bytes** (true length `mpdu_len - 4`).
  The firmware never delivers more than 64 bytes of an RX frame (VERIFIED, all settings tried).

### RSSI (block type 0x20)

`rssi_dbm = (int8) block[36]`. `(int32 LE) block[32]` is a related half-dB value (≈ `2*rssi - 40`, ±2 in most records); use block[36].
VERIFIED: AP beacons −40..−43 vs `iw link` signal −43.

The 0x20 block precedes the 0x28 block of the same record; both carry the same timestamp.

### TX frame (block type 0x10), relative to the block start (self-test only)

`block[16..18]` = MPDU length incl. FCS (and incl. CCMP header+MIC if encrypted);
`block[24..84]` = first 60 bytes of the transmitted MPDU. No RSSI.
VERIFIED with patterned action/DATA frames: the first 60 bytes match; bytes
after that are not frame bytes. The 120-byte block size does not imply a
96-byte frame snapshot. Older TX pcaps made by icsdump overreported caplen.

### Rust shape

```rust
/// rec = one msg_id-12 payload (after the 16-byte record header).
/// Returns the RX frame (FCS removed, possibly truncated to 64 bytes), its true
/// length without FCS, and RSSI. None for TX records, empty or FCS-error frames.
fn parse_ics_record(rec: &[u8]) -> Option<(Vec<u8>, usize, i8)> {
    if rec.len() < 8 || u16::from_le_bytes([rec[0], rec[1]]) as usize != rec.len() { return None; }
    let (mut q, mut rssi) = (8usize, None);
    while q + 4 <= rec.len() {
        let t = rec[q + 3];
        let sz = match t { 0x08 => 40, 0x10 => 120, 0x20 => 80, 0x28 => 96, 0x38 => 120, _ => return None };
        let b = rec.get(q..q + sz)?; q += sz;
        match t {
            0x20 => rssi = Some(b[36] as i8),
            0x28 => {
                let len = u16::from_le_bytes([b[13], b[14]]) as usize;
                if len < 14 || b[21] & 0x20 != 0 { return None; }
                let n = (len - 4).min(64);
                return Some((b[32..32 + n].to_vec(), len - 4, rssi?));
            }
            _ => {}
        }
    }
    None
}
```
(The task signature `-> Option<(Vec<u8>, i8)>` works too; keep the true length if you need to
know whether the frame is complete.)

## 4. What it captures (VERIFIED, channel 161, STA associated, power save ON)

- Captures on the STA's operating channel only; there is no channel parameter.
- Seen: AP beacons; ACK/CTS/RTS/BA/trigger frames between **other** stations and the AP;
  QoS-null/null frames of other stations; probe responses; broadcast/multicast data; our own
  unicast RX data; **foreign broadcast action frames incl. AWDL** (BSSID 00:25:00:ff:94:73,
  from a nearby Mac). Not promiscuous for data: other stations' (A-MPDU) QoS data to the AP was
  never seen, although their RTS/BA were (pinging the Mac during capture).
- Phone power save is on: only every 3rd AP beacon (DTIM wake-ups) is captured, so the radio
  is asleep part of the time and RX is lossy. UNVERIFIED: `iw dev wlan0 set power_save off`
  should improve this (not tried — leave the Wi-Fi config alone unless the owner agrees).
- Own transmissions appear as TX (0x10) records, so injected frames can be self-checked.

## 5. Self-test finding about TX via INJECT_FRAME (VERIFIED in TX records)

Frames injected with `vq wlan0 ce7 5a <hex>` leave the firmware **CCMP-encrypted with the AP
link key**: Frame Control gets Protected (0x40) + PwrMgt (0x10), an 8-byte CCMP header is
inserted, the body is ciphertext, length grows by 16 (e.g. 128-byte AWDL action → MPDU 148
incl. FCS). Each frame is retried ~30 times (1 + 29 retries, retry bit set), even when addr1 is
ff:ff:ff:ff:ff:ff — it is sent as unicast on the AP's station record. Seen for both the AWDL
action frame and the 0x0800 data frame. An Apple peer cannot parse these. The inject path must
send on a non-STA (no key) context / without the protect flag before AWDL TX can work.

## 6. Pcap output of icsdump

LINKTYPE 127 radiotap: TSFT (firmware µs counter, zero-extended), Flags (0, or 0x40 bad FCS with
`-b`), dBm antenna signal (RX only). caplen = snapshot, orig_len = `mpdu_len - 4`, so Wireshark
shows `[Packet size limited during capture]` instead of malformed. Validated with tshark 4.2.2:
0 malformed frames over 1160 frames; AP beacons dissect with SSID `CatchMelfYouCan`; AWDL MIFs
dissect with the awdl dissector.
