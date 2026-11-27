//! The AirDrop BLE wake-up advert over BlueZ's LE advertising API, ported from
//! owly-cli's `bluez.rs` so the add-on wakes Apple receivers exactly as the proven
//! sender does. Finds the adapter through ObjectManager (this device advertises on
//! hci1). Dropping the `Registration` unregisters the advert and restores the
//! adapter's power state.

use std::collections::HashMap;
use std::io;
use std::sync::atomic::{AtomicU32, Ordering};

use futures_util::StreamExt;
use owly_airdrop::proto::ble::{APPLE_COMPANY_ID, Advert, INTERVAL_MS};
use tokio::sync::mpsc;
use tokio::task::AbortHandle;
use zbus::zvariant::{ObjectPath, OwnedObjectPath, OwnedValue, Value};

const MANAGER: &str = "org.bluez.LEAdvertisingManager1";
const ADAPTER: &str = "org.bluez.Adapter1";
const DEVICE: &str = "org.bluez.Device1";
const PROPERTIES: &str = "org.freedesktop.DBus.Properties";
const AIRDROP_TLV_TYPE: u8 = 0x05;

pub struct BluezAdvertiser {
    conn: zbus::Connection,
    adapter: OwnedObjectPath,
}

impl BluezAdvertiser {
    pub async fn new() -> io::Result<Self> {
        let conn = zbus::Connection::system().await.map_err(io::Error::other)?;
        let adapter = find_le_adapter(&conn, false).await?;
        Ok(BluezAdvertiser { conn, adapter })
    }
}

async fn find_le_adapter(
    conn: &zbus::Connection,
    require_powered: bool,
) -> io::Result<OwnedObjectPath> {
    let objects = zbus::fdo::ObjectManagerProxy::builder(conn)
        .destination("org.bluez")
        .and_then(|b| b.path("/"))
        .map_err(io::Error::other)?
        .build()
        .await
        .map_err(io::Error::other)?
        .get_managed_objects()
        .await
        .map_err(io::Error::other)?;
    let mut adapters: Vec<_> = objects
        .into_iter()
        .filter_map(|(path, interfaces)| {
            if !interfaces.contains_key(MANAGER) {
                return None;
            }
            if require_powered {
                let powered = interfaces
                    .get(ADAPTER)
                    .and_then(|props| props.get("Powered"))
                    .and_then(|v| bool::try_from(v.clone()).ok())
                    .unwrap_or(false);
                if !powered {
                    return None;
                }
            }
            Some(path)
        })
        .collect();
    adapters.sort_by(|a, b| a.as_str().cmp(b.as_str()));
    adapters.into_iter().next().ok_or_else(|| {
        io::Error::new(
            io::ErrorKind::NotFound,
            if require_powered {
                "no powered Bluetooth adapter with LE advertising"
            } else {
                "no Bluetooth adapter with LE advertising"
            },
        )
    })
}

struct Advertisement {
    data: Vec<u8>,
}

#[zbus::interface(name = "org.bluez.LEAdvertisement1")]
impl Advertisement {
    fn release(&self) {}

    #[zbus(property, name = "Type")]
    fn kind(&self) -> &str {
        "peripheral"
    }

    #[zbus(property)]
    fn min_interval(&self) -> u32 {
        INTERVAL_MS
    }

    #[zbus(property)]
    fn max_interval(&self) -> u32 {
        INTERVAL_MS
    }

    #[zbus(property)]
    fn manufacturer_data(&self) -> HashMap<u16, Value<'_>> {
        HashMap::from([(APPLE_COMPANY_ID, Value::from(self.data.clone()))])
    }
}

static NEXT: AtomicU32 = AtomicU32::new(0);

impl BluezAdvertiser {
    pub async fn advertise(&self, advert: Advert) -> io::Result<Registration> {
        let n = NEXT.fetch_add(1, Ordering::Relaxed);
        let path = ObjectPath::try_from(format!(
            "/org/mediashare/AirDrop/advert{}_{n}",
            std::process::id()
        ))
        .map_err(io::Error::other)?
        .into();
        let advertisement = Advertisement {
            data: advert.manufacturer_data(),
        };
        self.conn
            .object_server()
            .at(&path, advertisement)
            .await
            .map_err(io::Error::other)?;
        let mut link = Link {
            conn: self.conn.clone(),
            adapter: self.adapter.clone(),
            path,
            powered_on: false,
        };
        if let Err(e) = link.power_on().await {
            link.unregister().await;
            return Err(e);
        }
        if let Err(e) = link.register().await {
            link.unregister().await;
            return Err(e);
        }
        Ok(Registration(Some(link)))
    }
}

struct Link {
    conn: zbus::Connection,
    adapter: OwnedObjectPath,
    path: OwnedObjectPath,
    powered_on: bool,
}

impl Link {
    async fn power_on(&mut self) -> io::Result<()> {
        let reply = self
            .conn
            .call_method(
                Some("org.bluez"),
                self.adapter.as_str(),
                Some(PROPERTIES),
                "Get",
                &(ADAPTER, "Powered"),
            )
            .await
            .map_err(io::Error::other)?;
        let powered: OwnedValue = reply.body().deserialize().map_err(io::Error::other)?;
        if bool::try_from(powered).unwrap_or(false) {
            return Ok(());
        }
        self.set_powered(true).await.map_err(|e| {
            io::Error::other(format!("Bluetooth is off and couldn't be turned on: {e}"))
        })?;
        self.powered_on = true;
        Ok(())
    }

    async fn set_powered(&self, on: bool) -> zbus::Result<()> {
        self.conn
            .call_method(
                Some("org.bluez"),
                self.adapter.as_str(),
                Some(PROPERTIES),
                "Set",
                &(ADAPTER, "Powered", Value::from(on)),
            )
            .await
            .map(|_| ())
    }

    async fn register(&self) -> io::Result<()> {
        let options = HashMap::<&str, Value>::new();
        self.conn
            .call_method(
                Some("org.bluez"),
                self.adapter.as_str(),
                Some(MANAGER),
                "RegisterAdvertisement",
                &(&self.path, options),
            )
            .await
            .map(|_| ())
            .map_err(io::Error::other)
    }

    async fn unregister(self) {
        let _ = self
            .conn
            .call_method(
                Some("org.bluez"),
                self.adapter.as_str(),
                Some(MANAGER),
                "UnregisterAdvertisement",
                &(&self.path,),
            )
            .await;
        let _ = self
            .conn
            .object_server()
            .remove::<Advertisement, _>(&self.path)
            .await;
        if self.powered_on {
            let _ = self.set_powered(false).await;
        }
    }
}

/// Unregisters the advert when dropped.
pub struct Registration(Option<Link>);

impl Drop for Registration {
    fn drop(&mut self) {
        if let (Some(link), Ok(runtime)) = (self.0.take(), tokio::runtime::Handle::try_current()) {
            runtime.spawn(link.unregister());
        }
    }
}

/// A fresh anonymous advert with a random tag (BLE-5).
pub fn random_advert() -> io::Result<Advert> {
    let mut tag = [0u8; 3];
    getrandom::fill(&mut tag).map_err(|e| io::Error::other(e.to_string()))?;
    Ok(Advert::anonymous(tag))
}

/// Returns true if Apple Continuity manufacturer data contains an AirDrop wake TLV (type 0x05).
pub fn has_airdrop_wake_tlv(data: &[u8]) -> bool {
    let mut at = 0usize;
    while let (Some(&tlv_type), Some(&tlv_len)) = (data.get(at), data.get(at + 1)) {
        let len = usize::from(tlv_len);
        let Some(next) = at.checked_add(2).and_then(|n| n.checked_add(len)) else {
            break;
        };
        if len == 0 || next > data.len() {
            break;
        }
        if tlv_type == AIRDROP_TLV_TYPE {
            return true;
        }
        at = next;
    }
    false
}

fn manufacturer_data_has_wake(props: &HashMap<String, OwnedValue>) -> bool {
    let Some(val) = props.get("ManufacturerData") else {
        return false;
    };
    let Ok(map) = <HashMap<u16, OwnedValue>>::try_from(val.clone()) else {
        return false;
    };
    let Some(apple) = map.get(&APPLE_COMPANY_ID) else {
        return false;
    };
    Vec::<u8>::try_from(apple.clone())
        .map(|bytes| has_airdrop_wake_tlv(&bytes))
        .unwrap_or(false)
}

/// Passively watches BlueZ for Apple AirDrop BLE wake advertisements while the
/// adapter is already powered on. Dropping stops this client's discovery lease.
pub struct WakeWatcher {
    conn: zbus::Connection,
    adapter: OwnedObjectPath,
    task: AbortHandle,
}

impl WakeWatcher {
    pub async fn start(on_wake: mpsc::Sender<()>) -> io::Result<Self> {
        let conn = zbus::Connection::system().await.map_err(io::Error::other)?;
        let adapter = find_le_adapter(&conn, true).await?;
        let mut filter = HashMap::<&str, Value>::new();
        filter.insert("Transport", Value::from("le"));
        filter.insert("DuplicateData", Value::from(true));
        let _ = conn
            .call_method(
                Some("org.bluez"),
                adapter.as_str(),
                Some(ADAPTER),
                "SetDiscoveryFilter",
                &(filter,),
            )
            .await;
        conn.call_method(
            Some("org.bluez"),
            adapter.as_str(),
            Some(ADAPTER),
            "StartDiscovery",
            &(),
        )
        .await
        .map_err(io::Error::other)?;

        let rule_props = zbus::MatchRule::builder()
            .msg_type(zbus::message::Type::Signal)
            .sender("org.bluez")
            .and_then(|b| b.interface(PROPERTIES))
            .and_then(|b| b.member("PropertiesChanged"))
            .map_err(io::Error::other)?
            .build();
        let rule_added = zbus::MatchRule::builder()
            .msg_type(zbus::message::Type::Signal)
            .sender("org.bluez")
            .and_then(|b| b.interface("org.freedesktop.DBus.ObjectManager"))
            .and_then(|b| b.member("InterfacesAdded"))
            .map_err(io::Error::other)?
            .build();

        let mut props_stream = zbus::MessageStream::for_match_rule(rule_props, &conn, Some(64))
            .await
            .map_err(io::Error::other)?;
        let mut added_stream = zbus::MessageStream::for_match_rule(rule_added, &conn, Some(64))
            .await
            .map_err(io::Error::other)?;

        let task = tokio::spawn(async move {
            loop {
                let wake = tokio::select! {
                    msg = props_stream.next() => {
                        let Some(Ok(msg)) = msg else { break };
                        let Ok((iface, changed, _invalidated)) =
                            msg.body().deserialize::<(String, HashMap<String, OwnedValue>, Vec<String>)>()
                        else { continue };
                        iface == DEVICE && manufacturer_data_has_wake(&changed)
                    }
                    msg = added_stream.next() => {
                        let Some(Ok(msg)) = msg else { break };
                        let Ok((_path, ifaces)) =
                            msg.body().deserialize::<(OwnedObjectPath, HashMap<String, HashMap<String, OwnedValue>>)>()
                        else { continue };
                        ifaces.get(DEVICE).is_some_and(manufacturer_data_has_wake)
                    }
                };
                if wake && on_wake.try_send(()).is_err() && on_wake.is_closed() {
                    break;
                }
            }
        })
        .abort_handle();

        Ok(WakeWatcher {
            conn,
            adapter,
            task,
        })
    }
}

impl Drop for WakeWatcher {
    fn drop(&mut self) {
        self.task.abort();
        if let Ok(runtime) = tokio::runtime::Handle::try_current() {
            let conn = self.conn.clone();
            let adapter = self.adapter.clone();
            runtime.spawn(async move {
                let _ = conn
                    .call_method(
                        Some("org.bluez"),
                        adapter.as_str(),
                        Some(ADAPTER),
                        "StopDiscovery",
                        &(),
                    )
                    .await;
            });
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn airdrop_wake_tlv_detected_and_malformed_ignored() {
        let valid = Advert::anonymous([1, 2, 3]).manufacturer_data();
        assert!(has_airdrop_wake_tlv(&valid));
        // Bundled after another Continuity TLV (e.g. 0x10 Nearby Info).
        let mut bundled = vec![0x10, 0x02, 0xaa, 0xbb];
        bundled.extend_from_slice(&valid);
        assert!(has_airdrop_wake_tlv(&bundled));
        assert!(!has_airdrop_wake_tlv(&[0x10, 0x02, 0xaa, 0xbb]));
        // Truncated or zero-length TLVs must not loop or panic.
        assert!(!has_airdrop_wake_tlv(&[0x05, 0x00, 0x05, 0x12]));
        assert!(!has_airdrop_wake_tlv(&[0x05, 0x12]));
    }
}
