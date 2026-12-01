//! The AirDrop BLE wake-up advert over BlueZ's LE advertising API, ported from
//! owly-cli's `bluez.rs` so the add-on wakes Apple receivers exactly as the proven
//! sender does. Finds the adapter through ObjectManager (this device advertises on
//! hci1). Dropping the `Registration` unregisters the advert and restores the
//! adapter's power state.

use std::collections::HashMap;
use std::io;
use std::sync::atomic::{AtomicU32, Ordering};

use owly_airdrop::proto::ble::{APPLE_COMPANY_ID, Advert, INTERVAL_MS};
use zbus::zvariant::{ObjectPath, OwnedObjectPath, OwnedValue, Value};

const MANAGER: &str = "org.bluez.LEAdvertisingManager1";
const ADAPTER: &str = "org.bluez.Adapter1";
const PROPERTIES: &str = "org.freedesktop.DBus.Properties";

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

/// Derives a deterministic anonymous BLE advert tag from `service_id`, falling back
/// to a random tag only when `service_id` lacks 6 hex digits.
pub fn advert_for_service_id(service_id: &str) -> io::Result<Advert> {
    if let Some(tag) = tag_from_service_id(service_id) {
        return Ok(Advert::anonymous(tag));
    }
    random_advert()
}

pub(crate) fn tag_from_service_id(service_id: &str) -> Option<[u8; 3]> {
    let hex: Vec<u8> = service_id
        .bytes()
        .filter(|b| b.is_ascii_hexdigit())
        .take(6)
        .collect();
    if hex.len() < 6 {
        return None;
    }
    let s = std::str::from_utf8(&hex).ok()?;
    let b0 = u8::from_str_radix(&s[0..2], 16).ok()?;
    let b1 = u8::from_str_radix(&s[2..4], 16).ok()?;
    let b2 = u8::from_str_radix(&s[4..6], 16).ok()?;
    let tag = [b0, b1, b2];
    Some(if tag == [0, 0, 0] { [0, 0, 1] } else { tag })
}
