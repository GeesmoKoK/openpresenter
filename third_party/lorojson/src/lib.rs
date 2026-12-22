//! A Loro snapshot in, its deep value as JSON out, over a small C interface (lorojson.h).
//! Bytes are {"$bytes": "<base64>"}; map keys that start with '$' get a second one, so the wrapper is unambiguous.
//! A tree is a list of nodes {id, parent, index, fractional_index, meta, children} in display order.

use loro::{LoroDoc, LoroValue};
use std::fmt::Write;
use std::mem::ManuallyDrop;
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::sync::Once;

pub const OK: i32 = 0;
pub const BAD_ARGUMENT: i32 = 1;
pub const BAD_SNAPSHOT: i32 = 2;
pub const TOO_LARGE: i32 = 3;
pub const PANIC: i32 = 4;

const MAX_DEPTH: usize = 512;

/// The JSON of `bytes`, at most `max` bytes long, or an error code.
pub fn to_json(bytes: &[u8], max: usize) -> Result<String, i32> {
    if !bytes.starts_with(b"loro") {
        return Err(BAD_SNAPSHOT);
    }
    // not dropped while unwinding: a second panic in there would end the program
    let doc = ManuallyDrop::new(LoroDoc::new());
    let status = doc.import(bytes).map_err(|_| BAD_SNAPSHOT)?;
    if status.pending.is_some() {
        return Err(BAD_SNAPSHOT); // changes that lack the ones before them
    }
    let value = doc.get_deep_value();
    let mut out = String::new();
    write_value(&value, &mut out, max, 0)?;
    drop(ManuallyDrop::into_inner(doc));
    Ok(out)
}

fn write_value(v: &LoroValue, out: &mut String, max: usize, depth: usize) -> Result<(), i32> {
    if depth > MAX_DEPTH || out.len() > max {
        return Err(TOO_LARGE);
    }
    match v {
        LoroValue::Null => out.push_str("null"),
        LoroValue::Bool(b) => out.push_str(if *b { "true" } else { "false" }),
        LoroValue::I64(i) => write!(out, "{i}").unwrap(),
        LoroValue::Double(d) if d.is_finite() => write!(out, "{d:?}").unwrap(), // {:?} keeps "1.0" a double
        LoroValue::Double(_) => out.push_str("null"),
        LoroValue::String(s) => write_string(s, out),
        LoroValue::Container(id) => write_string(&id.to_string(), out),
        LoroValue::Binary(b) => {
            if b.len() / 3 * 4 > max.saturating_sub(out.len()) {
                return Err(TOO_LARGE);
            }
            out.push_str("{\"$bytes\":\"");
            write_base64(b, out);
            out.push_str("\"}");
        }
        LoroValue::List(l) => {
            out.push('[');
            for (i, x) in l.iter().enumerate() {
                if i > 0 {
                    out.push(',');
                }
                write_value(x, out, max, depth + 1)?;
            }
            out.push(']');
        }
        LoroValue::Map(m) => {
            let mut keys: Vec<_> = m.iter().collect();
            keys.sort_by(|a, b| a.0.cmp(b.0));
            out.push('{');
            for (i, (k, x)) in keys.into_iter().enumerate() {
                if i > 0 {
                    out.push(',');
                }
                if k.starts_with('$') {
                    write_string(&format!("${k}"), out);
                } else {
                    write_string(k, out);
                }
                out.push(':');
                write_value(x, out, max, depth + 1)?;
            }
            out.push('}');
        }
    }
    Ok(())
}

fn write_string(s: &str, out: &mut String) {
    out.push('"');
    for c in s.chars() {
        match c {
            '"' => out.push_str("\\\""),
            '\\' => out.push_str("\\\\"),
            c if (c as u32) < 0x20 => write!(out, "\\u{:04x}", c as u32).unwrap(),
            c => out.push(c),
        }
    }
    out.push('"');
}

fn write_base64(b: &[u8], out: &mut String) {
    const A: &[u8; 64] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for c in b.chunks(3) {
        let n = (c[0] as u32) << 16 | (*c.get(1).unwrap_or(&0) as u32) << 8 | *c.get(2).unwrap_or(&0) as u32;
        for i in 0..4 {
            out.push(if i <= c.len() { A[(n >> (18 - 6 * i)) as usize & 63] as char } else { '=' });
        }
    }
}

/// Reads `len` bytes at `data`. On 0 `*out` and `*out_len` hold UTF-8 JSON, to be given back to lorojson_free;
/// otherwise they are null and 0. `max` limits the length of the JSON.
///
/// # Safety
/// `data` must hold `len` readable bytes; `out` and `out_len` must be valid pointers.
#[no_mangle]
pub unsafe extern "C" fn lorojson_read(data: *const u8, len: usize, max: usize, out: *mut *mut u8, out_len: *mut usize) -> i32 {
    if out.is_null() || out_len.is_null() {
        return BAD_ARGUMENT;
    }
    *out = std::ptr::null_mut();
    *out_len = 0;
    if data.is_null() || len == 0 || len > isize::MAX as usize {
        return BAD_ARGUMENT;
    }
    static QUIET: Once = Once::new();
    QUIET.call_once(|| std::panic::set_hook(Box::new(|_| {}))); // the caller reports the error
    let bytes = std::slice::from_raw_parts(data, len);
    match catch_unwind(AssertUnwindSafe(|| to_json(bytes, max))) {
        Ok(Ok(s)) => {
            let b = s.into_bytes().into_boxed_slice();
            *out_len = b.len();
            *out = Box::into_raw(b) as *mut u8;
            OK
        }
        Ok(Err(code)) => code,
        Err(_) => PANIC,
    }
}

/// # Safety
/// `data` and `len` must come from one successful lorojson_read, and be given back once.
#[no_mangle]
pub unsafe extern "C" fn lorojson_free(data: *mut u8, len: usize) {
    if !data.is_null() {
        drop(Box::from_raw(std::ptr::slice_from_raw_parts_mut(data, len)));
    }
}
