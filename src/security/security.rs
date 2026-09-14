#![no_std]

use core::panic::PanicInfo;

pub const ASTRA_SEC_EXEC: u32 = 1;
pub const ASTRA_SEC_WRITE: u32 = 2;
pub const ASTRA_SEC_READ: u32 = 4;
pub const ASTRA_UID_ROOT: u32 = 0;

pub const ASTRA_SEC_TARGET_PROTECTED: u32 = 1;
pub const ASTRA_SEC_RANSOM_EXTENSION: u32 = 2;

pub const ASTRA_ERR_GENERIC: u32 = 0;
pub const ASTRA_ERR_POSIX: u32 = 1;
pub const ASTRA_ERR_ANDROID: u32 = 2;
pub const ASTRA_ERR_APPLE_COCOA: u32 = 3;
pub const ASTRA_ERR_WIN32: u32 = 4;
pub const ASTRA_ERR_HRESULT: u32 = 5;
pub const ASTRA_ERR_APPLICATION: u32 = 6;
pub const ASTRA_ERR_APPLE_URL: u32 = 7;
pub const ASTRA_ERR_APPLE_OSSTATUS: u32 = 8;
pub const ASTRA_ERR_APPLE_MACH: u32 = 9;

pub const ASTRA_ACT_OK: u32 = 0;
pub const ASTRA_ACT_RETRY: u32 = 1;
pub const ASTRA_ACT_RECONNECT: u32 = 2;
pub const ASTRA_ACT_REAUTH: u32 = 3;
pub const ASTRA_ACT_READ_ONLY: u32 = 4;
pub const ASTRA_ACT_RELEASE_MEMORY: u32 = 5;
pub const ASTRA_ACT_UNSUPPORTED: u32 = 6;
pub const ASTRA_ACT_REPORT_UNKNOWN: u32 = 7;
pub const ASTRA_ACT_RESTART_APP: u32 = 8;

#[repr(C)]
pub struct AstraSecUser {
    pub uid: u32,
    pub admin: u32,
}

#[no_mangle]
pub extern "C" fn astra_sec_can(uid: u32, owner: u32, mode: u16, op: u32) -> u32 {
    if uid == ASTRA_UID_ROOT {
        return 1;
    }

    let bits = if uid == owner {
        ((mode >> 6) & 7) as u32
    } else {
        (mode & 7) as u32
    };

    if (bits & op) == op {
        1
    } else {
        0
    }
}

#[no_mangle]
pub extern "C" fn astra_sec_is_owner_or_root(uid: u32, owner: u32) -> u32 {
    if uid == ASTRA_UID_ROOT || uid == owner {
        1
    } else {
        0
    }
}

/* Score a proposed overwrite using several independent signals.  This is a
 * guard, not an encryption/decryption routine: suspicious bytes never need to
 * be committed to disk for Astra to reject them. */
#[no_mangle]
pub unsafe extern "C" fn astra_sec_ransomware_score(
    before: *const u8,
    before_len: u32,
    after: *const u8,
    after_len: u32,
    flags: u32,
    recent_overwrites: u32,
) -> u32 {
    if after.is_null() || after_len == 0 {
        return 0;
    }

    let old = if before.is_null() {
        &[][..]
    } else {
        core::slice::from_raw_parts(before, before_len as usize)
    };
    let new = core::slice::from_raw_parts(after, after_len as usize);
    let shared = core::cmp::min(old.len(), new.len());
    let mut changed = old.len().abs_diff(new.len());
    let mut non_text = 0usize;
    let mut buckets: u16 = 0;

    for i in 0..shared {
        if old[i] != new[i] {
            changed += 1;
        }
    }
    for &byte in new {
        if !(byte == b'\n' || byte == b'\r' || byte == b'\t' || (32..=126).contains(&byte)) {
            non_text += 1;
        }
        buckets |= 1u16 << (byte >> 4);
    }

    let base = core::cmp::max(core::cmp::max(old.len(), new.len()), 1);
    let changed_pct = changed.saturating_mul(100) / base;
    let non_text_pct = non_text.saturating_mul(100) / new.len();
    let mut score = 0u32;

    if !old.is_empty() && changed_pct >= 60 { score += 35; }
    if new.len() >= 32 && buckets.count_ones() >= 10 { score += 20; }
    if new.len() >= 16 && non_text_pct >= 25 { score += 25; }
    if flags & ASTRA_SEC_TARGET_PROTECTED != 0 { score += 30; }
    if flags & ASTRA_SEC_RANSOM_EXTENSION != 0 { score += 25; }
    if recent_overwrites >= 3 { score += 25; }

    core::cmp::min(score, 100)
}

#[no_mangle]
pub unsafe extern "C" fn astra_sec_should_block_write(
    before: *const u8,
    before_len: u32,
    after: *const u8,
    after_len: u32,
    flags: u32,
    recent_overwrites: u32,
) -> u32 {
    (astra_sec_ransomware_score(
        before, before_len, after, after_len, flags, recent_overwrites,
    ) >= 70) as u32
}

/* Translate foreign error namespaces into bounded Astra recovery actions.
 * Unknown values are data to report, never instructions and never panics. */
#[no_mangle]
pub extern "C" fn astra_error_action(domain: u32, raw_code: u32) -> u32 {
    if raw_code == 0 {
        return ASTRA_ACT_OK;
    }

    let mut code = raw_code;
    if domain == ASTRA_ERR_HRESULT {
        /* HRESULT_FROM_WIN32 stores a Win32 code in the low 16 bits and uses
         * facility 7.  Other facilities remain safely unknown. */
        if (raw_code & 0x8fff_0000) == 0x8007_0000 {
            code = raw_code & 0xffff;
        } else {
            return match raw_code {
                0x8000_4001 => ASTRA_ACT_UNSUPPORTED,
                0x8007_0005 => ASTRA_ACT_REAUTH,
                0x8007_000e => ASTRA_ACT_RELEASE_MEMORY,
                0x8000_4004 | 0x8000_4005 | 0x8000_ffff => ASTRA_ACT_RESTART_APP,
                _ => ASTRA_ACT_REPORT_UNKNOWN,
            };
        }
    }

    match domain {
        ASTRA_ERR_POSIX | ASTRA_ERR_ANDROID => match code {
            4 | 11 => ASTRA_ACT_RETRY,                 // EINTR, EAGAIN
            5 | 28 | 30 => ASTRA_ACT_READ_ONLY,       // EIO, ENOSPC, EROFS
            12 => ASTRA_ACT_RELEASE_MEMORY,            // ENOMEM
            13 | 1 => ASTRA_ACT_REAUTH,                // EACCES, EPERM
            38 | 95 => ASTRA_ACT_UNSUPPORTED,          // ENOSYS, ENOTSUP
            101 | 104 | 110 | 111 | 113 => ASTRA_ACT_RECONNECT,
            _ => ASTRA_ACT_REPORT_UNKNOWN,
        },
        ASTRA_ERR_APPLE_COCOA => match code {
            4 | 260 => ASTRA_ACT_RETRY,                 // missing file
            257 | 513 => ASTRA_ACT_REAUTH,             // file permission
            262 | 518 | 3328 => ASTRA_ACT_UNSUPPORTED,
            512 | 640 | 642 => ASTRA_ACT_READ_ONLY,    // write/disk/volume
            259 | 3840 | 4099 | 4101 => ASTRA_ACT_RESTART_APP,// corrupt data/XPC
            3072 => ASTRA_ACT_OK,                      // user cancelled
            4097 | 4354 => ASTRA_ACT_RECONNECT,        // XPC/iCloud server
            4353 => ASTRA_ACT_RETRY,                   // iCloud file unavailable
            4355 => ASTRA_ACT_READ_ONLY,               // iCloud quota
            134000..=134999 => ASTRA_ACT_RESTART_APP,  // persistent store/Core Data
            _ => ASTRA_ACT_REPORT_UNKNOWN,
        },
        ASTRA_ERR_APPLE_URL => {
            let signed = raw_code as i32;
            match signed {
                -999 => ASTRA_ACT_OK,                  // cancelled
                -1001 | -1005 | -1006 => ASTRA_ACT_RETRY,
                -1003 | -1004 | -1007 | -1008 | -1009 |
                -1018 | -1019 | -1020 => ASTRA_ACT_RECONNECT,
                -1012 | -1013 | -1102 => ASTRA_ACT_REAUTH,
                -1002 | -1022 => ASTRA_ACT_UNSUPPORTED,
                -1011 | -1014 | -1015 | -1016 | -1017 => ASTRA_ACT_RESTART_APP,
                -1103 => ASTRA_ACT_RELEASE_MEMORY,
                _ => ASTRA_ACT_REPORT_UNKNOWN,
            }
        },
        ASTRA_ERR_APPLE_OSSTATUS => {
            let signed = raw_code as i32;
            match signed {
                -4 => ASTRA_ACT_UNSUPPORTED,
                -34 | -36 | -61 => ASTRA_ACT_READ_ONLY,
                -43 | -120 | -25291 | -25300 => ASTRA_ACT_RETRY,
                -54 | -25293 | -25308 => ASTRA_ACT_REAUTH,
                -108 => ASTRA_ACT_RELEASE_MEMORY,
                -128 => ASTRA_ACT_OK,
                -26275 => ASTRA_ACT_RESTART_APP,
                _ => ASTRA_ACT_REPORT_UNKNOWN,
            }
        },
        ASTRA_ERR_APPLE_MACH => match code {
            2 | 8 => ASTRA_ACT_REAUTH,
            3 | 6 | 9 | 10 => ASTRA_ACT_RELEASE_MEMORY,
            14 => ASTRA_ACT_RETRY,
            46 => ASTRA_ACT_UNSUPPORTED,
            1 | 4 | 5 | 7 => ASTRA_ACT_RESTART_APP,
            _ => ASTRA_ACT_REPORT_UNKNOWN,
        },
        ASTRA_ERR_WIN32 | ASTRA_ERR_HRESULT => match code {
            5 => ASTRA_ACT_REAUTH,
            8 | 14 => ASTRA_ACT_RELEASE_MEMORY,
            19 | 21 | 112 => ASTRA_ACT_READ_ONLY,
            50 | 120 => ASTRA_ACT_UNSUPPORTED,
            53 | 64 | 121 | 1231 | 12002 => ASTRA_ACT_RECONNECT,
            170 => ASTRA_ACT_RETRY,
            _ => ASTRA_ACT_REPORT_UNKNOWN,
        },
        ASTRA_ERR_APPLICATION => match code {
            277 => ASTRA_ACT_RECONNECT,
            _ => ASTRA_ACT_REPORT_UNKNOWN,
        },
        ASTRA_ERR_GENERIC => ASTRA_ACT_REPORT_UNKNOWN,
        _ => ASTRA_ACT_REPORT_UNKNOWN,
    }
}

#[panic_handler]
fn panic(_info: &PanicInfo) -> ! {
    loop {
        core::hint::spin_loop();
    }
}
