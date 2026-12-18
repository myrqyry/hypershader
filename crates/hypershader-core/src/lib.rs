//! Pure-Rust C-ABI port of `src/shader/shader_visibility.c`.
//!
//! `shader_visibility.c` was selected as the first Rust `staticlib` boundary
//! because it has zero libobs coupling (no `bmalloc`/`bfree`, no graphics lock,
//! no file resolver) and exposes a compact two-function ABI matching
//! `src/shader/shader_visibility.h` verbatim.

use std::ffi::{c_char, CStr};

/// Mirrors `enum hs_visibility_op` in `src/shader/shader_visibility.h`.
#[repr(C)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[allow(non_camel_case_types)]
pub enum HsVisibilityOp {
    HS_VIS_TRUTHY = 0,
    HS_VIS_FALSEY = 1,
    HS_VIS_EQ = 2,
    HS_VIS_NE = 3,
    HS_VIS_GT = 4,
    HS_VIS_GTE = 5,
    HS_VIS_LT = 6,
    HS_VIS_LTE = 7,
}

/// Mirrors `hs_visibility_condition` in `src/shader/shader_visibility.h`.
#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct HsVisibilityCondition {
    pub controller: [c_char; 128],
    pub operation: HsVisibilityOp,
    pub threshold: f64,
}

impl Default for HsVisibilityCondition {
    fn default() -> Self {
        Self {
            controller: [0; 128],
            operation: HsVisibilityOp::HS_VIS_TRUTHY,
            threshold: 0.0,
        }
    }
}

fn parse_visibility_bytes(bytes: &[u8]) -> Option<HsVisibilityCondition> {
    let mut out = HsVisibilityCondition::default();
    let mut i = 0usize;

    while i < bytes.len() && bytes[i].is_ascii_whitespace() {
        i += 1;
    }

    let mut negated = false;
    if i < bytes.len() && bytes[i] == b'!' {
        negated = true;
        i += 1;
    }

    if i >= bytes.len() || !(bytes[i].is_ascii_alphabetic() || bytes[i] == b'_') {
        return None;
    }

    let mut n = 0usize;
    while i < bytes.len() && (bytes[i].is_ascii_alphanumeric() || bytes[i] == b'_') {
        if n + 1 >= out.controller.len() {
            return None;
        }
        out.controller[n] = bytes[i] as c_char;
        n += 1;
        i += 1;
    }
    out.controller[n] = 0;

    while i < bytes.len() && bytes[i].is_ascii_whitespace() {
        i += 1;
    }

    if i == bytes.len() {
        out.operation = if negated {
            HsVisibilityOp::HS_VIS_FALSEY
        } else {
            HsVisibilityOp::HS_VIS_TRUTHY
        };
        return Some(out);
    }

    if negated {
        return None;
    }

    let rem = &bytes[i..];
    if rem.starts_with(b"==") {
        out.operation = HsVisibilityOp::HS_VIS_EQ;
        i += 2;
    } else if rem.starts_with(b"!=") {
        out.operation = HsVisibilityOp::HS_VIS_NE;
        i += 2;
    } else if rem.starts_with(b">=") {
        out.operation = HsVisibilityOp::HS_VIS_GTE;
        i += 2;
    } else if rem.starts_with(b"<=") {
        out.operation = HsVisibilityOp::HS_VIS_LTE;
        i += 2;
    } else if rem.starts_with(b">") {
        out.operation = HsVisibilityOp::HS_VIS_GT;
        i += 1;
    } else if rem.starts_with(b"<") {
        out.operation = HsVisibilityOp::HS_VIS_LT;
        i += 1;
    } else {
        return None;
    }

    while i < bytes.len() && bytes[i].is_ascii_whitespace() {
        i += 1;
    }

    let mut end = bytes.len();
    while end > i && bytes[end - 1].is_ascii_whitespace() {
        end -= 1;
    }
    if i >= end {
        return None;
    }

    // Locale-independent float parsing (unlike C strtod).
    let num_str = std::str::from_utf8(&bytes[i..end]).ok()?;
    let value: f64 = num_str.parse().ok()?;
    if !value.is_finite() {
        return None;
    }

    out.threshold = value;
    Some(out)
}

/// Parses a visibility expression into `out`.
///
/// # Safety
/// If non-null, `expr` must point to a valid NUL-terminated C string and `out`
/// must be valid for writing a `HsVisibilityCondition`.
#[no_mangle]
pub unsafe extern "C" fn hs_visibility_parse(
    expr: *const c_char,
    out: *mut HsVisibilityCondition,
) -> bool {
    if expr.is_null() || out.is_null() {
        return false;
    }
    *out = HsVisibilityCondition::default();
    let cstr = CStr::from_ptr(expr);
    match parse_visibility_bytes(cstr.to_bytes()) {
        Some(cond) => {
            *out = cond;
            true
        }
        None => false,
    }
}

/// Evaluates a parsed visibility condition against `value`.
///
/// # Safety
/// If non-null, `condition` must point to a valid, initialized `HsVisibilityCondition`.
#[no_mangle]
pub unsafe extern "C" fn hs_visibility_evaluate(
    condition: *const HsVisibilityCondition,
    value: f64,
) -> bool {
    if condition.is_null() || !value.is_finite() {
        return false;
    }
    let cond = &*condition;
    match cond.operation {
        HsVisibilityOp::HS_VIS_TRUTHY => value != 0.0,
        HsVisibilityOp::HS_VIS_FALSEY => value == 0.0,
        HsVisibilityOp::HS_VIS_EQ => value == cond.threshold,
        HsVisibilityOp::HS_VIS_NE => value != cond.threshold,
        HsVisibilityOp::HS_VIS_GT => value > cond.threshold,
        HsVisibilityOp::HS_VIS_GTE => value >= cond.threshold,
        HsVisibilityOp::HS_VIS_LT => value < cond.threshold,
        HsVisibilityOp::HS_VIS_LTE => value <= cond.threshold,
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::ffi::CString;

    fn controller_str(c: &HsVisibilityCondition) -> String {
        let len = c.controller.iter().position(|&b| b == 0).unwrap_or(128);
        let bytes: Vec<u8> = c.controller[..len].iter().map(|&b| b as u8).collect();
        String::from_utf8(bytes).unwrap()
    }

    fn parse(s: &str) -> Option<HsVisibilityCondition> {
        let cstr = CString::new(s).unwrap();
        let mut out = HsVisibilityCondition::default();
        let ok = unsafe { hs_visibility_parse(cstr.as_ptr(), &mut out) };
        if ok {
            Some(out)
        } else {
            None
        }
    }

    #[test]
    fn parses_truthy_and_falsey() {
        let c = parse("  enable_fx  ").unwrap();
        assert_eq!(controller_str(&c), "enable_fx");
        assert_eq!(c.operation, HsVisibilityOp::HS_VIS_TRUTHY);

        let c = parse(" !_mode2 ").unwrap();
        assert_eq!(controller_str(&c), "_mode2");
        assert_eq!(c.operation, HsVisibilityOp::HS_VIS_FALSEY);
    }

    #[test]
    fn parses_all_comparisons() {
        let cases = [
            ("mode == 2", HsVisibilityOp::HS_VIS_EQ, 2.0),
            ("mode!=3.5", HsVisibilityOp::HS_VIS_NE, 3.5),
            ("gain > -1.25", HsVisibilityOp::HS_VIS_GT, -1.25),
            ("gain >= 0", HsVisibilityOp::HS_VIS_GTE, 0.0),
            ("gain < 1e2", HsVisibilityOp::HS_VIS_LT, 100.0),
            ("gain <= 0.5  ", HsVisibilityOp::HS_VIS_LTE, 0.5),
        ];
        for (expr, op, threshold) in cases {
            let c = parse(expr).unwrap_or_else(|| panic!("failed to parse: {expr}"));
            assert_eq!(c.operation, op, "expr={expr}");
            assert_eq!(c.threshold, threshold, "expr={expr}");
        }
    }

    #[test]
    fn rejects_malformed_inputs() {
        let bad = [
            "",
            "   ",
            "!",
            "123abc",
            "!mode == 1",
            "mode = 1",
            "mode == ",
            "mode == 1 trailing",
            "mode == NaN",
            "mode == inf",
            "mode == -inf",
        ];
        for expr in bad {
            assert!(parse(expr).is_none(), "expected rejection for {expr:?}");
        }

        let too_long = "a".repeat(128);
        assert!(parse(&too_long).is_none());

        let max_ok = "a".repeat(127);
        let parsed = parse(&max_ok).unwrap();
        assert_eq!(controller_str(&parsed).len(), 127);

        let mut out = HsVisibilityCondition::default();
        let cstr = CString::new("a").unwrap();
        unsafe {
            assert!(!hs_visibility_parse(std::ptr::null(), &mut out));
            assert!(!hs_visibility_parse(cstr.as_ptr(), std::ptr::null_mut()));
        }
    }

    #[test]
    fn evaluates_all_ops_and_guards() {
        unsafe {
            assert!(!hs_visibility_evaluate(std::ptr::null(), 1.0));
        }
        let check = |expr: &str, val: f64, expected: bool| {
            let c = parse(expr).unwrap();
            let got = unsafe { hs_visibility_evaluate(&c, val) };
            assert_eq!(got, expected, "expr={expr} val={val}");
        };
        check("flag", 1.0, true);
        check("flag", 0.0, false);
        check("flag", f64::NAN, false);
        check("flag", f64::INFINITY, false);
        check("!flag", 0.0, true);
        check("!flag", -0.1, false);
        check("x == 2", 2.0, true);
        check("x == 2", 3.0, false);
        check("x != 2", 3.0, true);
        check("x > 2", 2.0, false);
        check("x > 2", 2.1, true);
        check("x >= 2", 2.0, true);
        check("x < 2", 1.9, true);
        check("x <= 2", 2.0, true);
    }
}
