# Network Coexistence Plan (No Disconnections During Transfers)

## Goal

Ensure Media Share never terminates or blocks other active network processes (downloads, browsing, streaming). Sharing bandwidth or airtime while a transfer is actively running is acceptable; disconnecting `wlan0` or replacing the default route is not.

---

## 1. LocalSend

- **Status:** Already safe.
- Uses standard TCP/HTTPS and UDP multicast on the existing LAN without changing Wi-Fi associations or routing.

---

## 2. Quick Share

### Current Risk
- `WifiLan` transfers over the existing Wi-Fi router without dropping `wlan0`.
- `OfferWifi` (`WifiGroupProvider`, receiver side) creates an AP/P2P interface on a separate virtual interface without dropping `wlan0`.
- **`JoinWifi` (`ConnmanJoiner`, sender side over Bluetooth)** uses ConnMan on `wlan0` to connect to the peer's temporary hotspot (`WifiHotspot` / `WifiDirect`), which **disconnects the active Wi-Fi network** and replaces the default route.

### Solution
1. **Guard `JoinWifi` when Wi-Fi/LAN is already connected (Implemented):**
   - In `QuickShareTransport::send()`, only attach `ConnmanJoiner` (`m_joiner`) when `!m_lan.unavailableReason().isEmpty()` (i.e. `wlan0` is not already connected to a Wi-Fi network).
   - If the peer is on the same Wi-Fi, `WifiLan` is used at full speed.
   - If the user is on Wi-Fi and the peer is only reachable via Bluetooth, Quick Share stays on Bluetooth RFCOMM instead of hijacking `wlan0` and killing active downloads.
   - If Wi-Fi is disconnected, `JoinWifi` remains enabled for full-speed P2P upgrade.
2. **Future enhancement (optional):**
   - If a dedicated `p2p0` station interface + non-default ConnMan routing is later supported by the kernel/driver, `JoinWifi` can be re-enabled over `p2p0` without touching `wlan0`.

---

## 3. AirDrop (`owlyd` + `mediashare-airdropd`)

### Current Risk
- `owly-radio` uses `shared_mode` on MT6858, so `wlan0` stays connected during AirDrop (no disconnection).
- However, when `receiveMode == "always"`, `mediashare-airdropd` keeps both **outgoing discovery** (`discovery_ble` wake advert + mDNS/AWDL `/Discover` polling) and **`awdl0`** active even when no Media Share UI is open and no peer is nearby.

### Solution
1. **On-Demand Outgoing Discovery (Implemented):**
   - Add `SetDiscovery(bool)` on `org.mediashare.AirDrop` (`mediashare-airdropd`), wired through `AirDropBackend` / `AirDropTransport::setDiscoveryEnabled(bool)` from `Service::apply()`.
   - Outgoing discovery (`discovery_ble` + mDNS/`/Discover` polling) runs only while a Media Share UI/Share client is connected (`hasClients()`), pausing automatically when idle while keeping receiving active.
2. **BLE-Triggered Receive Wake + Cooldown (Implemented — Pending On-Device Validation):**
   - When `receiveMode == "always"` and no client/transfer is active, `mediashare-airdropd` starts `ble::WakeWatcher` (passive BlueZ LE scan on a powered adapter) and cools down `awdl0` after `WAKE_COOLDOWN` (60s) of inactivity by releasing the `owlyd` lease (`sleep_radio`), leaving `0%` idle Wi-Fi overhead.
   - On Apple Continuity manufacturer data (`0x004c`, TLV type `0x05`), `SetDiscovery(true)`, or `Send`, `airdropd` wakes `awdl0` (`wake_radio`) and resets the 60s cooldown timer (also refreshed on incoming offers/progress).
   - If Bluetooth is off (`WakeWatcher` unavailable), `airdropd` stays awake normally.
   - Requires on-device validation for BlueZ coexistence with Quick Share (`blez.cpp` / `btd.cpp`) and MT6858 driver up/down churn stability.
