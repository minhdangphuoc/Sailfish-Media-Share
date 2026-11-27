# AirDrop over Wi-Fi Aware (NAN) on the Jolla Phone: plan and handoff

Status: 2026-11-11. STOPPED at step A: AirDrop interop uses AWDL, not Wi-Fi Aware (see airdrop-findings.md, "Step A result"). Written so another engineer or tool can continue without this conversation.
Read first: docs/airdrop-session-prompt.md (rules and fixed facts), docs/airdrop-findings.md (all evidence so far, marked VERIFIED / UNVERIFIED).

## 1. Goal

Real AirDrop between the Jolla Phone and an iPhone (Everyone for 10 minutes), without a dongle, using the phone's own Wi-Fi in Wi-Fi Aware (NAN) mode. Experimental, off by default, delivered as a separate add-on. Every missing piece shows in Settings as "Unavailable" with a reason.

## 2. Where we are

Proven (see airdrop-findings.md for commands and output):
- No AWDL on this phone, and no monitor mode. Software "virtual AWDL" projects (hackdrop-go) do not get around this; code read.
- The Wi-Fi driver `wlan_drv_gen4m_6858.ko` contains full NAN support: discovery, publish/subscribe, follow-up, data path (NDP) with security, a NAN netdev.
- NAN is reached through nl80211 vendor commands, not standard nl80211 NAN:
  - MediaTek OUI 0x000CE7, subcmd 0x0C: `mtk_cfg80211_vendor_nan`, raw message blob (no attribute policy).
  - MediaTek OUI 0x000CE7, subcmd 0x51: `mtk_cfg80211_vendor_ndp`, attributes (policy maxattr 35). The same handler is also at OUI 0x001374 (QCA layout).
  - Both need the interface up (flags 0x7).
- Live, read-only: the feature set (Google OUI 0x001A11 / 0x02) = 0xc489341a, so the NAN bit is OFF. The chip concurrency matrix (0x000CE7 / 0x54) appears to list STA + NAN.
- The vendor image declares `android.hardware.wifi.aware`. The Android Wi-Fi HAL (/vendor/lib64/libwifi-hal.so) is present but not running. Driver strings say NAN is enabled "from HAL". No wifi.cfg exists.

Not known (the risks, in order):
1. Whether iPhone AirDrop works over Wi-Fi Aware at all. Google's Pixel 10 bridge does not say which transport it uses. If AirDrop needs AWDL, this whole plan cannot reach iPhones. **This is the main risk.**
2. Whether the firmware really starts NAN when asked (the feature bit is off).
3. The NAN message format the driver expects.
4. Whether NAN and the normal Wi-Fi connection can run together (the concurrency matrix suggests yes).

## 3. Tools and how to run them

- Phone: `ssh root@<phone-ip>` (was 192.168.2.16; the phone changes networks, so check). Run user things as defaultuser (see the session prompt). No python, tcpdump, strings or bluetoothctl on the phone.
- Build for the phone: `export PATH=$HOME/SailfishOS/bin:$PATH; sfdk engine exec sb2 -t SailfishOS-5.1.0.11-aarch64.default gcc -O2 -Wall -o /home/minhdang/X /home/minhdang/X.c`. The source must be under the home directory; the engine mounts it at the same path. Clean up afterwards.
- Existing tool: `vq.c` (raw netlink, sends NL80211_CMD_VENDOR with no data and hex-dumps the reply). Source: addons/airdrop/tools/vq.c. What it does: resolve the nl80211 family with CTRL_CMD_GETFAMILY, then send NL80211_ATTR_IFINDEX, NL80211_ATTR_VENDOR_ID, NL80211_ATTR_VENDOR_SUBCMD, and print NL80211_ATTR_VENDOR_DATA from the reply. Run as root (needs CAP_NET_ADMIN).
- Static analysis on the PC: `readelf`, `objdump` (aarch64 disassembly works with the host binutils `objdump -d`, or use Ghidra), `strings`. Copy files from the phone with scp; never modify them on the phone.

## 4. Steps

Each step lists what to do, its risk, and the gate to pass before the next one. Mark results in airdrop-findings.md as VERIFIED (with output) or UNVERIFIED.

### Step A: settle the main risk (no phone needed, do this FIRST)
- Find out whether iPhone AirDrop runs over Wi-Fi Aware. Sources: Google's NetSPI assessment of the Quick Share-AirDrop bridge (linked from https://blog.google/security/android-quick-share-support-for-airdrop-security/), Apple platform security notes for iOS 26, Wi-Fi Aware-related EU DMA documents from Apple, and teardown write-ups of the Pixel "Quick Share Extension" APK (strings such as "aware", "nan", "awdl").
- Gate: if the evidence says AirDrop needs AWDL only, stop the NAN route, write that down and fall back to "Unavailable". If Wi-Fi Aware or unclear, continue.

### Step B: learn the NAN message format (static, safe)
- Copy /vendor/lib64/libwifi-hal.so (and /vendor/bin/hw/android.hardware.wifi-service-lazy) to the PC.
- Find the NAN functions (exported Android HAL names such as `nan_enable_request`, `nan_publish_request`, `nan_subscribe_request`, `nan_data_interface_create`, `nan_data_request_initiator`, `nan_get_capabilities`). Disassemble them and record how they build the vendor blob for OUI 0x000CE7 / subcmd 0x0C: header layout, message ids, TLV ids, and the order of the calls Android makes at start-up.
- Cross-check with the driver side (`mtk_cfg80211_vendor_nan`, 16 KB, and the strings `fwHeader.handle`, `transactionId`). MediaTek's HAL may follow the Qualcomm NAN message layout (NanMsgHeader: msgId u16, msgVersion/handle u16, transactionId u16, msgLen u16); verify, do not assume.
- Public references that may help: Android `hardware/libhardware_legacy/include/hardware_legacy/wifi_nan.h` (the HAL API) and the Qualcomm `wifi_hal/nan_*.cpp` sources on android.googlesource.com.
- Output: docs/airdrop-nan-protocol.md with each message actually observed in the binaries.
- Gate: the enable request and the capabilities request are fully known.

### Step C: NAN capabilities (live, read-only, low risk)
- Extend vq into `nanq` that sends a NAN "get capabilities" message as vendor data.
- Run once, as root, from /home/defaultuser. Check `iw dev wlan0 link` before and after; delete the binary afterwards.
- Gate: the firmware answers with NAN capabilities. If it refuses (error, or NAN not supported), NAN is off in firmware: stop and write it down.

### Step D: enable and disable NAN once (live, touches the radio: ASK THE OWNER FIRST)
- Send NAN enable with minimal settings (2.4 GHz channel 6 discovery, default master preference), wait 10 s, read events (vendor events `nan_event_indication`, cluster join), then send NAN disable.
- Watch `iw dev wlan0 link`, `ip link`, and `dmesg | grep -i nan` (if dmesg is readable).
- Gate: NAN starts, a cluster event arrives, and wlan0 stays connected (or reconnects by itself). If the Wi-Fi drops and does not come back, tell the owner and stop.

### Step E: see an Apple device (needs an iPhone: ASK THE OWNER)
- iPhone in AirDrop "Everyone for 10 minutes", screen on, AirDrop sheet open.
- Subscribe to the AirDrop NAN service. Service name candidates: `_airdrop._tcp` (the NAN service id is the first 6 bytes of SHA-256 of the lower-case name, per the NAN spec). Log every match event and its service-specific info.
- Gate: a match from the iPhone. If none appears in 5 minutes with publish and subscribe both tried, the iPhone does not use NAN for AirDrop (or uses another service name): write down what was tried and stop.

### Step F: data path and AirDrop protocol
- Create the NAN data interface and request an NDP to the iPhone (vendor subcmd 0x51; attributes from step B). Get IPv6 link-local addresses on both ends.
- Run the AirDrop protocol over that link: mDNS `_airdrop._tcp` on the NAN data interface, HTTPS POST /Discover, /Ask, /Upload, cpio/gzip payload. Use airdrop-for-everything and hackdrop-go as references for the protocol layer only (both MIT). Read their code before running anything.
- Gate: one file goes iPhone -> Jolla and one Jolla -> iPhone. Only then may anyone say "AirDrop works".

### Step G: package it
- `addons/airdrop/`: own RPM spec, a small root helper (`media-share-airdrop-nan`) that owns the NAN session and the data interface, exposing a small D-Bus or socket API. The app process does the AirDrop protocol as a normal user. Nothing from this goes in the main package.
- `src/transports/airdrop/`: `probe()` returns specific reasons: add-on not installed; NAN not supported by firmware (step C result); NAN start failed; no Apple device seen. Off by default, labelled experimental.
- Write the final results to docs/airdrop-findings.md.

## 5. Fallback

If step A, C, D or E fails: keep the current stub, `Unavailable("no-awdl", ...)`, and change the reason text only if the specific failure is clearer for users (for example "Wi-Fi Aware is not available on this device"). Write down the evidence. Do not build the add-on.

## 6. Rules (from the owner)

- Never mention any AI tool in code, comments, docs, commits or package metadata. No git commits unless asked.
- Do not install, remove, reboot, change system files or touch the firewall on the phone without asking. Reading and running your own binaries from /home/defaultuser is fine; clean up.
- Do not unlock the phone. Do not use `pkill -f` over ssh.
- Steps D and E need the owner's explicit OK. Never claim AirDrop works without a real transfer with an Apple device.
- Edit only src/transports/airdrop/, addons/airdrop/ and docs/airdrop-*.md without asking.
