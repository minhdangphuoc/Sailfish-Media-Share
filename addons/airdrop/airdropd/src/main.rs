//! mediashare-airdropd: the privileged AirDrop session add-on for Media Share.
//!
//! It implements `org.mediashare.AirDrop1` (see docs/airdrop-addon-api.md) on the
//! system bus and owns the AirDrop transfer session, reusing the proven owly stack:
//! it takes an owlyd radio lease (`io.github.t4t5.Owly`), runs owly-airdrop's
//! receiver/sender/mDNS on the leased `awdl0`, and wakes Apple receivers over BLE.
//! The Media Share daemon is its only client, through `AirDropTransport`.
//!
//! Lifecycle: the lease is process-bound (a plain `Acquire`, not detached), so if
//! this service crashes, owlyd's owner-gone handling brings Wi-Fi back by itself —
//! no leaked radio. On `Stop` the add-on stops transfers and advertisements, drops
//! the receiver and mDNS, and releases the lease, in that order.
//!
//! Discovery has device evidence; larger transfers and interruption recovery
//! still need validation. Connected monitoring has unresolved receive loss and
//! duplicates; see docs/airdrop-no-network-test-plan.md for the current status.

mod ble;

use std::collections::HashMap;
use std::net::{Ipv6Addr, SocketAddrV6};
use std::path::{Path, PathBuf};
use std::process::ExitCode;
use std::sync::atomic::{AtomicU64, Ordering};
use std::sync::{Arc, Mutex};
use std::time::Duration;

use owly_airdrop::driver::mdns::Mdns;
use owly_airdrop::driver::receiver::{CancelHandle, Options, Receiver, ReceiverEvent, Request};
use owly_airdrop::driver::sender::{Event, OpenFile, Payload, Sender};
use owly_airdrop::driver::tls::Identity;
use owly_airdrop::proto::mdns::{self, BrowseEvent, RECEIVER_FLAGS, SUPPORTS_DVZIP, Service};
use owly_airdrop::proto::messages::Offer;
use owly_airdrop::proto::receiver::{Config as RecvConfig, RxQuirks};
use owly_airdrop::proto::sender::{self, Outcome};
use owly_awdl::MacAddr;
use owlyd::api::{self, LinkInfo, RadioProxy};
use tokio::sync::{mpsc, oneshot};
use tokio::task::AbortHandle;
use futures_util::StreamExt;

const NAME: &str = "org.mediashare.AirDrop";
const PATH: &str = "/org/mediashare/AirDrop";
const IFACE: &str = "org.mediashare.AirDrop1";
const API_VERSION: u32 = 1;

/// Apple receivers listen here; an AWDL peer with no mDNS is tried here.
const AIRDROP_PORT: u16 = 8770;
/// Where the add-on's receiver listens, on awdl0 (the firewall opens it there).
const RECEIVE_PORT: u16 = 8771;
/// How long a send waits for the receiver's Accept/Decline.
const ASK_WAIT: Duration = Duration::from_secs(120);
/// How often discovery re-checks a receiver it already knows (it used to be
/// every 2 s, which stole airtime from transfers), or retries one that didn't answer.
const REDISCOVER_OK: Duration = Duration::from_secs(30);
const REDISCOVER_FAILED: Duration = Duration::from_secs(6);
/// After the radio link is lost, Start waits this long before taking the radio again.
const LINK_LOSS_COOLDOWN: Duration = Duration::from_secs(5);
/// How often the lease and RF monitor are checked in case a signal was missed or
/// a background Wi-Fi scan briefly paused monitor mode, and how many unanswered
/// checks in a row mean owlyd is gone.
const LINK_POLL: Duration = Duration::from_secs(1);
const LINK_POLL_FAILURES: u32 = 5;

/// A receiver not re-discovered for this long is gone (three missed refreshes).
const PEER_TTL: Duration = Duration::from_secs(90);
/// An accepted upload that makes no byte progress for this long is failed and
/// aborted. It sits above owly's 30 s write timeout so that normally owly's own,
/// more specific error wins; this is the backstop for a stall that timeout cannot
/// see (a slow source read, a drip of tiny writes that never finishes).
const STALL_TIMEOUT: Duration = Duration::from_secs(45);
/// How often the stall watchdog looks.
const STALL_CHECK: Duration = Duration::from_secs(5);
/// While a send runs the receiver's mDNS announce is slowed to this: three copies,
/// then a long pause (about 0.6 frames/s instead of ~16/s on a fixed channel).
const SEND_BURST_COUNT: u32 = 3;
const SEND_BURST_INTERVAL: Duration = Duration::from_millis(50);
const SEND_BURST_PAUSE: Duration = Duration::from_secs(5);
/// `activity` value meaning the stall watchdog is not armed.
const NOT_ARMED: u64 = u64::MAX;

#[derive(Debug, zbus::DBusError)]
#[zbus(prefix = "org.mediashare.AirDrop.Error")]
enum ApiError {
    #[zbus(error)]
    ZBus(zbus::Error),
    NotStarted(String),
    Busy(String),
    NoRadio(String),
    Unsupported(String),
    WrongChannel(String),
    NotAssociated(String),
    HelperFailure(String),
    NotFound(String),
    NotAuthorized(String),
}

/// Read by the `State` property without going through the actor.
struct Shared {
    state: &'static str,
}

/// A discovered receiver.
#[derive(Clone)]
struct Listed {
    id: String,
    name: String,
    addr: SocketAddrV6,
    flags: u32,
    /// The receiver's `ReceiverModelName` from `/Discover` (e.g. `MacBookPro18,1`,
    /// `iPad13,1`), empty when it gave none; the app picks the device icon from it.
    model: String,
}

struct StartOpts {
    name: String,
    receive: bool,
    save_dir: AuthorizedPath,
}

struct AuthorizedPath {
    display: PathBuf,
    file: std::fs::File,
}

impl AuthorizedPath {
    fn proc_path(&self) -> PathBuf {
        use std::os::fd::AsRawFd;
        PathBuf::from(format!("/proc/self/fd/{}", self.file.as_raw_fd()))
    }
}

/// Commands and internal events, all serialized through the one actor so session
/// state needs no locks.
enum Cmd {
    Start(StartOpts, oneshot::Sender<Result<(), ApiError>>),
    Stop(oneshot::Sender<()>),
    SetReceive(bool, AuthorizedPath),
    SetDiscovery(bool),
    Send {
        name: String,
        files: Vec<OpenFile>,
        urls: Vec<String>,
        reply: oneshot::Sender<Result<String, ApiError>>,
    },
    Accept(String, AuthorizedPath),
    Reject(String),
    Cancel(String),

    // Internal events from background tasks.
    PeerFound(Listed),
    /// Periodic: forget receivers not heard for a while.
    Sweep,
    SendProgress(String, u64, u64),
    SendOutcome(String, Result<Outcome, String>),
    Incoming(u64, String, String, Request), // id, from-name, model, request
    /// receiver event id, compressed body bytes read, Content-Length if any
    RecvProgress(u64, u64, Option<u64>),
    /// receiver event id, bytes of the saved files (0 if unreadable)
    RecvReceived(u64, u64),
    RecvFailed(u64, String),
    RecvWithdrawn(u64),
    /// BlueZ finished (or failed) registering the wake-up advert in the background;
    /// the number says which request it answers.
    BleReady(u64, Option<ble::Registration>),
    /// The watcher saw the radio lease (the number) end under us: owlyd lost the
    /// link, the lease expired, or owlyd went away. The text says why.
    LinkLost(u64, String),
}

/// The D-Bus object: it forwards to the actor and reports `State`.
struct AirDrop {
    tx: mpsc::Sender<Cmd>,
    shared: Arc<Mutex<Shared>>,
    conn: zbus::Connection,
}

#[zbus::interface(name = "org.mediashare.AirDrop1")]
impl AirDrop {
    async fn probe(&self) -> String {
        probe_report(&self.conn, &self.shared).await
    }

    async fn start(&self, opts: HashMap<String, zbus::zvariant::OwnedValue>, #[zbus(header)] header: zbus::message::Header<'_>) -> Result<(), ApiError> {
        let home = self.caller_home(&header).await?;
        let save_dir = str_of(&opts, "saveDir").unwrap_or_default();
        let save_dir = open_beneath(&home, &save_dir, true)?;
        let o = StartOpts {
            name: str_of(&opts, "name").unwrap_or_default(),
            receive: bool_of(&opts, "receive"),
            save_dir,
        };
        let (reply, rx) = oneshot::channel();
        self.enqueue(Cmd::Start(o, reply)).await?;
        rx.await.map_err(gone)?
    }

    async fn stop(&self) -> Result<(), ApiError> {
        let (reply, rx) = oneshot::channel();
        self.enqueue(Cmd::Stop(reply)).await?;
        rx.await.map_err(gone)?;
        Ok(())
    }

    async fn set_receive(&self, enable: bool, save_dir: String, #[zbus(header)] header: zbus::message::Header<'_>) -> Result<(), ApiError> {
        let home = self.caller_home(&header).await?;
        let save_dir = open_beneath(&home, &save_dir, true)?;
        self.enqueue(Cmd::SetReceive(enable, save_dir)).await
    }

    async fn set_discovery(&self, enable: bool) -> Result<(), ApiError> {
        self.enqueue(Cmd::SetDiscovery(enable)).await
    }

    async fn send(
        &self,
        name: String,
        files: Vec<String>,
        urls: Vec<String>,
        #[zbus(header)] header: zbus::message::Header<'_>,
    ) -> Result<String, ApiError> {
        let home = self.caller_home(&header).await?;
        let files = files.iter().map(|path| {
            let path = open_beneath(&home, path, false)?;
            let name = path.display.file_name().and_then(|n| n.to_str())
                .ok_or_else(|| ApiError::NotAuthorized("file name is not UTF-8".into()))?.to_string();
            Ok(OpenFile { name, file: std::sync::Arc::new(path.file) })
        }).collect::<Result<Vec<_>, ApiError>>()?;
        let (reply, rx) = oneshot::channel();
        self.tx
            .send(Cmd::Send {
                name,
                files,
                urls,
                reply,
            })
            .await
            .map_err(|_| ApiError::NotStarted("the add-on is shutting down".into()))?;
        rx.await.map_err(gone)?
    }

    async fn accept(&self, session_id: String, save_dir: String, #[zbus(header)] header: zbus::message::Header<'_>) -> Result<(), ApiError> {
        let home = self.caller_home(&header).await?;
        let save_dir = open_beneath(&home, &save_dir, true)?;
        self.enqueue(Cmd::Accept(session_id, save_dir)).await
    }

    async fn reject(&self, session_id: String) -> Result<(), ApiError> {
        self.enqueue(Cmd::Reject(session_id)).await
    }

    async fn cancel(&self, session_id: String) -> Result<(), ApiError> {
        self.enqueue(Cmd::Cancel(session_id)).await
    }

    #[zbus(property, name = "ApiVersion")]
    async fn api_version(&self) -> u32 {
        API_VERSION
    }

    #[zbus(property, name = "State")]
    async fn state(&self) -> String {
        self.shared.lock().unwrap_or_else(|e| e.into_inner()).state.to_string()
    }
}

impl AirDrop {
    async fn caller_home(&self, header: &zbus::message::Header<'_>) -> Result<PathBuf, ApiError> {
        let sender = header.sender().ok_or_else(|| ApiError::NotAuthorized("missing caller".into()))?;
        let uid = zbus::fdo::DBusProxy::new(&self.conn).await?
            .get_connection_unix_user(sender.clone().into()).await
            .map_err(|e| ApiError::NotAuthorized(e.to_string()))?;
        let user = nix::unistd::User::from_uid(nix::unistd::Uid::from_raw(uid))
            .map_err(|e| ApiError::NotAuthorized(e.to_string()))?
            .ok_or_else(|| ApiError::NotAuthorized("unknown caller".into()))?;
        std::fs::canonicalize(user.dir).map_err(|e| ApiError::NotAuthorized(e.to_string()))
    }
    async fn enqueue(&self, cmd: Cmd) -> Result<(), ApiError> {
        self.tx
            .send(cmd)
            .await
            .map_err(|_| ApiError::NotStarted("the add-on is shutting down".into()))
    }
}

fn open_beneath(home: &Path, path: &str, directory: bool) -> Result<AuthorizedPath, ApiError> {
    use std::os::unix::fs::OpenOptionsExt;
    let requested = if path.is_empty() && directory {
        home
    } else {
        Path::new(path)
    };
    let relative = requested.strip_prefix(home)
        .map_err(|_| ApiError::NotAuthorized("path is outside the caller's home".into()))?;
    let mut current = std::fs::OpenOptions::new().read(true)
        .custom_flags(nix::libc::O_DIRECTORY | nix::libc::O_NOFOLLOW | nix::libc::O_CLOEXEC)
        .open(home).map_err(|e| ApiError::NotAuthorized(e.to_string()))?;
    let components = relative.components().collect::<Vec<_>>();
    for (index, component) in components.iter().enumerate() {
        let std::path::Component::Normal(name) = component else {
            return Err(ApiError::NotAuthorized("unsafe path component".into()));
        };
        let mut options = std::fs::OpenOptions::new();
        options.read(true).custom_flags(nix::libc::O_NOFOLLOW | nix::libc::O_CLOEXEC
            | if index + 1 < components.len() || directory { nix::libc::O_DIRECTORY } else { 0 });
        current = options.open(current_path(&current).join(name))
            .map_err(|e| ApiError::NotAuthorized(e.to_string()))?;
    }
    Ok(AuthorizedPath { display: requested.to_path_buf(), file: current })
}

fn current_path(file: &std::fs::File) -> PathBuf {
    use std::os::fd::AsRawFd;
    PathBuf::from(format!("/proc/self/fd/{}", file.as_raw_fd()))
}

fn gone(_: oneshot::error::RecvError) -> ApiError {
    ApiError::HelperFailure("the add-on is shutting down".into())
}

fn str_of(m: &HashMap<String, zbus::zvariant::OwnedValue>, k: &str) -> Option<String> {
    m.get(k)?.downcast_ref::<String>().ok()
}
fn bool_of(m: &HashMap<String, zbus::zvariant::OwnedValue>, k: &str) -> bool {
    m.get(k).and_then(|v| v.downcast_ref::<bool>().ok()).unwrap_or(false)
}

/// How well AWDL with Apple devices can be expected to do on the Wi-Fi channel the
/// phone is stuck on (Fixed mode follows the AP). Apple devices visit 6, 44 and 149;
/// they announced 4-5 of 16 slots on 44 and about 1 on 6/149 in the captures in
/// docs/airdrop-throughput-notes.md. Other channels share no announced slot in
/// those captures; whether a same-router Apple device also visits its AP's channel
/// is NOT measured, so this is a warning, never a block.
fn channel_quality(channel: Option<u64>) -> &'static str {
    match channel {
        Some(44) => "good",
        Some(6) | Some(149) => "limited",
        Some(_) => "unlikely",
        None => "unknown",
    }
}

/// The radio is up for someone else. Our own `starting`, `running` and `stopping`
/// sessions hold the lease, so they must never make Probe report `radio-busy`.
fn foreign_radio_user(radio_up: bool, our_state: &str) -> bool {
    radio_up && !matches!(our_state, "starting" | "running" | "stopping")
}

/// The receiver's mDNS burst while a send is `sending`: unchanged when idle or when
/// the radio carries the records itself (`base` None), otherwise slowed down. The
/// responder still answers queries either way.
fn mdns_burst(base: Option<mdns::Burst>, sending: bool) -> Option<mdns::Burst> {
    match (base, sending) {
        (Some(b), true) => Some(mdns::Burst {
            count: b.count.min(SEND_BURST_COUNT),
            interval: b.interval.max(SEND_BURST_INTERVAL),
            pause: b.pause.max(SEND_BURST_PAUSE),
        }),
        (base, _) => base,
    }
}

/// Peers not seen for `ttl` as of `now`.
fn stale_peers(
    seen: &HashMap<String, tokio::time::Instant>,
    now: tokio::time::Instant,
    ttl: Duration,
) -> Vec<String> {
    seen.iter()
        .filter(|(_, at)| now.saturating_duration_since(**at) >= ttl)
        .map(|(id, _)| id.clone())
        .collect()
}

/// Whether an armed upload (`activity_ms` = last progress, ms since the send started)
/// has been silent for `limit` at `now_ms`.
fn stalled(activity_ms: u64, now_ms: u64, limit: Duration) -> bool {
    activity_ms != NOT_ARMED && now_ms.saturating_sub(activity_ms) >= limit.as_millis() as u64
}

/// Builds Probe from current radio state; checks monitor capability while idle.
fn probe_associated(caps: &serde_json::Value) -> bool {
    let hardware = caps.get("hardware").and_then(|v| v.as_bool()).unwrap_or(false);
    hardware && caps.get("associated").and_then(|v| v.as_bool()).unwrap_or_else(|| {
        caps.get("presence").and_then(|v| v.as_str()) != Some("standalone")
            && caps.get("channel").and_then(|v| v.as_u64()).is_some()
    })
}

async fn probe_report(conn: &zbus::Connection, shared: &Mutex<Shared>) -> String {
    use serde_json::json;
    let before = shared.lock().unwrap_or_else(|e| e.into_inner()).state; // copy out; don't hold across await
    let mut available = false;
    let mut reason_code = "missing-addon".to_string();
    let mut reason_text = "the AirDrop radio service (owlyd) is not reachable".to_string();
    let mut channel = serde_json::Value::Null;
    let mut associated = false;

    let mut driver = serde_json::Value::Null;
    let mut visit_presence = false;

    if let Ok(radio) = api::radio(conn).await {
        let up = radio
            .current_state()
            .await
            .map(|s| s == "up" || s == "starting")
            .unwrap_or(false);
        // Our session may have started or stopped while owlyd answered: the radio is
        // ours if we held it at either end of that call.
        let our_state = if foreign_radio_user(true, before) {
            shared.lock().unwrap_or_else(|e| e.into_inner()).state
        } else {
            before
        };
        match radio.probe().await {
            Ok(caps_json) => {
                let caps: serde_json::Value =
                    serde_json::from_str(&caps_json).unwrap_or(serde_json::Value::Null);
                driver = caps.get("driver").cloned().unwrap_or(serde_json::Value::Null);
                let hardware = caps.get("hardware").and_then(|v| v.as_bool()).unwrap_or(false);
                let presence_str = caps.get("presence").and_then(|v| v.as_str());
                let standalone = presence_str == Some("standalone");
                visit_presence = presence_str == Some("visit");
                channel = caps.get("channel").cloned().unwrap_or(serde_json::Value::Null);
                associated = probe_associated(&caps);
                let missing = caps
                    .get("missing")
                    .and_then(|v| v.as_array())
                    .cloned()
                    .unwrap_or_default();
                // ICS exists on the stock driver too, so it proves nothing: ask the
                // loaded driver itself whether it has the AirDrop monitor command.
                let ics_present = missing
                    .iter()
                    .all(|m| m.get("id").and_then(|c| c.as_str()) != Some("backend"));
                // A running session already enabled this driver's monitor command.
                let supports_monitor = ics_present && (our_state == "running" && up
                    || matches!(tokio::task::spawn_blocking(move || monitor::supported(&monitor::station(), standalone)).await,
                        Ok(Ok(true))));
                let ch = channel.as_u64();
                let supported_channel = ch
                    .and_then(|n| u8::try_from(n).ok())
                    .is_some_and(owly_radio::mediatek::supported_fixed_channel);
                let radio_reason = missing.iter().find_map(|m| {
                    (m.get("id").and_then(|v| v.as_str()) == Some("radio"))
                        .then(|| m.get("say").and_then(|v| v.as_str()))
                        .flatten()
                });
                if foreign_radio_user(up, our_state) {
                    reason_code = "radio-busy".into();
                    reason_text = "the AirDrop radio is in use by another session".into();
                } else if !hardware {
                    reason_code = "radio-unavailable".into();
                    reason_text = "the configured Wi-Fi interface is unavailable".into();
                } else if !associated && !standalone {
                    reason_code = "not-associated".into();
                    reason_text = "connect Wi-Fi first, or select the experimental standalone mode".into();
                } else if standalone && associated {
                    reason_code = "radio-busy".into();
                    reason_text = "disconnect Wi-Fi before starting standalone".into();
                } else if !supports_monitor {
                    reason_code = "stock-driver".into();
                    reason_text =
                        "the loaded Wi-Fi driver has no AirDrop monitor support (stock driver?)".into();
                } else if !supported_channel || radio_reason.is_some() {
                    reason_code = "wrong-channel".into();
                    reason_text = radio_reason
                        .unwrap_or("Wi-Fi must be connected on a supported 2.4/5 GHz channel")
                        .into();
                } else {
                    available = true;
                    reason_code = String::new();
                    reason_text = String::new();
                }
            }
            Err(_) => {
                reason_code = "helper-failure".into();
                reason_text = "the AirDrop radio service did not answer Probe".into();
            }
        }
    }

    let quality = channel_quality(channel.as_u64());
    let visits_active = visit_presence && monitor::station_rf();
    // Available, but the channel makes Apple devices unlikely to see us when not hopping: say so.
    let (hint_code, hint_text) = if available && quality == "unlikely" && !visits_active {
        (
            "weak-channel",
            format!(
                "Wi-Fi is on channel {}; Apple devices use 6, 44 and 149, so AirDrop may not find them or may stall. Channel 44 works best.",
                channel
            ),
        )
    } else {
        ("", String::new())
    };

    json!({
        "apiVersion": API_VERSION,
        "available": available,
        "reasonCode": reason_code,
        "reasonText": reason_text,
        "hintCode": hint_code,
        "hintText": hint_text,
        "driver": driver,
        "station": {"associated": associated, "channel": channel, "channelQuality": quality},
        "radio": {"busy": reason_code == "radio-busy"},
        "capabilities": {"send": true, "receive": true},
    })
    .to_string()
}

/// The actor: owns the whole session. One task drives it, so no locks on the
/// session state; only `Shared` (the `State` property) is behind a mutex.
struct Session {
    conn: zbus::Connection,
    tx: mpsc::Sender<Cmd>,
    shared: Arc<Mutex<Shared>>,
    identity: Identity,

    radio: Option<RadioProxy<'static>>,
    lease: u64,
    link: Option<LinkInfo>,
    active: bool,
    name: String,
    save_dir: PathBuf,
    save_dir_display: PathBuf,
    save_dir_fd: Option<std::fs::File>,
    receiving: bool,

    peers: HashMap<String, Listed>,
    peer_seen: HashMap<String, tokio::time::Instant>,
    sweeper: Option<AbortHandle>,
    // Keep-alive guards for the running session.
    receiver_tasks: Vec<AbortHandle>,
    mdns_guard: Option<owly_airdrop::driver::mdns::Registration>,
    /// The registered burst is the slowed-down one used during sends.
    mdns_reduced: bool,
    discovery: Option<AbortHandle>,
    discovery_enabled: bool,
    // BLE wake-up advert kept for the whole running session, so receivers
    // turn on AWDL and answer discovery (as owly browse does).
    discovery_ble: Option<ble::Registration>,
    // BlueZ registration in flight (its request number); it runs off the actor so
    // Send never waits on it. It is never aborted: an abort between powering the
    // adapter on and the reply would leave Bluetooth on and the advert registered.
    ble_pending: Option<u64>,
    ble_requests: u64,
    // Watches owlyd for the end of our lease, so a lost radio link does not leave
    // the session reported as running with nothing arriving.
    link_watch: Option<AbortHandle>,
    last_link_loss: Option<tokio::time::Instant>,
    // The firmware monitor (vendor 0x5d) is on: RX needs it, and it must be
    // turned off before the lease (and with it the ICS reader) goes.
    monitor_on: bool,
    power_save_was_on: bool,

    recv_ids: HashMap<u64, String>,         // receiver event id -> our sessionId
    recv_totals: HashMap<String, u64>,      // sessionId -> total bytes offered
    pending_offers: HashMap<String, Request>,
    recv_cancels: HashMap<String, CancelHandle>,
    send_tasks: HashMap<String, AbortHandle>,
    next_session: u64,
}

impl Session {
    fn new(
        conn: zbus::Connection,
        tx: mpsc::Sender<Cmd>,
        shared: Arc<Mutex<Shared>>,
        identity: Identity,
    ) -> Self {
        Session {
            conn,
            tx,
            shared,
            identity,
            radio: None,
            lease: 0,
            link: None,
            active: false,
            name: String::new(),
            save_dir: PathBuf::from("."),
            save_dir_display: PathBuf::new(),
            save_dir_fd: None,
            receiving: false,
            peers: HashMap::new(),
            peer_seen: HashMap::new(),
            sweeper: None,
            receiver_tasks: Vec::new(),
            mdns_guard: None,
            mdns_reduced: false,
            link_watch: None,
            last_link_loss: None,
            discovery: None,
            discovery_enabled: true,
            discovery_ble: None,
            ble_pending: None,
            ble_requests: 0,
            monitor_on: false,
            power_save_was_on: false,
            recv_ids: HashMap::new(),
            recv_totals: HashMap::new(),
            pending_offers: HashMap::new(),
            recv_cancels: HashMap::new(),
            send_tasks: HashMap::new(),
            next_session: 0,
        }
    }

    async fn emit<B>(&self, name: &str, body: &B)
    where
        B: serde::Serialize + zbus::zvariant::DynamicType,
    {
        if let Err(e) = self.conn.emit_signal(None::<&str>, PATH, IFACE, name, body).await {
            tracing::warn!("emitting {name}: {e}");
        }
    }

    async fn set_state(&self, state: &'static str, code: &str, text: &str) {
        self.shared.lock().unwrap_or_else(|e| e.into_inner()).state = state;
        self.emit("StateChanged", &(state, code, text)).await;
    }

    async fn forget_peer(&mut self, id: &str) {
        self.peer_seen.remove(id);
        if self.peers.remove(id).is_some() {
            self.emit("PeerLost", &(id.to_string(),)).await;
        }
    }

    fn next_id(&mut self) -> u64 {
        self.next_session += 1;
        self.next_session
    }

    async fn handle(&mut self, cmd: Cmd) {
        match cmd {
            Cmd::Start(o, reply) => {
                let _ = reply.send(self.start(o).await);
            }
            Cmd::Stop(reply) => {
                self.teardown("stopped").await;
                let _ = reply.send(());
            }
            Cmd::SetReceive(enable, dir) => self.set_receive(enable, dir).await,
            Cmd::SetDiscovery(enable) => self.set_discovery_enabled(enable).await,
            Cmd::Send {
                name,
                files,
                urls,
                reply,
            } => {
                let r = self.start_send(name, files, urls).await;
                let _ = reply.send(r);
            }
            Cmd::Accept(sid, _dir) => {
                // owly's receiver writes to its bind-time directory; a per-accept
                // override is not offered, so _dir is advisory for now.
                if let Some(req) = self.pending_offers.remove(&sid) {
                    if let Some(d) = self.discovery.take() {
                        d.abort();
                    }
                    self.recv_cancels.insert(sid, req.accept_cancellable());
                }
            }
            Cmd::Reject(sid) => {
                if let Some(req) = self.pending_offers.remove(&sid) {
                    req.decline();
                    self.recv_totals.remove(&sid);
                    self.recv_ids.retain(|_, s| *s != sid); // one terminal event only
                    self.emit("SessionEnded", &(sid, "cancelled", "", "")).await;
                    self.resume_after_transfer().await;
                }
            }
            Cmd::Cancel(sid) => self.cancel(sid).await,
            Cmd::PeerFound(listed) => {
                if !self.peers.contains_key(&listed.id) && self.peers.len() >= 256 {
                    return;
                }
                // One device, one entry: peers are keyed by address (mDNS and the
                // AWDL knock find the same one), and a name seen at a new address
                // (Apple rotates AWDL addresses) replaces its old entry.
                let moved: Vec<String> = self
                    .peers
                    .values()
                    .filter(|p| p.id != listed.id && p.name == listed.name)
                    .map(|p| p.id.clone())
                    .collect();
                for id in moved {
                    self.forget_peer(&id).await;
                }
                self.peer_seen.insert(listed.id.clone(), tokio::time::Instant::now());
                if !self.peers.contains_key(&listed.id) && self.peers.len() >= 64 {
                    if let Some(oldest) = self.peer_seen.iter()
                        .min_by_key(|(_, at)| **at)
                        .map(|(id, _)| id.clone())
                    {
                        self.forget_peer(&oldest).await;
                    }
                }
                let iface = self.link.as_ref().map(|l| l.interface.clone()).unwrap_or_default();
                self.peers.insert(listed.id.clone(), listed.clone());
                let json = serde_json::json!({
                    "id": listed.id, "name": listed.name, "model": listed.model,
                    "addr": format!("{}%{}", listed.addr.ip(), iface), "mac": "",
                })
                .to_string();
                self.emit("PeerFound", &(json,)).await;
            }
            Cmd::Sweep => {
                // Discovery is paused during sends, so nothing is refreshed then.
                if self.send_tasks.is_empty() {
                    let stale = stale_peers(&self.peer_seen, tokio::time::Instant::now(), PEER_TTL);
                    for id in stale {
                        self.forget_peer(&id).await;
                    }
                }
            }
            Cmd::SendProgress(sid, done, total) => {
                if self.send_tasks.contains_key(&sid) {
                    self.emit("Progress", &(sid, done as i64, total as i64)).await;
                }
            }
            Cmd::SendOutcome(sid, res) => {
                // Cancellation already emitted the terminal result.
                if self.send_tasks.remove(&sid).is_none() {
                    return;
                }
                let (result, code, err) = match res {
                    Ok(Outcome::Delivered) => ("delivered", String::new(), String::new()),
                    Ok(Outcome::Declined) => ("declined", String::new(), String::new()),
                    Ok(Outcome::Failed(r)) => ("failed", "send-failed".into(), r),
                    Err(e) => ("failed", "send-failed".into(), e),
                };
                self.emit("SessionEnded", &(sid, result, code, err)).await;
                self.resume_after_send().await;
            }
            Cmd::Incoming(id, _name, _model, req) => {
                if let Some(d) = self.discovery.take() {
                    d.abort();
                }
                self.incoming(id, req).await;
            }
            Cmd::RecvProgress(id, received, length) => {
                if let Some(sid) = self.recv_ids.get(&id).cloned() {
                    let offered = self.recv_totals.get(&sid).copied().unwrap_or(0);
                    let (done, total) = scale_recv_progress(offered, received, length);
                    self.emit("Progress", &(sid, done as i64, total as i64)).await;
                }
            }
            Cmd::RecvReceived(id, written) => {
                if let Some(sid) = self.recv_ids.remove(&id) {
                    self.recv_cancels.remove(&sid);
                    let offered = self.recv_totals.remove(&sid).unwrap_or(0);
                    let total = if offered > 0 { offered } else { written };
                    if offered > 0 || written > 0 {
                        self.emit("Progress", &(sid.clone(), total as i64, total as i64)).await;
                    }
                    self.emit("SessionEnded", &(sid, "received", "", "")).await;
                    self.resume_after_transfer().await;
                }
            }
            Cmd::RecvFailed(id, reason) => {
                if let Some(sid) = self.recv_ids.remove(&id) {
                    self.recv_cancels.remove(&sid);
                    self.recv_totals.remove(&sid);
                    self.emit("SessionEnded", &(sid, "failed", "receive-failed", reason.as_str()))
                        .await;
                    self.resume_after_transfer().await;
                }
            }
            Cmd::LinkLost(lease, why) => {
                // Ignore a watcher that outlived its session (Stop got there first).
                if self.radio.is_some() && self.lease == lease {
                    tracing::warn!("the radio link was lost: {why}");
                    self.last_link_loss = Some(tokio::time::Instant::now());
                    self.set_state("error", "link-lost", &why).await;
                    self.teardown("link lost").await;
                }
            }
            Cmd::BleReady(request, advert) => {
                // An answer to a request the session no longer waits for (it was
                // stopped meanwhile) is dropped, which unregisters the advert and
                // restores the adapter's power state.
                if self.ble_pending == Some(request) {
                    self.ble_pending = None;
                    if self.radio.is_some()
                        && self.discovery_ble.is_none()
                        && (self.discovery_enabled || !self.send_tasks.is_empty())
                    {
                        self.discovery_ble = advert;
                    }
                }
            }
            Cmd::RecvWithdrawn(id) => {
                if let Some(sid) = self.recv_ids.remove(&id) {
                    self.recv_cancels.remove(&sid);
                    self.recv_totals.remove(&sid);
                    self.pending_offers.remove(&sid);
                    self.emit("SessionEnded", &(sid, "failed", "withdrawn", "")).await;
                    self.resume_after_transfer().await;
                }
            }
        }
    }

    async fn start(&mut self, o: StartOpts) -> Result<(), ApiError> {
        if self.active {
            // Already up: apply new options live.
            if !o.name.is_empty() {
                self.name = o.name;
            }
            self.set_receive(o.receive, o.save_dir).await;
            // Confirm to this caller too: a client that starts while a session is
            // already up waits for this signal (docs/airdrop-addon-api.md).
            let state = self.shared.lock().unwrap_or_else(|e| e.into_inner()).state;
            self.emit("StateChanged", &(state, "", "")).await;
            return Ok(());
        }
        self.set_state("starting", "", "").await;
        if let Err(e) = self.acquire_radio().await {
            self.set_state("idle", "", "").await;
            return Err(e);
        }
        self.active = true;
        self.name = if o.name.is_empty() { hostname() } else { o.name };
        self.save_dir = o.save_dir.proc_path();
        self.save_dir_display = o.save_dir.display;
        self.save_dir_fd = Some(o.save_dir.file);
        self.receiving = o.receive;
        if let Err(e) = self.start_receiver().await {
            self.teardown("start failed").await;
            return Err(e);
        }
        if self.discovery_enabled {
            self.start_discovery();
            self.ensure_ble();
        }
        let tx = self.tx.clone();
        self.sweeper = Some(
            tokio::spawn(async move {
                loop {
                    tokio::time::sleep(Duration::from_secs(15)).await;
                    if tx.send(Cmd::Sweep).await.is_err() {
                        break;
                    }
                }
            })
            .abort_handle(),
        );
        self.set_state("running", "", "").await;
        Ok(())
    }

    async fn acquire_radio(&mut self) -> Result<(), ApiError> {
        if self.last_link_loss.is_some_and(|at| at.elapsed() < LINK_LOSS_COOLDOWN) {
            return Err(ApiError::HelperFailure(
                "the radio link was just lost; try again in a few seconds".into(),
            ));
        }
        let radio = api::radio(&self.conn)
            .await
            .map_err(|e| ApiError::NoRadio(e.to_string()))?;
        let (lease, dict) = radio.acquire(0).await.map_err(map_owly_err)?;
        let link = match LinkInfo::from_dict(&dict) {
            Some(link) => link,
            None => {
                let _ = radio.release(lease).await;
                return Err(ApiError::NoRadio("owlyd returned no link".into()));
            }
        };
        self.radio = Some(radio.clone());
        self.lease = lease;
        let managed_monitor = link.managed_monitor;
        self.link = Some(link);
        // owlyd opened the single ICS reader while bringing awdl0 up; only now
        // may the firmware monitor go on (docs/airdrop-app-implementation-handoff.md).
        if !managed_monitor {
            if let Ok(Ok(())) =
                tokio::task::spawn_blocking(|| monitor::set(&monitor::station(), true)).await
            {
                self.monitor_on = true;
            } else {
                self.release_radio().await;
                return Err(ApiError::HelperFailure(
                    "enabling the firmware monitor failed".into(),
                ));
            }
        }
        self.link_watch = Some(
            tokio::spawn(watch_link(radio, lease, self.tx.clone())).abort_handle(),
        );
        if !self.power_save_was_on {
            let station = monitor::station();
            match tokio::task::spawn_blocking(move || power_save_off(&station)).await {
                Ok(Ok(true)) => self.power_save_was_on = true,
                Ok(Ok(false)) => {}
                Ok(Err(e)) => tracing::warn!("disabling Wi-Fi power_save: {e}"),
                Err(e) => tracing::warn!("disabling Wi-Fi power_save task failed: {e}"),
            }
        }
        Ok(())
    }

    async fn release_radio(&mut self) {
        if let Some(w) = self.link_watch.take() {
            w.abort();
        }
        if self.monitor_on {
            if let Ok(Err(e)) =
                tokio::task::spawn_blocking(|| monitor::set(&monitor::station(), false)).await
            {
                tracing::warn!("disabling the firmware monitor: {e}");
            }
            self.monitor_on = false;
        }
        if let Some(radio) = self.radio.take() {
            if self.lease != 0 {
                if let Err(e) = radio.release(self.lease).await {
                    tracing::warn!("releasing the lease: {e}");
                }
            }
        }
        self.lease = 0;
        self.link = None;
        if self.power_save_was_on {
            self.power_save_was_on = false;
            let station = monitor::station();
            match tokio::task::spawn_blocking(move || power_save_restore(&station)).await {
                Ok(Err(e)) => tracing::warn!("restoring Wi-Fi power_save: {e}"),
                Err(e) => tracing::warn!("restoring Wi-Fi power_save task failed: {e}"),
                Ok(Ok(())) => {}
            }
        }
    }

    async fn set_receive(&mut self, enable: bool, dir: AuthorizedPath) {
        let changed = self.save_dir_display != dir.display;
        if changed || enable != self.receiving {
            tracing::info!(
                enable,
                was_receiving = self.receiving,
                dir_changed = changed,
                dir = %dir.display.display(),
                "set_receive"
            );
        }
        if changed {
            if self.receiving {
                self.set_receive_disabled().await;
            }
            self.save_dir = dir.proc_path();
            self.save_dir_display = dir.display;
            self.save_dir_fd = Some(dir.file);
        }
        if enable == self.receiving {
            return;
        }
        self.receiving = enable;
        if enable {
            if self.radio.is_some() {
                if let Err(e) = self.start_receiver().await {
                    tracing::warn!("enabling receive: {e:?}");
                    self.receiving = false;
                }
            }
        } else {
            self.set_receive_disabled().await;
        }
    }

    async fn set_receive_disabled(&mut self) {
        self.receiving = false;
        let had_mdns = self.mdns_guard.is_some() && self.radio.is_some();
        // Settle sessions before stopping the receiver.
        for (_sid, req) in std::mem::take(&mut self.pending_offers) {
            req.decline();
        }
        for (_sid, cancel) in std::mem::take(&mut self.recv_cancels) {
            cancel.cancel();
        }
        self.stop_receiver();
        for (_id, sid) in std::mem::take(&mut self.recv_ids) {
            self.recv_totals.remove(&sid);
            self.emit("SessionEnded", &(sid, "cancelled", "", "")).await;
        }
        if had_mdns {
            tokio::time::sleep(Duration::from_millis(120)).await;
        }
    }

    /// Binds the receiver and registers mDNS when receiving is on. Discovery for
    /// sending runs separately and is unaffected.
    async fn start_receiver(&mut self) -> Result<(), ApiError> {
        if !self.receiving || !self.receiver_tasks.is_empty() {
            return Ok(());
        }
        let link = self
            .link
            .clone()
            .ok_or_else(|| ApiError::NotStarted("no link".into()))?;
        let ip = link_ip(&link)?;
        let addr = SocketAddrV6::new(ip, RECEIVE_PORT, 0, link.index);
        let mut cfg = RecvConfig::new(self.name.clone());
        cfg.model_name = "Sailfish".into();
        cfg.rx_quirks = rx_quirks().clone();
        let (receiver, mut events) = Receiver::bind(
            addr,
            &self.identity,
            Options::new(cfg, self.save_dir_display.clone()),
        )
        .await
        .map_err(|e| ApiError::HelperFailure(e.to_string()))?;
        self.receiver_tasks
            .push(tokio::spawn(receiver.run()).abort_handle());

        self.register_mdns().await?;

        let tx = self.tx.clone();
        let save_dir = self.save_dir_display.clone();
        let loop_task = tokio::spawn(async move {
            let mut gate = ProgressGate(None);
            while let Some(ev) = events.recv().await {
                let cmd = match ev {
                    ReceiverEvent::Request(req) => Cmd::Incoming(
                        req.id,
                        req.ask.sender_computer_name.clone(),
                        req.ask.sender_model_name.clone(),
                        req,
                    ),
                    ReceiverEvent::Progress { id, received, total } => {
                        let complete = total == Some(received);
                        if !gate.allow(tokio::time::Instant::now(), complete) {
                            continue;
                        }
                        Cmd::RecvProgress(id, received, total)
                    }
                    ReceiverEvent::Received { id, paths } => {
                        // Off the actor: it walks and chowns what was saved.
                        let dir = save_dir.clone();
                        let written = tokio::task::spawn_blocking(move || finish_saved(&dir, &paths))
                            .await
                            .unwrap_or(0);
                        Cmd::RecvReceived(id, written)
                    }
                    ReceiverEvent::Failed { id, reason } => Cmd::RecvFailed(id, reason),
                    ReceiverEvent::Withdrawn { id } => Cmd::RecvWithdrawn(id),
                    _ => continue,
                };
                if tx.send(cmd).await.is_err() {
                    break;
                }
            }
        });
        self.receiver_tasks.push(loop_task.abort_handle());
        Ok(())
    }

    /// Registers the receiver's mDNS service with the burst for the current mode
    /// (slowed down while a send runs). Replaces any registration already held.
    async fn register_mdns(&mut self) -> Result<(), ApiError> {
        let link = self
            .link
            .clone()
            .ok_or_else(|| ApiError::NotStarted("no link".into()))?;
        let ip = link_ip(&link)?;
        // Stable across restarts, so a restarted add-on replaces its own mDNS entry
        // instead of leaving a stale duplicate in receivers' lists.
        let service_id = stable_service_id().map_err(ApiError::HelperFailure)?;
        let service = Service {
            instance: service_id.clone(),
            host: format!("mediashare-{service_id}"),
            port: RECEIVE_PORT,
            addr: ip,
            flags: 0x089,
        };
        let sending = !self.send_tasks.is_empty();
        let base = link.announce.map(|a| mdns::Burst {
            count: a.count,
            interval: a.interval,
            pause: a.pause,
        });
        let registration = Mdns::new(link.index)
            .with_burst(mdns_burst(base, sending))
            .register(service)
            .await
            .map_err(|e| ApiError::HelperFailure(e.to_string()))?;
        self.mdns_guard = Some(registration);
        self.mdns_reduced = sending;
        Ok(())
    }

    /// Switches the announce burst between the normal and the send-time rate on the
    /// running registration. The service stays published (no goodbye), so a Mac keeps
    /// our listing across the change.
    async fn sync_mdns_rate(&mut self) {
        let sending = !self.send_tasks.is_empty();
        if self.mdns_guard.is_none() || self.mdns_reduced == sending {
            return;
        }
        let base = self.link.as_ref().and_then(|l| l.announce).map(|a| mdns::Burst {
            count: a.count,
            interval: a.interval,
            pause: a.pause,
        });
        // Radio carries the records itself: nothing to change.
        if base.is_some() {
            if let Some(reg) = self.mdns_guard.as_ref() {
                reg.set_burst(mdns_burst(base, sending));
            }
        }
        self.mdns_reduced = sending;
    }

    /// A send ended: restore the announce rate, give peers a fresh lease on their
    /// listing (nothing refreshed them while discovery was paused, so a send longer
    /// than PEER_TTL would otherwise let the next Sweep drop the receiver before
    /// rediscovery runs), and resume discovery.
    async fn resume_after_transfer(&mut self) {
        if self.recv_ids.is_empty() && self.pending_offers.is_empty() && self.send_tasks.is_empty() {
            let now = tokio::time::Instant::now();
            for at in self.peer_seen.values_mut() {
                *at = now;
            }
            self.start_discovery();
        }
    }

    async fn resume_after_send(&mut self) {
        self.sync_mdns_rate().await;
        self.resume_after_transfer().await;
    }

    fn stop_receiver(&mut self) {
        for h in self.receiver_tasks.drain(..) {
            h.abort();
        }
        self.mdns_guard = None;
        self.mdns_reduced = false;
    }

    /// Starts the BlueZ wake-up advert in the background. Registration can take
    /// seconds; awaiting it on the actor made Send exceed the client's D-Bus
    /// timeout. The send's /Discover knock already retries for 30 s, so it starts
    /// at once and the advert joins when ready (`Cmd::BleReady`).
    fn ensure_ble(&mut self) {
        if self.discovery_ble.is_some() || self.ble_pending.is_some() {
            return;
        }
        let tx = self.tx.clone();
        self.ble_requests += 1;
        let request = self.ble_requests;
        tokio::spawn(async move {
            let sid = stable_service_id().unwrap_or_default();
            let advert: std::io::Result<ble::Registration> = async {
                let adapter = ble::BluezAdvertiser::new().await?;
                adapter.advertise(ble::advert_for_service_id(&sid)?).await
            }
            .await;
            let advert = match advert {
                Ok(a) => Some(a),
                Err(e) => {
                    tracing::info!("not advertising over Bluetooth: {e}");
                    None
                }
            };
            let _ = tx.send(Cmd::BleReady(request, advert)).await;
        });
        self.ble_pending = Some(request);
    }

    async fn set_discovery_enabled(&mut self, enable: bool) {
        self.discovery_enabled = enable;
        if enable {
            if self.radio.is_some() {
                self.start_discovery();
                self.ensure_ble();
            }
        } else {
            if let Some(d) = self.discovery.take() {
                d.abort();
            }
            if self.send_tasks.is_empty() {
                self.discovery_ble = None;
                self.ble_pending = None;
            }
        }
    }

    fn start_discovery(&mut self) {
        if !self.discovery_enabled
            || self.radio.is_none()
            || self.discovery.is_some()
            || !self.send_tasks.is_empty()
            || !self.recv_ids.is_empty()
            || !self.pending_offers.is_empty()
        {
            return;
        }
        let Some(link) = self.link.clone() else { return };
        let index = link.index;
        let tx = self.tx.clone();
        let radio = self.radio.clone();
        let disc_name = self.name.clone();
        let task = tokio::spawn(async move {
            // When each peer was last /Discover-ed, and whether it answered.
            let mut tried: HashMap<String, (tokio::time::Instant, bool)> = HashMap::new();
            let due = |tried: &HashMap<String, (tokio::time::Instant, bool)>, key: &str| {
                tried.get(key).is_none_or(|(at, ok)| {
                        at.elapsed() >= if *ok { REDISCOVER_OK } else { REDISCOVER_FAILED }
                    })
            };
            let sender = match Sender::new(sender::Config::new(
                disc_name,
                stable_service_id()
                    .or_else(|_| random_service_id())
                    .unwrap_or_default(),
            )) {
                Ok(s) => s,
                Err(e) => {
                    tracing::warn!("discovery sender: {e}");
                    return;
                }
            };
            let mut browse = match Mdns::new(index).browse().await {
                Ok(b) => b,
                Err(e) => {
                    tracing::warn!("mDNS browse: {e}");
                    return;
                }
            };
            loop {
                tokio::select! {
                    ev = browse.events.recv() => {
                        match ev {
                            Some(BrowseEvent::Found(found)) => {
                                let addr = SocketAddrV6::new(found.addr, found.port, 0, index);
                                if !due(&tried, &found.instance) { continue }
                                let answer = sender.discover(addr).await;
                                if tried.len() >= 256 && !tried.contains_key(&found.instance) {
                                    tried.retain(|_, (at, _)| at.elapsed() < REDISCOVER_OK);
                                    if tried.len() >= 256 { continue }
                                }
                                tried.insert(found.instance.clone(), (tokio::time::Instant::now(), matches!(answer, Ok(Some(_)))));
                                if let Ok(Some(r)) = answer {
                                    let _ = tx.send(Cmd::PeerFound(Listed {
                                        id: addr.ip().to_string(),
                                        name: r.computer_name,
                                        model: r.model_name.clone().unwrap_or_default(),
                                        addr,
                                        flags: found.flags,
                                    })).await;
                                }
                            }
                            _ => {}
                        }
                    }
                    _ = tokio::time::sleep(Duration::from_secs(2)) => {
                        if let Some(radio) = &radio {
                            if let Ok(peers) = radio.peers().await {
                                for p in peers {
                                    let Some(mac) = p.get("mac")
                                        .and_then(|v| v.downcast_ref::<String>().ok())
                                        .and_then(|s| s.parse::<MacAddr>().ok())
                                    else { continue };
                                    let addr = SocketAddrV6::new(mac.link_local(), AIRDROP_PORT, 0, index);
                                    let key = mac.to_string();
                                    if !due(&tried, &key) { continue }
                                    let answer = sender.discover(addr).await;
                                    if tried.len() >= 256 && !tried.contains_key(&key) {
                                        tried.retain(|_, (at, _)| at.elapsed() < REDISCOVER_OK);
                                        if tried.len() >= 256 { continue }
                                    }
                                    tried.insert(key, (tokio::time::Instant::now(), matches!(answer, Ok(Some(_)))));
                                    if let Ok(Some(r)) = answer {
                                        let _ = tx.send(Cmd::PeerFound(Listed {
                                            id: addr.ip().to_string(),
                                            name: r.computer_name,
                                            model: r.model_name.clone().unwrap_or_default(),
                                            addr,
                                            flags: RECEIVER_FLAGS | SUPPORTS_DVZIP,
                                        })).await;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        });
        self.discovery = Some(task.abort_handle());
    }

    async fn start_send(
        &mut self,
        name: String,
        files: Vec<OpenFile>,
        urls: Vec<String>,
    ) -> Result<String, ApiError> {
        if self.radio.is_none() {
            return Err(ApiError::NotStarted("AirDrop is not started".into()));
        }
        if !self.active {
            return Err(ApiError::NotStarted("session not started".into()));
        }
        if !self.send_tasks.is_empty() {
            return Err(ApiError::Busy("an AirDrop send is already in progress".into()));
        }
        let target = self
            .find_peer(&name)
            .ok_or_else(|| ApiError::NotFound(format!("no AirDrop receiver named {name:?}")))?;
        let sid = format!("s{}", self.next_id());

        let payload = if !urls.is_empty() {
            Payload::Urls(urls)
        } else {
            Payload::OpenFiles(files.clone())
        };
        // Diagnostic A/B knob (set in a systemd drop-in, off by default): upload gzip
        // instead of DVZip, to compare how the receiver draws its progress.
        let flags = if diag_flag("AIRDROPD_FORCE_GZIP") {
            target.flags & !SUPPORTS_DVZIP
        } else {
            target.flags
        };
        let addr = target.addr;
        let sender_name = self.name.clone();

        // Dropping the task cancels in-flight /Discover and its child browser.
        if let Some(discovery) = self.discovery.take() {
            discovery.abort();
        }
        // The session's existing wake advert also covers this send.
        self.ensure_ble();

        let tx = self.tx.clone();
        let sid2 = sid.clone();
        let handle = tokio::spawn(async move {
            // Sizing the files touches the disk; keep it off the actor.
            let original_total = tokio::task::spawn_blocking(move || {
                files
                    .iter()
                    .filter_map(|p| p.file.metadata().ok().map(|m| m.len()))
                    .fold(0u64, u64::saturating_add)
            })
            .await
            .unwrap_or(0);
            let res = run_send(sender_name, addr, flags, payload, original_total, &sid2, &tx).await;
            let _ = tx.send(Cmd::SendOutcome(sid2, res)).await;
        });
        self.send_tasks.insert(sid.clone(), handle.abort_handle());
        self.sync_mdns_rate().await;
        Ok(sid)
    }

    fn find_peer(&self, name: &str) -> Option<Listed> {
        if name.is_empty() {
            return self.peers.values().next().cloned();
        }
        self.peers
            .values()
            .find(|p| same_name(name, &p.name) || p.id == name)
            .cloned()
    }

    async fn incoming(&mut self, id: u64, req: Request) {
        let sid = format!("r{}", self.next_id());
        self.recv_ids.insert(id, sid.clone());
        let (from_name, from_model) = (
            req.ask.sender_computer_name.clone(),
            req.ask.sender_model_name.clone(),
        );
        let mut total: u64 = 0;
        let files: Vec<serde_json::Value> = match &req.ask.offer {
            Offer::Files(files) => files
                .iter()
                .map(|f| {
                    let size = f.size.unwrap_or(0);
                    total = total.saturating_add(size);
                    serde_json::json!({"name": f.name, "size": size, "type": f.file_type})
                })
                .collect(),
            Offer::Urls(urls) => urls
                .iter()
                .map(|u| serde_json::json!({"name": u, "size": 0, "type": "url"}))
                .collect(),
        };
        self.recv_totals.insert(sid.clone(), total);
        self.pending_offers.insert(sid.clone(), req);
        let from_json = serde_json::json!({"name": from_name, "model": from_model}).to_string();
        let files_json = serde_json::Value::Array(files).to_string();
        self.emit("IncomingOffer", &(sid, from_json, files_json)).await;
    }

    async fn cancel(&mut self, sid: String) {
        if let Some(h) = self.send_tasks.remove(&sid) {
            h.abort();
            self.emit("SessionEnded", &(sid, "cancelled", "", "")).await;
            self.resume_after_send().await;
        } else if let Some(req) = self.pending_offers.remove(&sid) {
            req.decline();
            self.recv_totals.remove(&sid);
            self.recv_ids.retain(|_, s| *s != sid); // one terminal event only
            self.emit("SessionEnded", &(sid, "cancelled", "", "")).await;
            self.resume_after_transfer().await;
        } else if let Some(cancel) = self.recv_cancels.remove(&sid) {
            cancel.cancel();
            self.recv_totals.remove(&sid);
            self.recv_ids.retain(|_, s| *s != sid); // one terminal event only
            self.emit("SessionEnded", &(sid, "cancelled", "", "")).await;
            self.resume_after_transfer().await;
        }
    }

    /// Stops transfers and advertisements, drops the receiver and mDNS, then
    /// releases the lease — in that order, so the radio is free last.
    async fn teardown(&mut self, reason: &'static str) {
        if !self.active && self.radio.is_none() && self.lease == 0 {
            // Every Stop needs its idle acknowledgement, including after a restart.
            self.set_state("idle", "", reason).await;
            return;
        }
        self.active = false;
        self.set_state("stopping", "", reason).await;
        for (sid, h) in std::mem::take(&mut self.send_tasks) {
            h.abort();
            self.emit("SessionEnded", &(sid, "cancelled", "", "")).await;
        }
        for (_sid, req) in std::mem::take(&mut self.pending_offers) {
            req.decline();
        }
        for (_sid, cancel) in std::mem::take(&mut self.recv_cancels) {
            cancel.cancel();
        }
        self.discovery_ble = None; // unregisters the advert
        self.ble_pending = None; // a registration still in flight is dropped on arrival
        if let Some(d) = self.discovery.take() {
            d.abort();
        }
        self.stop_receiver();
        self.recv_ids.clear();
        self.recv_totals.clear();
        for id in self.peers.keys().cloned().collect::<Vec<_>>() {
            self.emit("PeerLost", &(id,)).await;
        }
        self.peers.clear();
        self.peer_seen.clear();
        if let Some(s) = self.sweeper.take() {
            s.abort();
        }
        // The mDNS goodbye goes out on awdl0 from the dropped registration's
        // task; let it leave before the lease release takes awdl0 down, or
        // receivers keep a stale entry for the records' TTL (75 min).
        tokio::time::sleep(Duration::from_millis(300)).await;
        self.release_radio().await;
        self.receiving = false;
        self.set_state("idle", "", reason).await;
    }
}

/// The receiver experiments named in `AIRDROPD_RX_QUIRKS` (comma separated, see
/// docs/airdrop-ios-receive-diagnosis.md), read once. Unset or empty: none, the
/// receiver behaves as it always has.
fn rx_quirks() -> &'static RxQuirks {
    static QUIRKS: std::sync::OnceLock<RxQuirks> = std::sync::OnceLock::new();
    QUIRKS.get_or_init(|| {
        let list = std::env::var("AIRDROPD_RX_QUIRKS").unwrap_or_default();
        parse_rx_quirks(&list)
    })
}

fn parse_rx_quirks(list: &str) -> RxQuirks {
    let (quirks, unknown) = RxQuirks::parse(list);
    for entry in &unknown {
        tracing::warn!("AIRDROPD_RX_QUIRKS: ignoring {entry:?}, not a known quirk or a bad value");
    }
    if quirks != RxQuirks::default() {
        tracing::info!("AIRDROPD_RX_QUIRKS: receiver experiments on: {quirks:?}");
    }
    quirks
}

/// A diagnostic switch from the environment: set and not `0` or empty.
fn diag_flag(name: &str) -> bool {
    std::env::var_os(name).is_some_and(|v| !v.is_empty() && v != "0")
}

/// An owlyd `StateChanged` that says our lease is over.
fn lease_ended(ours: u64, event_lease: u64, state: &str) -> bool {
    event_lease == ours && matches!(state, "idle" | "stopping")
}

/// The lease owlyd reports now is not ours (0 means none): it ended without a signal
/// reaching us, or another session took the radio.
fn lease_replaced(ours: u64, current: u64) -> bool {
    current != ours
}

fn link_poll_interval(recovering: bool) -> Duration {
    if recovering { Duration::from_millis(200) } else { LINK_POLL }
}

/// Tells the actor when owlyd ends our radio lease: the link was lost, the lease
/// ran out, or owlyd went away. Without it the session would keep reporting
/// `running` with nothing arriving. It watches the `StateChanged` signal and, as a
/// backstop for a missed signal, checks the lease every few seconds.
async fn watch_link(radio: RadioProxy<'static>, lease: u64, tx: mpsc::Sender<Cmd>) {
    let mut states = match radio.receive_radio_state().await {
        Ok(s) => Some(s),
        Err(e) => {
            tracing::warn!("not watching owlyd's signals, polling only: {e}");
            None
        }
    };
    let mut tick = tokio::time::interval(LINK_POLL);
    tick.set_missed_tick_behavior(tokio::time::MissedTickBehavior::Delay);
    let mut unanswered = 0u32;
    let why = loop {
        tokio::select! {
            event = async {
                match &mut states {
                    Some(s) => s.next().await,
                    None => std::future::pending().await,
                }
            } => match event {
                Some(signal) => {
                    if let Ok(args) = signal.args() {
                        if lease_ended(lease, args.lease, &args.state) {
                            break if args.reason.is_empty() {
                                "the radio lease ended".to_string()
                            } else {
                                format!("the radio lease ended: {}", args.reason)
                            };
                        }
                    }
                }
                None => states = None, // stream closed: fall back to polling
            },
            _ = tick.tick() => match radio.lease().await {
                Ok(current) => {
                    unanswered = 0;
                    if lease_replaced(lease, current) {
                        break "the radio lease is no longer ours".to_string();
                    }
                    let recovering = match tokio::task::spawn_blocking(monitor::renew).await
                        .map_err(|e| e.to_string()).and_then(|r| r.map_err(|e| e.to_string())) {
                        Ok(recovering) => recovering,
                        Err(error) => break format!("RF-preserving monitor lease lost: {error}"),
                    };
                    let period = link_poll_interval(recovering);
                    if tick.period() != period {
                        tick = tokio::time::interval(period);
                        tick.set_missed_tick_behavior(tokio::time::MissedTickBehavior::Delay);
                        tick.reset();
                    }
                }
                Err(e) => {
                    unanswered += 1;
                    if unanswered >= LINK_POLL_FAILURES {
                        break format!("the radio service stopped answering: {e}");
                    }
                }
            },
        }
    };
    let _ = tx.send(Cmd::LinkLost(lease, why)).await;
}

/// Runs one send, forwarding scaled progress. Returns the outcome or an error
/// string.
async fn run_send(
    name: String,
    addr: SocketAddrV6,
    flags: u32,
    payload: Payload,
    original_total: u64,
    sid: &str,
    tx: &mpsc::Sender<Cmd>,
) -> Result<Outcome, String> {
    let started = tokio::time::Instant::now();
    tracing::info!(session = sid, phase = "discover", original_bytes = original_total, "outgoing transfer");
    let service_id = stable_service_id()?;
    // owly's default /Ask wait is 20 s (sized for owly receivers, which decline
    // after 15 s); a Mac keeps its Accept prompt up far longer, so 20 s cut users
    // off mid-decision and reported it as "declined".
    let mut config = sender::Config::new(name, service_id);
    config.ask_timeout = ASK_WAIT;
    // Tell the receiver the uncompressed total in the /Upload `TotalBytes` header. With
    // 0 a Mac has no total to draw its progress ring against (device A/B 2026-11-12:
    // the ring was wrong with 0 and correct with the total). `AIRDROPD_NO_TOTAL_BYTES`
    // restores the old 0 for comparison.
    config.report_total_bytes = !diag_flag("AIRDROPD_NO_TOTAL_BYTES");
    tracing::info!(
        session = sid,
        total_bytes_header = config.report_total_bytes,
        force_gzip = diag_flag("AIRDROPD_FORCE_GZIP"),
        "outgoing transfer options"
    );
    let sender = Sender::new(config).map_err(|e| e.to_string())?;
    // A receiver opens its port only after our BLE advert has woken it (seconds
    // later); until then it refuses. Knock with /Discover until it answers, as
    // owly-cli's proven sender does, before the /Ask.
    let deadline = tokio::time::Instant::now() + Duration::from_secs(30);
    loop {
        match tokio::time::timeout(Duration::from_secs(3), sender.discover(addr)).await {
            Ok(Ok(Some(_))) => break,
            Ok(Ok(None)) => return Err("the receiver doesn't list us".into()),
            _ if tokio::time::Instant::now() < deadline => {
                tokio::time::sleep(Duration::from_millis(500)).await
            }
            Ok(Err(e)) => return Err(format!("receiver unreachable: {e}")),
            Err(_) => return Err("the receiver didn't open its port in time".into()),
        }
    }
    let (etx, mut erx) = mpsc::unbounded_channel::<Event>();
    // Stall watchdog state: ms since `started` of the last upload progress.
    let activity = Arc::new(AtomicU64::new(NOT_ARMED));
    let fwd_activity = activity.clone();
    let fwd_tx = tx.clone();
    let fwd_sid = sid.to_string();
    let forwarder = tokio::spawn(async move {
        let mut gate = ProgressGate(None);
        let mut accepted_at = None;
        let mut last_log = None;
        while let Some(event) = erx.recv().await {
            let now = tokio::time::Instant::now();
            match event {
                Event::Accepted => {
                    fwd_activity.store(started.elapsed().as_millis() as u64, Ordering::Relaxed);
                    accepted_at = Some(now);
                    tracing::info!(session = %fwd_sid, phase = "accepted", elapsed_ms = started.elapsed().as_millis() as u64, "outgoing transfer");
                }
                Event::Progress(p) => {
                    // Fully written: owly's own 60 s response timer takes over.
                    fwd_activity.store(
                        if p.sent == p.total { NOT_ARMED } else { started.elapsed().as_millis() as u64 },
                        Ordering::Relaxed,
                    );
                    // These are bytes written locally, not receiver-confirmed bytes.
                    let done = if p.total > 0 {
                        (p.sent as u128 * original_total as u128 / p.total as u128) as u64
                    } else { 0 };
                    if last_log.is_none_or(|last| now.duration_since(last) >= Duration::from_secs(2)) || p.sent == p.total {
                        tracing::info!(session = %fwd_sid, phase = "upload", written = p.sent, archive_bytes = p.total,
                            upload_ms = accepted_at.map(|at| now.duration_since(at).as_millis() as u64).unwrap_or(0), "outgoing transfer");
                        last_log = Some(now);
                    }
                    if gate.allow(now, p.sent == p.total) {
                        let _ = fwd_tx.send(Cmd::SendProgress(fwd_sid.clone(), done, original_total)).await;
                    }
                }
            }
        }
    });
    tracing::info!(session = sid, phase = "prepare-and-ask", "outgoing transfer");
    let asked = tokio::time::Instant::now();
    let watchdog = async {
        loop {
            tokio::time::sleep(STALL_CHECK).await;
            let now_ms = started.elapsed().as_millis() as u64;
            if stalled(activity.load(Ordering::Relaxed), now_ms, STALL_TIMEOUT) {
                break;
            }
        }
    };
    // Losing the race drops the send future: its TLS connection closes without a
    // completed body, so the receiver sees the transfer fail rather than hang.
    let result = tokio::select! {
        r = sender.send(addr, &payload, flags, Some(etx)) => r.map_err(|e| e.to_string()),
        () = watchdog => {
            tracing::warn!(session = sid, phase = "stalled", "outgoing transfer");
            Err(format!("the upload stalled: no data moved for {} s, so it was stopped", STALL_TIMEOUT.as_secs()))
        }
    };
    let outcome = result
        .map(|o| match o {
            // owly reports an /Ask timeout as Declined; nobody declined, so say so.
            Outcome::Declined if asked.elapsed() >= ASK_WAIT => {
                Outcome::Failed("no answer from the receiver before the request timed out".into())
            }
            o => o,
        });
    let _ = forwarder.await;
    tracing::info!(session = sid, phase = "finished", elapsed_ms = started.elapsed().as_millis() as u64,
        result = ?outcome, "outgoing transfer");
    outcome
}

/// Maps an owlyd D-Bus error to ours.
fn map_owly_err(e: zbus::Error) -> ApiError {
    if api::unreachable(&e) {
        return ApiError::NoRadio("the AirDrop radio service (owlyd) is not running".into());
    }
    match api::api_error(&e) {
        Some(("Busy", m)) => ApiError::Busy(m),
        Some(("NotNow", m)) => ApiError::NotAssociated(m),
        Some(("NoRadio", m)) => ApiError::NoRadio(m),
        Some(("NotAuthorized", m)) => ApiError::HelperFailure(m),
        _ => ApiError::HelperFailure(e.to_string()),
    }
}

fn link_ip(link: &LinkInfo) -> Result<Ipv6Addr, ApiError> {
    link.address
        .split('%')
        .next()
        .unwrap_or(&link.address)
        .parse::<Ipv6Addr>()
        .map_err(|e| ApiError::NoRadio(format!("bad link address {}: {e}", link.address)))
}

fn hostname() -> String {
    nix::unistd::gethostname()
        .ok()
        .and_then(|h| h.into_string().ok())
        .unwrap_or_else(|| "Sailfish".into())
}

/// One device ID for receiver mDNS and outgoing SenderID, kept across restarts.
fn stable_service_id() -> Result<String, String> {
    let path = state_dir().join("service-id");
    if let Ok(id) = std::fs::read_to_string(&path) {
        let id = id.trim().to_string();
        if id.len() == 12 && id.bytes().all(|b| b.is_ascii_hexdigit()) {
            return Ok(id);
        }
    }
    let id = random_service_id()?;
    std::fs::create_dir_all(state_dir()).map_err(|e| e.to_string())?;
    std::fs::write(&path, &id).map_err(|e| e.to_string())?;
    Ok(id)
}

fn random_service_id() -> Result<String, String> {
    let mut bytes = [0u8; 6];
    getrandom::fill(&mut bytes).map_err(|e| e.to_string())?;
    Ok(mdns::service_id(bytes))
}

/// Straight and curly apostrophes match alike, as owly-cli does.
fn same_name(a: &str, b: &str) -> bool {
    let plain = |c| if matches!(c, '‘' | '’') { '\'' } else { c };
    a.chars().map(plain).eq(b.chars().map(plain))
}

fn state_dir() -> PathBuf {
    std::env::var_os("STATE_DIRECTORY")
        .map(PathBuf::from)
        .unwrap_or_else(|| PathBuf::from("/var/lib/mediashare-airdropd"))
}

#[tokio::main]
async fn main() -> ExitCode {
    tracing_subscriber::fmt()
        .with_env_filter(
            tracing_subscriber::EnvFilter::try_from_default_env().unwrap_or_else(|_| "info".into()),
        )
        .with_writer(std::io::stderr)
        .with_ansi(false)
        .init();
    // owly-airdrop's TLS uses rustls with the ring provider.
    let _ = rustls::crypto::ring::default_provider().install_default();

    let identity = match Identity::load_or_generate(&state_dir()) {
        Ok(i) => i,
        Err(e) => {
            tracing::error!("TLS identity: {e}");
            return ExitCode::from(1);
        }
    };

    let conn = match zbus::connection::Builder::system().and_then(|b| Ok(b)) {
        Ok(b) => match b.build().await {
            Ok(c) => c,
            Err(e) => {
                tracing::error!("connecting to the system bus: {e}");
                return ExitCode::from(1);
            }
        },
        Err(e) => {
            tracing::error!("system bus: {e}");
            return ExitCode::from(1);
        }
    };

    let shared = Arc::new(Mutex::new(Shared { state: "idle" }));
    let (tx, mut rx) = mpsc::channel::<Cmd>(32);
    let object = AirDrop {
        tx: tx.clone(),
        shared: shared.clone(),
        conn: conn.clone(),
    };
    if let Err(e) = conn.object_server().at(PATH, object).await {
        tracing::error!("serving {PATH}: {e}");
        return ExitCode::from(1);
    }
    if let Err(e) = conn.request_name(NAME).await {
        tracing::error!("taking {NAME}: {e}");
        return ExitCode::from(1);
    }
    tracing::info!("serving {NAME}");

    // Recovery: a previous run that crashed may have left the monitor on. owlyd
    // has already ended that lease (owner-gone); turn the monitor off if idle.
    if let Ok(radio) = api::radio(&conn).await {
        if radio.current_state().await.map(|s| s == "idle").unwrap_or(false) {
            match tokio::task::spawn_blocking(|| monitor::set(&monitor::station(), false)).await {
                Ok(Ok(())) => tracing::info!("recovery: firmware monitor is off"),
                other => tracing::info!("recovery: monitor off not applied: {other:?}"),
            }
        }
    }

    let mut session = Session::new(conn.clone(), tx.clone(), shared.clone(), identity);

    // SIGTERM/SIGINT: tear down and release the lease before exiting.
    let sig_tx = tx.clone();
    tokio::spawn(async move {
        use tokio::signal::unix::{SignalKind, signal};
        let (Ok(mut term), Ok(mut int)) = (signal(SignalKind::terminate()), signal(SignalKind::interrupt())) else {
            tracing::error!("cannot install signal handlers");
            return;
        };
        tokio::select! {
            _ = term.recv() => {}
            _ = int.recv() => {}
        }
        let (reply, done) = oneshot::channel();
        let _ = sig_tx.send(Cmd::Stop(reply)).await;
        // Exit only once teardown (goodbye, monitor off, lease release) is done.
        let _ = tokio::time::timeout(Duration::from_secs(5), done).await;
        std::process::exit(0);
    });

    while let Some(cmd) = rx.recv().await {
        session.handle(cmd).await;
    }
    ExitCode::SUCCESS
}

/// The MediaTek firmware monitor (RX of AWDL frames): the vendor command the
/// proven test scripts send as `vq wlan0 ce7 5d 01|00`, over owly-radio's netlink.
mod monitor {
    use owly_radio::netlink::{Attrs, Genl};

    const CMD_VENDOR: u8 = 103;
    const ATTR_IFINDEX: u16 = 3;
    const ATTR_VENDOR_ID: u16 = 195;
    const ATTR_VENDOR_SUBCMD: u16 = 196;
    const ATTR_VENDOR_DATA: u16 = 197;
    const VENDOR_MTK: u32 = 0x0000_0CE7;
    const SUBCMD_MONITOR: u32 = 0x5d;

    /// The station interface, as radio.toml names it (else wlan0).
    pub fn station() -> String {
        owly_radio::config::Config::load(std::path::Path::new(owly_radio::config::CONFIG))
            .ok()
            .and_then(|c| c.station)
            .unwrap_or_else(|| "wlan0".into())
    }

    fn standalone() -> bool {
        owly_radio::config::Config::load(std::path::Path::new(owly_radio::config::CONFIG))
            .and_then(|c| c.mediatek_presence())
            .is_ok_and(|p| p == owly_radio::config::MediatekPresence::Standalone)
    }

    /// Whether the loaded driver has the monitor command, without touching the
    /// firmware: an out-of-range argument is rejected with EINVAL by the patched
    /// driver before anything is sent; a driver without the command answers
    /// EOPNOTSUPP. Cheap and safe to call while a session runs.
    pub fn supported(station: &str, standalone_presence: bool) -> std::io::Result<bool> {
        if standalone_presence || standalone() {
            return owly_radio::mediatek::standalone_supported(station);
        }
        if station_rf() {
            return rf_driver_supported(rf_status(station));
        }
        if standalone() {
            return owly_radio::mediatek::standalone_supported(station);
        }
        match request(station, 2) {
            Err(e) if e.raw_os_error() == Some(nix::libc::EINVAL) => Ok(true),
            Err(e) if e.raw_os_error() == Some(nix::libc::EOPNOTSUPP) => Ok(false),
            Err(e) => Err(e),
            Ok(()) => Ok(false), // something accepted an invalid argument: not ours
        }
    }

    fn rf_driver_supported(res: std::io::Result<RfState>) -> std::io::Result<bool> {
        match res {
            Ok(_) => Ok(true),
            Err(e) if e.raw_os_error() == Some(nix::libc::EOPNOTSUPP) => Ok(false),
            Err(e) => Err(e),
        }
    }

    pub fn set(station: &str, on: bool) -> std::io::Result<()> {
        if station_rf() {
            return set_rf(station, on);
        }
        if standalone() {
            // owlyd owns the standalone carrier, monitor and lease together.
            return Ok(());
        }
        request(station, on as u8)
    }

    // Explicit test setting; no automatic fallback to the legacy RF command.
    pub fn station_rf() -> bool {
        std::env::var_os("MEDIASHARE_AWDL_STATION_RF").is_some_and(|s| s == "1")
    }

    // Serialize Stop with in-flight renewal; a late renewal must not restart it.
    struct RfControl {
        running: bool,
        recovering: Option<std::time::Instant>,
        mode: (u8, u8),
    }
    static RF_RUNNING: std::sync::Mutex<RfControl> = std::sync::Mutex::new(RfControl {
        running: false, recovering: None, mode: (1, 0),
    });
    const RF_RECOVERY: std::time::Duration = std::time::Duration::from_secs(15);
    const RF_F_VISITS: u8 = 4;
    /// The one geometry run on a device (channel 36, 80 MHz). The driver decides which
    /// geometries it accepts (a table covering other channels, untested on a device);
    /// this constant only labels the rest as untested in the log.
    const VALIDATED_GEOMETRY: [u8; 16] = [0, 2, 36, 1, 1, 42, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0];

    fn preferred_rf_mode(pri_channel: u8) -> (u8, u8) {
        if pri_channel != 0 && !owly_radio::mediatek::airdrop_channel(pri_channel) {
            (2, RF_F_VISITS)
        } else {
            (1, 0)
        }
    }

    #[derive(Debug)]
    struct RfState([u8; 40]);
    impl RfState {
        /// Byte 7 is the start flags bitmask: bit 0 legacy (handler off), bit 1 observe
        /// (PN check counts only; mutually exclusive with bit 0), bit 2 off-channel visits
        /// permitted (`AWDL_RF_F_VISITS`, patch 0033).
        fn parse(bytes: &[u8]) -> std::io::Result<Self> {
            let data: [u8; 40] = bytes.try_into().map_err(|_| std::io::Error::other("Invalid op6 status length"))?;
            if data[0] != 1 || data[1] > 1 || data[2] > 60 || data[3] > 2
                || data[5] > 1 || data[6] > 1 || (data[7] & !7) != 0 || (data[7] & 3) == 3 {
                return Err(std::io::Error::other("Invalid op6 status layout"));
            }
            Ok(Self(data))
        }
        fn active(&self) -> bool { self.0[1] == 1 }
        fn pending(&self) -> bool { self.0[6] != 0 }
        /// The driver's own gate: it reports a valid snapshot only for geometries it accepts.
        fn geometry_valid(&self) -> bool {
            self.0[5] == 1 && !self.pending()
        }
        /// Run on the one geometry that has been tested on a device.
        fn validated(&self) -> bool {
            self.0[24..40] == VALIDATED_GEOMETRY
        }
        fn current_pri_channel(&self) -> u8 {
            self.0[26]
        }
        /// While owned, the geometry, RX format, and start flags must match the session's mode.
        fn compatible_with(&self, mode: (u8, u8)) -> bool {
            !self.active() || (self.0[3] == mode.0 && self.0[7] == mode.1 && (self.0[5] == 0 || self.0[8..24] == self.0[24..40]))
        }
        fn live_with(&self, mode: (u8, u8)) -> bool {
            self.active() && self.0[2] > 0 && self.0[3] == mode.0 && self.0[7] == mode.1
                && self.geometry_valid() && self.0[8..24] == self.0[24..40]
        }
        #[cfg(test)]
        fn compatible(&self) -> bool { self.compatible_with((1, 0)) }
        #[cfg(test)]
        fn live(&self) -> bool { self.live_with((1, 0)) }
    }

    #[cfg(test)]
    fn rf_payload(action: u8) -> std::io::Result<[u8; 5]> {
        rf_payload_mode(action, (1, 0))
    }

    fn rf_payload_mode(action: u8, mode: (u8, u8)) -> std::io::Result<[u8; 5]> {
        match action {
            0 | 2 => Ok([6, action, 0, 0, 0]),
            // Finite 15s lease; refresh on the 5s link poll.
            1 if (1..=2).contains(&mode.0) && (mode.1 & !RF_F_VISITS) == 0 => Ok([6, 1, 15, mode.0, mode.1]),
            _ => Err(std::io::Error::other("Invalid op6 action")),
        }
    }

    fn rf_request_mode(station: &str, action: u8, mode: (u8, u8)) -> std::io::Result<Vec<Vec<u8>>> {
        let ifindex = nix::net::if_::if_nametoindex(station).map_err(std::io::Error::from)?;
        let mut genl = Genl::open("nl80211")?;
        let mut attrs = Attrs::new();
        attrs.u32(ATTR_IFINDEX, ifindex).u32(ATTR_VENDOR_ID, VENDOR_MTK)
            .u32(ATTR_VENDOR_SUBCMD, 94).bytes(ATTR_VENDOR_DATA, &rf_payload_mode(action, mode)?);
        genl.request(CMD_VENDOR, 0, &attrs)
    }

    fn rf_request(station: &str, action: u8) -> std::io::Result<Vec<Vec<u8>>> {
        rf_request_mode(station, action, (1, 0))
    }

    fn rf_status(station: &str) -> std::io::Result<RfState> {
        let reply = rf_request(station, 2)?;
        let bytes = reply.iter().flat_map(|m| owly_radio::netlink::attrs(m))
            .find(|(kind, _)| *kind == ATTR_VENDOR_DATA)
            .and_then(|(_, data)| owly_radio::netlink::attrs(data).find(|(kind, _)| *kind == 4))
            .map(|(_, value)| value)
            .ok_or_else(|| std::io::Error::other("Missing op6 status"))?;
        RfState::parse(bytes)
    }

    fn set_rf(station: &str, on: bool) -> std::io::Result<()> {
        let mut running = RF_RUNNING.lock().map_err(|_| std::io::Error::other("RF control lock poisoned"))?;
        if on {
            running.recovering = None;
            let mut state = rf_status(station)?;
            for _ in 0..25 {
                if !state.pending() && (state.geometry_valid() || state.active()) {
                    break;
                }
                std::thread::sleep(std::time::Duration::from_millis(100));
                state = rf_status(station)?;
            }
            if state.active() || !state.geometry_valid() {
                return Err(std::io::Error::other(
                    "RF monitor busy, or the driver does not accept the current channel geometry"));
            }
            if !state.validated() {
                tracing::warn!("RF monitor on a channel geometry not yet tested on a device: {:02x?}",
                    &state.0[24..40]);
            }
            let preferred = preferred_rf_mode(state.current_pri_channel());
            // Preserve cleanup responsibility even if enable is queued then errors.
            running.running = true;
            running.mode = preferred;
            let mut start_res = rf_request_mode(station, 1, preferred);
            if let Err(ref e) = start_res {
                if preferred != (1, 0) && e.raw_os_error() == Some(nix::libc::EINVAL) {
                    tracing::info!("kernel op6 lacks visit flag ({e}); falling back to fixed RF monitor");
                    running.mode = (1, 0);
                    start_res = rf_request_mode(station, 1, (1, 0));
                }
            }
            let mode = running.mode;
            let enabled = start_res.and_then(|_| {
                if rf_status(station)?.live_with(mode) { Ok(()) }
                else { Err(std::io::Error::other("RF monitor did not become active")) }
            });
            if let Err(error) = enabled {
                running.running = false;
                running.recovering = None;
                running.mode = (1, 0);
                if let Err(stop) = rf_request(station, 0) {
                    tracing::error!("RF start failed ({error}); cleanup pending: {stop}");
                }
                return Err(error);
            }
        } else {
            running.running = false;
            running.recovering = None;
            running.mode = (1, 0);
            rf_request(station, 0)?;
            let mut state = rf_status(station)?;
            for _ in 0..6 {
                if !state.active() && !state.pending() {
                    return Ok(());
                }
                std::thread::sleep(std::time::Duration::from_millis(50));
                state = rf_status(station)?;
            }
            if state.active() || state.pending() {
                tracing::info!("RF monitor cleanup still pending after 300ms; kernel watchdog retains ownership");
            }
        }
        Ok(())
    }

    pub fn renew() -> std::io::Result<bool> {
        if !station_rf() { return Ok(false); }
        let mut running = RF_RUNNING.lock().map_err(|_| std::io::Error::other("RF control lock poisoned"))?;
        let station = station();
        let mode = running.mode;
        renew_owned(&mut running, std::time::Instant::now(),
            || rf_status(&station), || rf_request_mode(&station, 1, mode).map(|_| ()))?;
        Ok(running.running && running.recovering.is_some())
    }

    fn renew_owned(control: &mut RfControl, now: std::time::Instant,
        mut query: impl FnMut() -> std::io::Result<RfState>,
        mut refresh: impl FnMut() -> std::io::Result<()>) -> std::io::Result<()> {
        if !control.running { return Ok(()); }
        if control.recovering.is_some_and(|since| now.duration_since(since) >= RF_RECOVERY) {
            return Err(std::io::Error::new(std::io::ErrorKind::TimedOut, "RF scan recovery exceeded10s"));
        }
        let mode = control.mode;
        let state = query()?;
        if !state.compatible_with(mode) {
            return Err(std::io::Error::other("RF monitor geometry/format changed"));
        }
        // The kernel owns pending withdrawal; never renew it or reuse a busy snapshot.
        if !state.live_with(mode) {
            begin_recovery(control, now);
            if state.active() || !state.geometry_valid() { return Ok(()); }
        }
        if let Err(error) = refresh() {
            if matches!(error.raw_os_error(), Some(nix::libc::EBUSY) | Some(nix::libc::EAGAIN)) {
                begin_recovery(control, now);
                return Ok(());
            }
            return Err(error);
        }
        let confirmed = query()?;
        if !confirmed.compatible_with(mode) {
            return Err(std::io::Error::other("RF monitor confirmation geometry/format changed"));
        }
        if confirmed.live_with(mode) {
            if let Some(since) = control.recovering.take() {
                if (mode.1 & RF_F_VISITS) != 0 && now.duration_since(since) < std::time::Duration::from_secs(1) {
                    tracing::debug!("RF-preserving monitor resumed after off-channel visit");
                } else {
                    tracing::info!("RF-preserving monitor recovered after transient station context loss");
                }
            }
            Ok(())
        } else {
            begin_recovery(control, now);
            Ok(())
        }
    }

    fn begin_recovery(control: &mut RfControl, now: std::time::Instant) {
        if control.recovering.is_none() {
            control.recovering = Some(now);
            if (control.mode.1 & RF_F_VISITS) != 0 {
                tracing::debug!("RF-preserving monitor renewal deferred during off-channel visit/scan");
            } else {
                tracing::warn!("RF-preserving monitor paused; waiting up to10s for safe station context");
            }
        }
    }

    #[cfg(test)]
    mod rf_tests {
        use super::*;
        fn live() -> [u8; 40] {
            let mut value = [0;40]; value[0]=1; value[1]=1; value[2]=15; value[3]=1; value[5]=1;
            value[8..24].copy_from_slice(&VALIDATED_GEOMETRY); value[24..40].copy_from_slice(&VALIDATED_GEOMETRY); value
        }
        fn control(running: bool) -> RfControl { RfControl { running, recovering: None, mode: (1, 0) } }
        fn inactive() -> [u8;40] { let mut s=live(); s[1]=0; s[2]=0; s[3]=0; s }
        #[test]
        fn stop_cancels_recovery_without_any_driver_request() {
            let now=std::time::Instant::now();
            let mut c=control(false); c.recovering=Some(now);
            renew_owned(&mut c, now, || panic!("query after Stop"), || panic!("start after Stop")).unwrap();
        }
        #[test]
        fn scan_pending_then_clear_reacquires_only_after_safe_snapshot() {
            let now=std::time::Instant::now(); let mut c=control(true);
            let calls=std::cell::Cell::new(0);
            let mut pending=live(); pending[6]=1; pending[5]=0;
            renew_owned(&mut c, now, || RfState::parse(&pending), || panic!("renew pending disable")).unwrap();
            let mut ended=inactive(); ended[5]=0;
            renew_owned(&mut c, now+std::time::Duration::from_secs(2), || RfState::parse(&ended), || panic!("enable busy snapshot")).unwrap();
            let mut replies=std::collections::VecDeque::from([inactive(),live()]);
            renew_owned(&mut c, now+std::time::Duration::from_secs(5), || RfState::parse(&replies.pop_front().unwrap()), || {calls.set(calls.get()+1);Ok(())}).unwrap();
            assert_eq!(calls.get(),1); assert!(c.recovering.is_none());
        }
        #[test]
        fn recovery_deadline_cannot_be_extended_by_busy_or_pending_state() {
            let now=std::time::Instant::now(); let mut c=control(true);
            let mut pending=live(); pending[6]=1;
            renew_owned(&mut c, now, || RfState::parse(&pending), || panic!()).unwrap();
            renew_owned(&mut c, now+std::time::Duration::from_secs(5), || RfState::parse(&pending), || panic!()).unwrap();
            let error=renew_owned(&mut c, now+RF_RECOVERY, || panic!("query after deadline"), || panic!()).unwrap_err();
            assert_eq!(error.kind(),std::io::ErrorKind::TimedOut);
        }
        #[test]
        fn changed_geometry_and_transport_errors_fail_closed() {
            let now=std::time::Instant::now(); let mut c=control(true);
            // owned, and the current geometry is no longer the one the role started on
            let mut wrong=live(); wrong[26]=44;
            assert!(renew_owned(&mut c, now, || RfState::parse(&wrong), || panic!("wrong channel")).is_err());
            assert!(renew_owned(&mut c, now, || Err(std::io::Error::other("query failed")), || panic!()).is_err());
            assert!(renew_owned(&mut c, now, || RfState::parse(&live()), || Err(std::io::Error::from_raw_os_error(nix::libc::EIO))).is_err());
        }
        #[test]
        fn busy_admission_race_is_bounded_and_never_confused_with_success() {
            let now=std::time::Instant::now(); let mut c=control(true);
            renew_owned(&mut c, now, || RfState::parse(&inactive()), || Err(std::io::Error::from_raw_os_error(nix::libc::EBUSY))).unwrap();
            assert_eq!(c.recovering,Some(now));
            assert!(renew_owned(&mut c, now+RF_RECOVERY, || panic!(), || panic!()).is_err());
        }
        #[test]
        fn healthy_renewal_is_confirmed_and_missing_confirmation_stays_bounded() {
            let now=std::time::Instant::now(); let mut c=control(true);
            renew_owned(&mut c, now, || RfState::parse(&live()), || Ok(())).unwrap();
            assert!(c.recovering.is_none());
            let mut replies=std::collections::VecDeque::from([live(),inactive()]);
            renew_owned(&mut c, now, || RfState::parse(&replies.pop_front().unwrap()), || Ok(())).unwrap();
            assert_eq!(c.recovering,Some(now));
        }
        #[test]
        fn post_enable_geometry_change_is_a_failure_not_a_retry() {
            let now=std::time::Instant::now(); let mut c=control(true);
            let mut wrong=live(); wrong[26]=44;
            let mut replies=std::collections::VecDeque::from([inactive(),wrong]);
            assert!(renew_owned(&mut c, now, || RfState::parse(&replies.pop_front().unwrap()), || Ok(())).is_err());
        }

        #[test]
        fn rf_pending_cleanup_still_reports_supported_driver() {
            let mut pending = inactive();
            pending[5] = 0;
            pending[6] = 1;
            let state = RfState::parse(&pending).unwrap();
            assert!(!state.geometry_valid());
            assert!(rf_driver_supported(Ok(state)).unwrap());
            let unsupported = std::io::Error::from_raw_os_error(nix::libc::EOPNOTSUPP);
            assert!(!rf_driver_supported(Err(unsupported)).unwrap());
        }
        #[test]
        fn observed_scan_cleanup_window_recovers_before_unchanged_deadline() {
            let start=std::time::Instant::now();
            let simulate = |adaptive: bool| -> std::io::Result<std::time::Duration> {
                let mut c=control(true);
                let enabled=std::cell::Cell::new(false);
                let mut elapsed=std::time::Duration::ZERO;
                loop {
                    renew_owned(&mut c, start+elapsed, || {
                        let state=if enabled.get() {live()}
                            else if elapsed>=std::time::Duration::from_millis(7525) {inactive()}
                            else {let mut s=live();s[2]=0;s[5]=0;s[6]=1;s};
                        RfState::parse(&state)
                    }, || {enabled.set(true);Ok(())})?;
                    if c.recovering.is_none() {
                        assert!(enabled.get());
                        assert_eq!(super::super::link_poll_interval(false),super::super::LINK_POLL);
                        return Ok(elapsed);
                    }
                    elapsed+=if adaptive {super::super::link_poll_interval(true)}
                        else {super::super::LINK_POLL};
                }
            };
            assert!(simulate(true).unwrap() <= std::time::Duration::from_millis(7800));
            assert!(simulate(false).unwrap() <= std::time::Duration::from_secs(9));
        }
        #[test]
        fn recovery_polling_is_faster_only_during_recovery() {
            assert_eq!(super::super::link_poll_interval(false),std::time::Duration::from_secs(1));
            assert_eq!(super::super::link_poll_interval(true),std::time::Duration::from_millis(200));
        }
        #[test]
        fn commands_never_use_legacy_monitor_or_unbounded_lease() {
            assert_eq!(rf_payload(1).unwrap(), [6,1,15,1,0]);
            assert_eq!(rf_payload(0).unwrap(), [6,0,0,0,0]);
            assert_eq!(rf_payload(2).unwrap(), [6,2,0,0,0]);
            assert!(rf_payload(3).is_err());
        }
        fn geometry(pri: u8, sco: u8, width: u8, s1: u8, band: u8) -> [u8; 16] {
            [0, band, pri, sco, width, s1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0]
        }
        fn with_geometry(g: [u8; 16]) -> [u8; 40] {
            let mut v=live(); v[8..24].copy_from_slice(&g); v[24..40].copy_from_slice(&g); v
        }
        #[test]
        fn driver_gate_decides_which_geometries_are_accepted() {
            // validated, and geometries the driver accepts but nobody has run on a device
            let tested=RfState::parse(&live()).unwrap();
            assert!(tested.validated() && tested.geometry_valid() && tested.compatible() && tested.live());
            for g in [geometry(149,1,1,155,2), geometry(6,0,0,6,1), geometry(36,1,0,38,2),
                      geometry(100,1,1,106,2), geometry(13,3,0,11,1)] {
                let s=RfState::parse(&with_geometry(g)).unwrap();
                assert!(!s.validated(), "{g:?}");
                assert!(s.geometry_valid() && s.compatible() && s.live(), "{g:?}");
            }
            // the driver says the current geometry is not acceptable: not valid, not live
            let mut invalid=live(); invalid[5]=0; invalid[24..40].fill(0);
            let s=RfState::parse(&invalid).unwrap();
            assert!(!s.geometry_valid() && !s.live() && s.compatible());	// transient: recovery path
            // started on one geometry, now on another: incompatible and never live
            let mut moved=with_geometry(geometry(149,1,1,155,2)); moved[24..40].copy_from_slice(&geometry(6,0,0,6,1));
            let s=RfState::parse(&moved).unwrap();
            assert!(!s.compatible() && !s.live() && s.geometry_valid());
            // idle: any geometry the driver reports valid is fine, nothing to compare
            let mut idle=with_geometry(geometry(44,3,1,42,2)); idle[1]=0; idle[2]=0; idle[3]=0; idle[8..24].fill(0);
            let s=RfState::parse(&idle).unwrap();
            assert!(s.compatible() && s.geometry_valid() && !s.live());
            // a pending disable is never valid, whatever the geometry
            let mut pending=live(); pending[6]=1;
            assert!(!RfState::parse(&pending).unwrap().geometry_valid());
            // owned role with another RX format
            let mut rx=live(); rx[3]=2; assert!(!RfState::parse(&rx).unwrap().compatible());
        }
        #[test]
        fn start_flags_and_visit_mode_are_parsed_and_renewed() {
            let base=RfState::parse(&live()).unwrap();
            for flag in [0u8,1,2,4,5,6] {
                let mut v=live(); v[7]=flag;
                let s=RfState::parse(&v).unwrap();
                assert_eq!(s.active(), base.active(), "{flag}");
                assert_eq!(s.compatible(), flag==0, "{flag}");
                assert_eq!(s.live(), flag==0, "{flag}");
            }
            let mut idle=live(); idle[1]=0; idle[7]=2;
            let s=RfState::parse(&idle).unwrap();
            assert!(!s.active() && !s.live() && s.compatible());
            for flag in [3u8,7,8,255] {
                let mut bad=live(); bad[7]=flag; assert!(RfState::parse(&bad).is_err(),"{flag}");
            }
            assert_eq!(preferred_rf_mode(36), (2, RF_F_VISITS));
            assert_eq!(preferred_rf_mode(44), (1, 0));
            assert_eq!(preferred_rf_mode(6), (1, 0));
            assert_eq!(preferred_rf_mode(149), (1, 0));
            assert_eq!(rf_payload_mode(1, (2, RF_F_VISITS)).unwrap(), [6, 1, 15, 2, 4]);
            assert!(rf_payload_mode(1, (2, 1)).is_err());

            // Visit-enabled op6 session pauses cleanly during an in-flight op4 visit (snapshot_valid=0)
            // and renews 500 ms later once back on the home channel.
            let now = std::time::Instant::now();
            let mut c = RfControl { running: true, recovering: None, mode: (2, RF_F_VISITS) };
            let mut away = live(); away[3] = 2; away[7] = RF_F_VISITS; away[5] = 0; away[24..40].fill(0);
            renew_owned(&mut c, now, || RfState::parse(&away), || panic!("must not refresh while away")).unwrap();
            assert_eq!(c.recovering, Some(now));
            let mut back = live(); back[3] = 2; back[7] = RF_F_VISITS;
            let refreshed = std::cell::Cell::new(false);
            renew_owned(&mut c, now + std::time::Duration::from_millis(500), || RfState::parse(&back), || {
                refreshed.set(true);
                Ok(())
            }).unwrap();
            assert!(refreshed.get());
            assert!(c.recovering.is_none());
        }
        #[test]
        fn state_requires_live_lease_format_geometry_and_no_pending_disable() {
            let value=live(); assert!(RfState::parse(&value).unwrap().live());
            for index in [1,2,3,5,12,13,28,29] {
                let mut bad=value; bad[index]=0;
                assert!(!RfState::parse(&bad).unwrap().live(), "{index}");
            }
            let mut bad=value; bad[6]=1; assert!(!RfState::parse(&bad).unwrap().live());
            assert!(RfState::parse(&value[..39]).is_err());
            for index in [0,1,3,5,6,7] {
                let mut bad=value; bad[index]=255; assert!(RfState::parse(&bad).is_err());
            }
        }
    }

    fn request(station: &str, arg: u8) -> std::io::Result<()> {
        let ifindex = nix::net::if_::if_nametoindex(station).map_err(std::io::Error::from)?;
        let mut genl = Genl::open("nl80211")?;
        let mut a = Attrs::new();
        a.u32(ATTR_IFINDEX, ifindex)
            .u32(ATTR_VENDOR_ID, VENDOR_MTK)
            .u32(ATTR_VENDOR_SUBCMD, SUBCMD_MONITOR)
            .bytes(ATTR_VENDOR_DATA, &[arg]);
        genl.request(CMD_VENDOR, 0, &a).map(|_| ())
    }
}

/// Receive progress in the API's terms. The receiver counts compressed archive
/// bytes read (`received`) against the request's Content-Length (`length`).
/// With the offered size known (`offered` > 0) that is scaled to original
/// bytes, as the send path does; a chunked upload has no length to scale by, so
/// the archive bytes stand in, clamped to the offer. With the offer unknown the
/// numbers stay archive bytes against the Content-Length (total 0 if there is
/// none): honest, if a few percent off the file sizes.
fn scale_recv_progress(offered: u64, received: u64, length: Option<u64>) -> (u64, u64) {
    match (offered, length) {
        (0, Some(len)) => (received.min(len), len),
        (0, None) => (received, 0),
        (o, Some(len)) if len > 0 => {
            (((received as u128 * o as u128 / len as u128) as u64).min(o), o)
        }
        (o, _) => (received.min(o), o),
    }
}

/// After a receive: gives what was saved to the save directory's owner (the
/// add-on runs as root, the user's apps do not) and returns the bytes of the
/// saved files. Best effort: a failure is logged and never fails the transfer.
fn finish_saved(save_dir: &Path, paths: &[PathBuf]) -> u64 {
    use std::fs::File;
    use std::os::unix::fs::MetadataExt;
    let save_dir_path = save_dir;
    let save_dir = match File::open(save_dir_path) {
        Ok(dir) => dir,
        Err(e) => {
            tracing::warn!("cannot open save directory {}: {e}", save_dir_path.display());
            return paths.iter().fold(0, |total, path| total.saturating_add(count_tree(path)));
        }
    };
    let owner = save_dir.metadata().map(|m| (m.uid(), m.gid()));
    let (uid, gid) = match owner {
        Ok(o) => (Some(o.0), Some(o.1)),
        Err(e) => {
            tracing::warn!("cannot read the owner of {}: {e}", save_dir_path.display());
            (None, None)
        }
    };
    let mut bytes: u64 = 0;
    for path in paths {
        let Ok(relative) = path.strip_prefix(save_dir_path) else {
            tracing::warn!("refusing to chown a path outside the save directory: {}", path.display());
            continue;
        };
        bytes = bytes.saturating_add(chown_tree_at(&save_dir, relative, uid, gid));
    }
    bytes
}

fn count_tree(path: &Path) -> u64 {
    let Ok(meta) = std::fs::symlink_metadata(path) else {
        return 0;
    };
    if meta.file_type().is_symlink() {
        return 0;
    }
    if !meta.is_dir() {
        return meta.len();
    }
    std::fs::read_dir(path)
        .map(|entries| {
            entries.flatten().fold(0u64, |total, entry| {
                total.saturating_add(count_tree(&entry.path()))
            })
        })
        .unwrap_or(0)
}

/// Chowns a path below an already-open directory. Each component is opened with
/// O_NOFOLLOW, so a user cannot replace it with a symlink between checks.
fn chown_tree_at(dir: &std::fs::File, relative: &Path, uid: Option<u32>, gid: Option<u32>) -> u64 {
    use std::ffi::CString;
    use std::os::fd::{AsRawFd, FromRawFd};
    use std::os::unix::ffi::OsStrExt;

    let mut current = match dir.try_clone() {
        Ok(file) => file,
        Err(e) => {
            tracing::warn!("cannot clone save directory fd: {e}");
            return 0;
        }
    };
    for component in relative.components() {
        let std::path::Component::Normal(name) = component else {
            tracing::warn!("refusing non-normal saved path component: {}", relative.display());
            return 0;
        };
        let Ok(name) = CString::new(name.as_bytes()) else { return 0 };
        let fd = unsafe {
            nix::libc::openat(current.as_raw_fd(), name.as_ptr(),
                nix::libc::O_RDONLY | nix::libc::O_NOFOLLOW | nix::libc::O_NONBLOCK | nix::libc::O_CLOEXEC)
        };
        if fd < 0 {
            tracing::warn!("cannot safely open saved path {}: {}", relative.display(), std::io::Error::last_os_error());
            return 0;
        }
        current = unsafe { std::fs::File::from_raw_fd(fd) };
    }
    let meta = match current.metadata() {
        Ok(meta) => meta,
        Err(e) => {
            tracing::warn!("cannot stat saved path {}: {e}", relative.display());
            return 0;
        }
    };
    if uid.is_some() || gid.is_some() {
        let rc = unsafe { nix::libc::fchown(current.as_raw_fd(), uid.unwrap_or(!0), gid.unwrap_or(!0)) };
        if rc != 0 {
            tracing::warn!("cannot chown saved path {}: {}", relative.display(), std::io::Error::last_os_error());
        }
    }
    if meta.is_dir() {
        let mut bytes: u64 = 0;
        match std::fs::read_dir(format!("/proc/self/fd/{}", current.as_raw_fd())) {
            Ok(entries) => {
                for entry in entries.flatten() {
                    bytes = bytes.saturating_add(chown_tree_at(
                        &current,
                        Path::new(&entry.file_name()),
                        uid,
                        gid,
                    ));
                }
            }
            Err(e) => tracing::warn!("cannot list saved path {}: {e}", relative.display()),
        }
        bytes
    } else {
        meta.len()
    }
}

/// First/final progress is immediate; intermediate UI updates are bounded.
struct ProgressGate(Option<tokio::time::Instant>);

impl ProgressGate {
    fn allow(&mut self, now: tokio::time::Instant, complete: bool) -> bool {
        if complete || self.0.is_none_or(|last| now.duration_since(last) >= Duration::from_millis(250)) {
            self.0 = Some(now);
            true
        } else {
            false
        }
    }
}

fn iw_bin() -> &'static str {
    if std::path::Path::new("/usr/sbin/iw").exists() {
        "/usr/sbin/iw"
    } else {
        "iw"
    }
}

fn parse_power_save_on(stdout: &[u8]) -> Option<bool> {
    let text = std::str::from_utf8(stdout).ok()?;
    for line in text.lines() {
        if let Some(rest) = line.trim().strip_prefix("Power save:") {
            return match rest.trim() {
                "on" => Some(true),
                "off" => Some(false),
                _ => None,
            };
        }
    }
    None
}

fn run_iw(args: &[&str]) -> std::io::Result<std::process::Output> {
    let out = std::process::Command::new(iw_bin()).args(args).output()?;
    if !out.status.success() {
        let err = String::from_utf8_lossy(&out.stderr);
        return Err(std::io::Error::other(format!(
            "iw {} failed ({}): {}",
            args.join(" "),
            out.status,
            err.trim()
        )));
    }
    Ok(out)
}

/// Disable Wi-Fi power save on `iface` while AirDrop holds the radio.
/// Returns `Ok(true)` if power save was on and was turned off here.
fn power_save_off(iface: &str) -> std::io::Result<bool> {
    let out = run_iw(&["dev", iface, "get", "power_save"])?;
    match parse_power_save_on(&out.stdout) {
        Some(true) => {
            run_iw(&["dev", iface, "set", "power_save", "off"])?;
            tracing::info!("disabled Wi-Fi power_save on {iface}");
            Ok(true)
        }
        Some(false) => Ok(false),
        None => {
            let text = String::from_utf8_lossy(&out.stdout);
            Err(std::io::Error::other(format!(
                "unexpected iw power_save output on {iface}: {}",
                text.trim()
            )))
        }
    }
}

fn power_save_restore(iface: &str) -> std::io::Result<()> {
    run_iw(&["dev", iface, "set", "power_save", "on"])?;
    tracing::info!("restored Wi-Fi power_save on {iface}");
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn caller_path_must_resolve_inside_home() {
        use std::os::unix::fs::symlink;
        let root = std::env::temp_dir().join(format!("msad-path-test-{}", std::process::id()));
        std::fs::create_dir_all(root.join("home")).unwrap();
        std::fs::write(root.join("secret"), b"secret").unwrap();
        symlink(root.join("secret"), root.join("home/link")).unwrap();
        let home = std::fs::canonicalize(root.join("home")).unwrap();
        assert!(open_beneath(&home, home.to_str().unwrap(), true).is_ok());
        assert!(open_beneath(&home, root.join("home/link").to_str().unwrap(), false).is_err());
        assert!(open_beneath(&home, root.join("secret").to_str().unwrap(), false).is_err());
        std::fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn opened_send_file_survives_name_swap() {
        use std::io::Read;
        let root = std::env::temp_dir().join(format!("msad-swap-test-{}", std::process::id()));
        let home = root.join("home");
        std::fs::create_dir_all(&home).unwrap();
        let path = home.join("send.txt");
        std::fs::write(&path, b"original").unwrap();
        let opened = open_beneath(&home, path.to_str().unwrap(), false).unwrap();
        std::fs::rename(&path, home.join("old.txt")).unwrap();
        std::fs::write(&path, b"replacement").unwrap();
        let mut bytes = Vec::new();
        std::fs::File::open(opened.proc_path()).unwrap().read_to_end(&mut bytes).unwrap();
        assert_eq!(bytes, b"original");
        std::fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn hardware_presence_is_not_association() {
        use serde_json::json;
        assert!(!probe_associated(&json!({"hardware": true, "channel": null})));
        assert!(!probe_associated(&json!({"hardware": true, "channel": 44, "presence": "standalone"})));
        assert!(!probe_associated(&json!({"hardware": true, "channel": 44, "associated": false})));
        assert!(probe_associated(&json!({"hardware": true, "channel": null, "associated": true})));
        assert!(probe_associated(&json!({"hardware": true, "channel": 44})));
        assert!(!probe_associated(&json!({"hardware": false, "channel": 44})));
    }

    #[test]
    fn rx_quirks_default_to_none_and_ignore_what_they_do_not_know() {
        assert_eq!(parse_rx_quirks(""), RxQuirks::default());
        assert_eq!(parse_rx_quirks("no_such_quirk,min_transfer_ms=soon"), RxQuirks::default());
        let quirks = parse_rx_quirks("min_transfer_ms=1500, dedupe_resend=true,close_after_drain");
        assert_eq!(
            quirks,
            RxQuirks {
                min_transfer: Some(Duration::from_millis(1500)),
                dedupe_resend: true,
                close_after_drain: true,
                ..RxQuirks::default()
            }
        );
    }

    #[test]
    fn progress_is_bounded_but_completion_is_never_delayed() {
        let start = tokio::time::Instant::now();
        let mut gate = ProgressGate(None);
        assert!(gate.allow(start, false));
        assert!(!gate.allow(start + Duration::from_millis(100), false));
        assert!(!gate.allow(start + Duration::from_millis(249), false));
        assert!(gate.allow(start + Duration::from_millis(250), false));
        assert!(gate.allow(start + Duration::from_millis(251), true));
    }
    #[test]
    fn receive_progress_scales_only_when_the_offer_is_known() {
        // Known offer: archive bytes scaled to the original, clamped.
        assert_eq!(scale_recv_progress(1000, 500, Some(2000)), (250, 1000));
        assert_eq!(scale_recv_progress(1000, 2500, Some(2000)), (1000, 1000));
        // Known offer, chunked: archive bytes clamped to the offer.
        assert_eq!(scale_recv_progress(1000, 400, None), (400, 1000));
        assert_eq!(scale_recv_progress(1000, 4000, None), (1000, 1000));
        // Unknown offer: archive bytes against the Content-Length, or no total.
        assert_eq!(scale_recv_progress(0, 500, Some(2000)), (500, 2000));
        assert_eq!(scale_recv_progress(0, 500, None), (500, 0));
    }

    #[test]
    fn saved_files_are_counted_and_chowned_best_effort() {
        use std::os::unix::fs::MetadataExt;
        let dir = std::env::temp_dir().join(format!("msad-test-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(dir.join("album/sub")).unwrap();
        std::fs::write(dir.join("a.bin"), [0u8; 100]).unwrap();
        std::fs::write(dir.join("album/b.bin"), [0u8; 20]).unwrap();
        std::fs::write(dir.join("album/sub/c.bin"), [0u8; 3]).unwrap();
        let paths = [dir.join("a.bin"), dir.join("album"), dir.join("gone")];
        // A missing path is only a warning.
        assert_eq!(finish_saved(&dir, &paths), 123);
        let owner = std::fs::metadata(&dir).unwrap();
        let c = std::fs::metadata(dir.join("album/sub/c.bin")).unwrap();
        assert_eq!((c.uid(), c.gid()), (owner.uid(), owner.gid()));
        // An unreadable save dir still counts the bytes.
        assert_eq!(finish_saved(&dir.join("nope"), &paths), 123);
        std::fs::remove_dir_all(&dir).unwrap();
    }

    #[test]
    fn chown_walk_refuses_a_swapped_symlink() {
        use std::os::unix::fs::symlink;
        let root = std::env::temp_dir().join(format!("msad-chown-swap-{}", std::process::id()));
        let save = root.join("save");
        let outside = root.join("outside");
        let _ = std::fs::remove_dir_all(&root);
        std::fs::create_dir_all(save.join("album")).unwrap();
        std::fs::create_dir_all(&outside).unwrap();
        std::fs::write(outside.join("secret"), [0u8; 9]).unwrap();
        let dir = std::fs::File::open(&save).unwrap();
        std::fs::rename(save.join("album"), save.join("old-album")).unwrap();
        symlink(&outside, save.join("album")).unwrap();
        assert_eq!(chown_tree_at(&dir, Path::new("album"), None, None), 0);
        assert_eq!(std::fs::read(outside.join("secret")).unwrap().len(), 9);
        std::fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn own_session_never_makes_the_radio_busy() {
        assert!(!foreign_radio_user(false, "idle"));
        assert!(foreign_radio_user(true, "idle"));
        assert!(foreign_radio_user(true, "error"));
        for s in ["starting", "running", "stopping"] {
            assert!(!foreign_radio_user(true, s), "{s}");
        }
    }
    #[test]
    fn send_burst_is_slower_and_never_faster() {
        let fixed = mdns::Burst { count: 64, interval: Duration::from_micros(16_400), pause: Duration::from_secs(3) };
        assert_eq!(mdns_burst(Some(fixed), false), Some(fixed));
        let slow = mdns_burst(Some(fixed), true).unwrap();
        assert_eq!((slow.count, slow.interval, slow.pause), (3, SEND_BURST_INTERVAL, SEND_BURST_PAUSE));
        // Already slower than the send rate: left alone; no burst: stays none.
        let shared = mdns::Burst { count: 2, interval: Duration::from_millis(80), pause: Duration::from_secs(9) };
        assert_eq!(mdns_burst(Some(shared), true), Some(shared));
        assert_eq!(mdns_burst(None, true), None);
        assert_eq!(mdns_burst(None, false), None);
    }
    #[test]
    fn stale_peers_use_the_ttl() {
        let base = tokio::time::Instant::now();
        let mut seen = HashMap::new();
        seen.insert("old".to_string(), base);
        seen.insert("new".to_string(), base + Duration::from_secs(80));
        let now = base + Duration::from_secs(100);
        assert_eq!(stale_peers(&seen, now, PEER_TTL), vec!["old".to_string()]);
        assert!(stale_peers(&seen, base + Duration::from_secs(89), PEER_TTL).is_empty());
    }
    #[test]
    fn stall_watchdog_arms_only_during_upload() {
        let limit = Duration::from_secs(45);
        assert!(!stalled(NOT_ARMED, 10_000_000, limit));
        assert!(!stalled(1_000, 45_999, limit));
        assert!(stalled(1_000, 46_000, limit));
        assert!(!stalled(5_000, 1_000, limit)); // clock skew never underflows
        assert!(STALL_TIMEOUT > Duration::from_secs(30)); // above owly's write timeout
    }
    #[test]
    fn only_our_lease_ending_counts_as_link_loss() {
        assert!(lease_ended(7, 7, "idle"));
        assert!(lease_ended(7, 7, "stopping"));
        assert!(!lease_ended(7, 7, "up"));
        assert!(!lease_ended(7, 7, "starting"));
        assert!(!lease_ended(7, 8, "idle")); // someone else's lease
        assert!(lease_replaced(7, 0));
        assert!(lease_replaced(7, 8));
        assert!(!lease_replaced(7, 7));
    }

    #[test]
    fn channel_quality_warns_without_blocking() {
        assert_eq!(channel_quality(Some(44)), "good");
        assert_eq!(channel_quality(Some(6)), "limited");
        assert_eq!(channel_quality(Some(149)), "limited");
        assert_eq!(channel_quality(Some(36)), "unlikely");
        assert_eq!(channel_quality(Some(1)), "unlikely");
        assert_eq!(channel_quality(None), "unknown");
    }

    #[test]
    fn parse_power_save_output() {
        assert_eq!(parse_power_save_on(b"Power save: on\n"), Some(true));
        assert_eq!(parse_power_save_on(b"\tPower save: off\r\n"), Some(false));
        assert_eq!(parse_power_save_on(b"Power save: unknown\n"), None);
        assert_eq!(parse_power_save_on(b""), None);
        assert_eq!(parse_power_save_on(&[0xff]), None);
    }

    #[test]
    fn deterministic_ble_tag_matches_service_id() {
        assert_eq!(ble::tag_from_service_id("a1b2c3d4e5f6"), Some([0xa1, 0xb2, 0xc3]));
        assert_eq!(ble::tag_from_service_id("000000abcdef"), Some([0x00, 0x00, 0x01]));
        assert_eq!(ble::tag_from_service_id("xyz"), None);
    }
}
