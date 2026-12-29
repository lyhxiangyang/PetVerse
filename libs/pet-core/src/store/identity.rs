//! Canonical wire spelling is also the SQLite key. Keeping the validated
//! bytes makes identity reads allocation-free without borrowing a C input.
use std::fmt;
use uuid::{Uuid, Variant, Version};

fn canonical(s: &str) -> Option<[u8; 36]> {
    let bytes = s.as_bytes().try_into().ok()?;
    let uuid = Uuid::parse_str(s).ok()?;
    (uuid.get_variant() == Variant::RFC4122
        && uuid.get_version() == Some(Version::Random)
        && uuid.hyphenated().encode_lower(&mut [0; 36]) == s)
        .then_some(bytes)
}

macro_rules! id_type {
    ($id:ident) => {
        #[derive(Debug, Clone, Copy, PartialEq, Eq)]
        pub(crate) struct $id([u8; 36]);

        impl $id {
            pub fn parse(s: &str) -> Option<Self> {
                canonical(s).map(Self)
            }

            pub fn as_str(&self) -> &str {
                std::str::from_utf8(&self.0).expect("canonical UUID")
            }
        }

        impl fmt::Display for $id {
            fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
                f.write_str(self.as_str())
            }
        }
    };
}

id_type!(PackId);
id_type!(InstanceId);

impl InstanceId {
    pub(super) fn generate() -> Self {
        let mut bytes = [0; 36];
        Uuid::new_v4().hyphenated().encode_lower(&mut bytes);
        Self(bytes)
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) struct PackStamp {
    pub pack_id: PackId,
    pub version: [u32; 3],
    pub manifest_sha256: [u8; 32],
}

impl PackStamp {
    pub fn new(id: &str, version: &str, sha256: [u8; 32]) -> Option<Self> {
        let pack_id = PackId::parse(id)?;
        let mut segments = version.split('.');
        let mut version = [0; 3];
        for part in &mut version {
            let s = segments.next()?;
            if !(1..=6).contains(&s.len())
                || !s.bytes().all(|b| b.is_ascii_digit())
                || (s.len() > 1 && s.starts_with('0'))
            {
                return None;
            }
            *part = s.parse().ok()?;
        }
        segments.next().is_none().then_some(Self {
            pack_id,
            version,
            manifest_sha256: sha256,
        })
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) struct Identity {
    pub pack_id: PackId,
    pub instance_id: Option<InstanceId>,
    pub epoch: u64,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub(crate) struct Instance {
    pub pack_id: PackId,
    pub instance_id: InstanceId,
    pub adopted_at: i64,
    pub name: String,
    pub active: bool,
}
