//! A single, bounded JSON pass. A plain serde_json::Value or HashMap would
//! silently discard duplicate fields, including escaped spellings of a key.
use super::{BAD, Error, LIMIT, Result, check};
use serde_core::de::{self, DeserializeSeed, Deserializer, MapAccess, SeqAccess, Visitor};
use serde_json::{Map, Value};
use std::fmt;

#[derive(Clone, Copy)]
struct Read(u8);

impl<'de> DeserializeSeed<'de> for Read {
    type Value = Value;
    fn deserialize<D: Deserializer<'de>>(self, d: D) -> std::result::Result<Value, D::Error> {
        if self.0 > 12 {
            return Err(de::Error::custom("nesting"));
        }
        d.deserialize_any(Read(self.0 + 1))
    }
}

impl<'de> Visitor<'de> for Read {
    type Value = Value;
    fn expecting(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.write_str("a non-null JSON value")
    }
    fn visit_bool<E>(self, v: bool) -> std::result::Result<Value, E> {
        Ok(v.into())
    }
    fn visit_u64<E>(self, v: u64) -> std::result::Result<Value, E> {
        Ok(v.into())
    }
    fn visit_i64<E>(self, v: i64) -> std::result::Result<Value, E> {
        Ok(v.into())
    }
    fn visit_f64<E: de::Error>(self, v: f64) -> std::result::Result<Value, E> {
        if !v.is_finite() {
            return Err(E::custom("number"));
        }
        Ok(v.into())
    }
    fn visit_str<E>(self, v: &str) -> std::result::Result<Value, E> {
        Ok(v.into())
    }

    fn visit_seq<A: SeqAccess<'de>>(self, mut seq: A) -> std::result::Result<Value, A::Error> {
        let mut list = Vec::new();
        while let Some(v) = seq.next_element_seed(self)? {
            if list.len() >= 65536 {
                return Err(de::Error::custom("array length"));
            }
            list.push(v);
        }
        Ok(Value::Array(list))
    }
    fn visit_map<A: MapAccess<'de>>(self, mut map: A) -> std::result::Result<Value, A::Error> {
        let mut obj = Map::new();
        while let Some(key) = map.next_key::<String>()? {
            if obj.len() >= 2048 || obj.contains_key(&key) {
                return Err(de::Error::custom("duplicate or excessive keys"));
            }
            obj.insert(key, map.next_value_seed(self)?);
        }
        Ok(Value::Object(obj))
    }
}

pub(super) fn parse(bytes: &[u8]) -> Result<Value> {
    check(!bytes.is_empty() && bytes.len() <= 1_048_576, LIMIT)?;
    let mut de = serde_json::Deserializer::from_slice(bytes);
    let json = Error(-2, "invalid JSON, duplicate field or null value");
    let value = Read(0).deserialize(&mut de).map_err(|_| json)?;
    de.end().map_err(|_| json)?;
    Ok(value)
}

pub(super) type Object = Map<String, Value>;

pub(super) fn obj<'a>(v: &'a Value, fields: &[&str]) -> Result<&'a Object> {
    let m = v.as_object().ok_or(BAD)?;
    check(
        m.keys().all(|k| fields.contains(&k.as_str())),
        Error(-6, "unknown field"),
    )?;
    Ok(m)
}

pub(super) fn table<'a>(m: &'a Object, field: &str, max: usize) -> Result<Option<&'a Object>> {
    m.get(field)
        .map(|v| {
            let t = v.as_object().ok_or(BAD)?;
            check(t.len() <= max, LIMIT)?;
            Ok(t)
        })
        .transpose()
}

pub(super) fn list(v: &Value, min: usize, max: usize) -> Result<&[Value]> {
    let a = v.as_array().ok_or(BAD)?;
    check((min..=max).contains(&a.len()), LIMIT)?;
    Ok(a)
}

pub(super) fn optional<'a>(m: &'a Object, k: &str, max: usize) -> Result<&'a [Value]> {
    m.get(k).map_or(Ok(&[][..]), |v| list(v, 0, max))
}

pub(super) fn number(v: &Value, min: u32, max: u32) -> Result<u32> {
    v.as_u64()
        .and_then(|n| u32::try_from(n).ok())
        .filter(|n| (min..=max).contains(n))
        .ok_or(BAD)
}

pub(super) fn required<'a>(m: &'a Object, field: &'static str) -> Result<&'a Value> {
    m.get(field).ok_or(Error(-6, field))
}

pub(super) fn string(v: &Value) -> Result<&str> {
    v.as_str().ok_or(BAD)
}

pub(super) fn choice<'a>(m: &'a Object, key: &str, default: &'a str) -> Result<&'a str> {
    m.get(key).map_or(Ok(default), string)
}

pub(super) fn boolean(v: &Value) -> Result<bool> {
    v.as_bool().ok_or(BAD)
}

pub(super) fn identifier(s: &str) -> Result<&str> {
    check(
        (1..=64).contains(&s.len())
            && s.as_bytes()[0].is_ascii_alphabetic()
            && !s.contains("..")
            && s.bytes()
                .all(|b| b.is_ascii_alphanumeric() || b"_.-".contains(&b)),
        Error(-6, "invalid identifier"),
    )?;
    Ok(s)
}

pub(super) fn text(s: &str, max: usize) -> Result<String> {
    check(
        !s.is_empty() && s.trim() == s && s.len() <= max && !s.chars().any(char::is_control),
        Error(-6, "invalid text"),
    )?;
    Ok(s.to_owned())
}
