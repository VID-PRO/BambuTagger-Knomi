#include "ftps_client.h"
#include "config.h"
#include "logbuf.h"
#include <strings.h>
extern "C" {
#include "puff/puff.h"
}

static bool endsWithIgnoreCase(const char *s, const char *suffix) {
    size_t sl = strlen(s), fl = strlen(suffix);
    if (sl < fl) return false;
    return strncasecmp(s + sl - fl, suffix, fl) == 0;
}

static bool isPreviewImageName(const char *name) {
    return endsWithIgnoreCase(name, ".png") ||
           endsWithIgnoreCase(name, ".jpg") ||
           endsWithIgnoreCase(name, ".jpeg");
}

// ═════════════════════════════════════════════════════════════════════════════
// Stream helpers — operate on BambuTlsClient (data channel)
//
// s_read: blocking read of exactly n bytes with timeout
// s_skip: blocking skip of exactly n bytes with timeout
// ═════════════════════════════════════════════════════════════════════════════
// Pushback buffer: s_scan_to_pk() reads the ZIP stream in 512-byte chunks to
// find the next PK signature quickly (a byte-at-a-time scan over a 1 MB gcode
// entry took >10 s of CPU and starved the idle task / the camera task when
// both ran on core 0).  Bytes read past the signature are stashed here and
// consumed first by s_read() / s_skip().
static uint8_t  s_pb[1024];
static size_t   s_pbPos = 0, s_pbLen = 0;
static uint32_t s_yieldCnt = 0;

static void s_pbReset() { s_pbPos = s_pbLen = 0; }

static bool s_read(BambuTlsClient &c, uint8_t *buf, size_t n, uint32_t tms) {
    size_t   got = 0;
    uint32_t t   = millis();
    while (got < n && s_pbPos < s_pbLen) buf[got++] = s_pb[s_pbPos++];
    while (got < n) {
        // Always yield periodically: byte-wise scans must never starve IDLE0
        // (task watchdog) or the camera task on the same core.
        if ((++s_yieldCnt & 0x3FF) == 0) vTaskDelay(1);
        if (millis() - t > tms) return false;
        if (c.available()) {
            int r = c.read(buf + got, n - got);
            if (r > 0) { got += r; t = millis(); }
            else delay(1);
        } else delay(1);
    }
    return true;
}

static bool s_skip(BambuTlsClient &c, uint32_t n, uint32_t tms) {
    uint8_t  tmp[256];
    uint32_t done = 0;
    uint32_t t    = millis();
    while (done < n) {
        if ((++s_yieldCnt & 0x3F) == 0) vTaskDelay(1);
        if (millis() - t > tms) return false;
        if (s_pbPos < s_pbLen) {
            size_t avail = s_pbLen - s_pbPos;
            size_t take  = min((uint32_t)avail, n - done);
            s_pbPos += take;
            done += take;
            continue;
        }
        uint32_t chunk = min((uint32_t)sizeof(tmp), n - done);
        if (c.available()) {
            int r = c.read(tmp, chunk);
            if (r > 0) { done += r; t = millis(); }
            else delay(1);
        } else delay(1);
    }
    return true;
}

// Read one LF-terminated control line.  Replaces Stream::readStringUntil(),
// which busy-spins for the whole stream timeout (8 s) without yielding when
// the TLS layer reports a transient error while TCP bytes are pending - that
// starved IDLE0 on core 0 and tripped the task watchdog.
static bool s_readLine(BambuTlsClient &c, char *out, size_t out_sz, uint32_t timeout_ms) {
    if (!out || out_sz == 0) return false;
    size_t   n = 0;
    uint32_t t = millis();
    while (millis() - t < timeout_ms) {
        int ch = -1;
        if (c.available()) ch = c.read();
        if (ch >= 0) {
            if (ch == '\n') break;
            if (ch != '\r' && n < out_sz - 1) out[n++] = (char)ch;
            t = millis();
        } else {
            delay(2);   // always yield, even if available() keeps lying
        }
    }
    out[n] = '\0';
    return n > 0;
}

// ═════════════════════════════════════════════════════════════════════════════
// Control-channel helpers
// ═════════════════════════════════════════════════════════════════════════════

FtpsClient::~FtpsClient() {
    _disconnect();
    // Release the saved ctrl TLS session (allocated via mbedTLS).
    mbedtls_ssl_session_free(&_session);
    memset(&_session, 0, sizeof(_session));
    _has_session = false;
}

void FtpsClient::begin(const char *ip, const char *access_code) {
    strncpy(_ip,   ip,          sizeof(_ip)   - 1);
    strncpy(_code, access_code, sizeof(_code) - 1);
}

void FtpsClient::_freeCtrl() {
    if (_ctrl) {
        if (_ctrl->connected()) { _ctrl->flush(); _ctrl->stop(); }
        delete _ctrl;
        _ctrl = nullptr;
    }
}

void FtpsClient::_disconnect() {
    if (_ctrl && _ctrl->connected()) {
        _ctrl->print("QUIT\r\n");
        _ctrl->flush();
        delay(100);
    }
    _freeCtrl();
}

bool FtpsClient::_connectControl() {
    _freeCtrl();
    _ctrl = new BambuTlsClient();

    log_i("FTPS connecting to %s:%d", _ip, BAMBU_FTP_PORT);

    // On reconnect try to resume the previous ctrl session (fast handshake).
    // On first connect _has_session is false → nullptr → full handshake.
    // Either way we always save the resulting session for data channels.
    bool ok = _ctrl->connect(_ip, BAMBU_FTP_PORT,
                              _has_session ? &_session : nullptr,
                              TIMEOUT_MS, /*use_psram=*/true);
    if (!ok) {
        log_w("FTPS TCP/TLS connect failed");
        _freeCtrl();
        return false;
    }
    log_i("FTPS TLS handshake OK");

    // ── Save ctrl session so data channels can resume it ─────────────────────
    // mbedtls_ssl_session_free is safe to call on a zeroed struct (first time)
    // and correctly frees any allocations from the previous save.
    mbedtls_ssl_session_free(&_session);
    memset(&_session, 0, sizeof(_session));
    _has_session = _ctrl->saveSession(&_session);
    if (_has_session) log_i("FTPS ctrl session saved for data-channel resumption");

    // ── Wait for FTP 220 banner ───────────────────────────────────────────────
    char reply[128] = {};
    unsigned long t = millis();
    bool got_banner = false;
    while (millis() - t < (unsigned long)TIMEOUT_MS) {
        if (_ctrl->available()) {
            s_readLine(*_ctrl, reply, sizeof(reply), 1000);
            if (strncmp(reply, "220", 3) == 0 && reply[3] == ' ') {
                got_banner = true;
                break;
            }
        }
        delay(10);
    }
    if (!got_banner) log_w("FTPS no 220 banner");
    return got_banner;
}

bool FtpsClient::_login() {
    char cmd[64];
    snprintf(cmd, sizeof(cmd), "USER %s", BAMBU_MQTT_USER);
    if (!_sendCmd(cmd, 331)) return false;
    snprintf(cmd, sizeof(cmd), "PASS %s", _code);
    return _sendCmd(cmd, 230);
}

bool FtpsClient::_ensureControl() {
    if (_ctrl && _ctrl->connected()) return true;
    if (!_connectControl()) return false;
    if (!_login()) { _disconnect(); return false; }
    _sendCmd("PBSZ 0", 200);
    _sendCmd("PROT P", 200);   // encrypted data channel — Bambu rejects PROT C (522)
    _sendCmd("TYPE I", 200);
    return true;
}

bool FtpsClient::_sendCmd(const char *cmd, int expected,
                           char *reply_out, size_t reply_sz) {
    String line = String(cmd) + "\r\n";
    _ctrl->print(line);
    _ctrl->flush();

    char reply[256] = {};
    unsigned long t = millis();
    while (millis() - t < (unsigned long)TIMEOUT_MS) {
        if (_ctrl->available()) {
            s_readLine(*_ctrl, reply, sizeof(reply), 1000);
            int code = atoi(reply);
            if (reply[3] == ' ' && code > 0) {
                log_i("FTPS < %s", reply);
                if (reply_out && reply_sz) strncpy(reply_out, reply, reply_sz - 1);
                return code == expected;
            }
        }
        delay(5);
    }
    log_w("FTPS timeout after '%s' (last: %.30s)", cmd, reply);
    return false;
}

bool FtpsClient::_parsePasv(const char *reply, char *data_ip, uint16_t &data_port) {
    const char *p = strchr(reply, '(');
    if (!p) return false;
    int h1, h2, h3, h4, p1, p2;
    if (sscanf(p + 1, "%d,%d,%d,%d,%d,%d", &h1, &h2, &h3, &h4, &p1, &p2) != 6)
        return false;
    if (p1 < 0 || p1 > 255 || p2 < 0 || p2 > 255 ||
        h1 < 0 || h1 > 255 || h2 < 0 || h2 > 255 ||
        h3 < 0 || h3 > 255 || h4 < 0 || h4 > 255) return false;
    // Bambu printers return 227 ... (0,0,0,0,...).  Like standard FTP clients,
    // ignore an unspecified host and use the control-connection host instead.
    if (h1 == 0) {
        snprintf(data_ip, 20, "%s", _ip);
    } else {
        snprintf(data_ip, 20, "%d.%d.%d.%d", h1, h2, h3, h4);
    }
    data_port = (uint16_t)(p1 * 256 + p2);
    return true;
}

void FtpsClient::_drainCtrl(uint32_t timeout_ms) {
    if (!_ctrl || !_ctrl->connected()) return;
    uint32_t t = millis();
    while (millis() - t < timeout_ms) {
        if (_ctrl->available()) {
            char buf[128] = {};
            s_readLine(*_ctrl, buf, sizeof(buf), 600);
            int code = atoi(buf);
            if (buf[3] == ' ' && code > 0) {
                log_i("FTPS < %s", buf);
                if (code == 226 || code >= 400) return;
            }
            t = millis();
        } else delay(5);
    }
}

// ═════════════════════════════════════════════════════════════════════════════
// _openData — CWD + PASV + RETR, then open TLS data channel with session reuse.
//
// Flow:
//   1. CWD to the directory of retr_path
//   2. PASV → data ip:port
//   3. Send RETR <filename> on ctrl (do NOT read reply yet)
//   4. Connect BambuTlsClient to data ip:port, resuming the ctrl session
//      (use_psram=true keeps data TLS out of internal SRAM)
//   5. Wait for 150/125 on ctrl
//   6. Return BambuTlsClient*; caller reads, stop()s, and deletes it,
//      then calls _drainCtrl() for the trailing 226.
// ═════════════════════════════════════════════════════════════════════════════
BambuTlsClient *FtpsClient::_openData(const char *retr_path) {
    // Split path into directory and filename
    char dir[128]   = "/";
    char fname[128] = {};
    const char *slash = strrchr(retr_path, '/');
    if (slash && slash > retr_path) {
        size_t dlen = slash - retr_path;
        if (dlen >= sizeof(dir)) dlen = sizeof(dir) - 1;
        strncpy(dir, retr_path, dlen);
        dir[dlen] = '\0';
        strncpy(fname, slash + 1, sizeof(fname) - 1);
    } else {
        strncpy(fname, (slash ? slash + 1 : retr_path), sizeof(fname) - 1);
    }

    // CWD to directory
    char cwd_cmd[160];
    snprintf(cwd_cmd, sizeof(cwd_cmd), "CWD %s", dir);
    if (!_sendCmd(cwd_cmd, 250)) {
        log_w("FTPS CWD failed: %s", dir);
        return nullptr;
    }

    char pasv_reply[128] = {};
    if (!_sendCmd("PASV", 227, pasv_reply, sizeof(pasv_reply))) return nullptr;

    char     data_ip[20] = {};
    uint16_t data_port   = 0;
    if (!_parsePasv(pasv_reply, data_ip, data_port)) return nullptr;

    // Send RETR, then peek the ctrl channel for ~200ms.
    // If the file does not exist the server sends 550 almost immediately and
    // never starts the TLS handshake on the data port — without this peek the
    // client would hang for the full TIMEOUT_MS before giving up.
    char cmd[192];
    snprintf(cmd, sizeof(cmd), "RETR %s", fname);
    _ctrl->print(String(cmd) + "\r\n");
    _ctrl->flush();

    bool pre_150 = false;
    {
        uint32_t pt = millis();
        while (millis() - pt < 400) {
            if (_ctrl->available()) {
                char peek[128] = {};
                s_readLine(*_ctrl, peek, sizeof(peek), 400);
                int code = atoi(peek);
                if (peek[3] == ' ' && code > 0) {
                    log_i("FTPS < %s", peek);
                    if (code >= 400) {
                        log_w("FTPS RETR pre-rejected (%d): %s", code, retr_path);
                        return nullptr;          // no TLS attempt needed
                    }
                    if (code == 150 || code == 125) pre_150 = true;
                }
                break;
            }
            delay(10);
        }
    }

    // ── Open TLS data channel with session resumption ─────────────────────────
    // use_psram=true: data-channel mbedTLS allocs go to PSRAM so both TLS
    // sessions (ctrl in SRAM, data in PSRAM) coexist without OOM.
    // _has_session: ctrl's mbedtls_ssl_session was saved after handshake;
    // the data channel presents that session ID in its ClientHello → proftpd
    // accepts it and does not return "522 session reuse required".
    BambuTlsClient *data = new BambuTlsClient();
    bool conn_ok = data->connect(data_ip, data_port,
                                 _has_session ? &_session : nullptr,
                                 TIMEOUT_MS, /*use_psram=*/true);
    if (!conn_ok) {
        log_w("FTPS data connect failed for %s", retr_path);
        delete data;
        // Send ABOR — without it the server is stuck waiting for the
        // data connection and will ignore subsequent control commands.
        _ctrl->print("ABOR\r\n"); _ctrl->flush();
        _drainCtrl(2000);
        return nullptr;
    }

    // Wait for 150/125 on ctrl (may already have it from the pre-peek above)
    char     reply[128] = {};
    uint32_t t          = millis();
    bool     started    = pre_150;
    while (!started && millis() - t < 5000) {
        if (_ctrl->available()) {
            s_readLine(*_ctrl, reply, sizeof(reply), 1000);
            int code = atoi(reply);
            if (reply[3] == ' ' && code > 0) {
                log_i("FTPS < %s", reply);
                if (code == 150 || code == 125) { started = true; break; }
                if (code >= 400) {
                    log_w("FTPS RETR rejected (%d): %s", code, retr_path);
                    data->stop(); delete data;
                    return nullptr;
                }
            }
        }
        delay(5);
    }
    if (!started) {
        log_w("FTPS no 150 for %s", retr_path);
        data->stop(); delete data;
        _ctrl->print("ABOR\r\n"); _ctrl->flush();
        _drainCtrl(2000);
        return nullptr;
    }

    log_i("FTPS data open → %s", retr_path);
    LOG_I("FTPS: data open %s", retr_path);
    return data;
}

// ═════════════════════════════════════════════════════════════════════════════
// Download a flat file into out_buf.
// ═════════════════════════════════════════════════════════════════════════════
size_t FtpsClient::_downloadFile(const char *path, uint8_t *buf, size_t max_bytes) {
    s_pbReset();
    BambuTlsClient *data = _openData(path);
    if (!data) return 0;

    size_t   total      = 0;
    uint32_t t          = millis();
    const uint32_t RX_TIMEOUT = TIMEOUT_MS * 4;

    while ((data->connected() || data->available()) &&
           total < max_bytes &&
           millis() - t < RX_TIMEOUT) {
        if (data->available()) {
            int r = data->read(buf + total, max_bytes - total);
            if (r > 0) { total += r; t = millis(); taskYIELD(); }
        } else delay(1);
    }
    data->stop();
    delete data;
    _drainCtrl();
    if (total > 0) LOG_I("FTPS: file %s -> %u bytes", path, (unsigned)total);
    return total;
}

// ═════════════════════════════════════════════════════════════════════════════
// Stream a .3mf (ZIP) and extract the embedded thumbnail PNG.
// Handles Bambu .3mf where every entry uses data-descriptor mode (comp_sz==0
// in the local file header, actual sizes follow the compressed data).
// ═════════════════════════════════════════════════════════════════════════════

// Scan forward in 512-byte chunks until a PK local-file (03 04), central-dir
// (01 02), or EOCD (05 06) signature is found.  Fills next_sig[4]; any bytes
// read past the signature are kept in the pushback buffer for s_read/s_skip.
static bool s_scan_to_pk(BambuTlsClient &s, uint32_t max_scan,
                          uint32_t timeout_ms, uint8_t next_sig[4]) {
    uint8_t  buf[512 + 4];
    size_t   carry   = 0;
    uint32_t scanned = 0;
    for (;;) {
        if (scanned >= max_scan) { s_pbReset(); return false; }
        // Never read more than fits into buf together with the carried bytes.
        size_t want = 512 - carry;
        if (want > max_scan - scanned) want = max_scan - scanned;
        size_t got = 0;
        if (s_pbPos < s_pbLen) {
            size_t avail = s_pbLen - s_pbPos;
            got = avail < want ? avail : want;
            memcpy(buf + carry, s_pb + s_pbPos, got);
            s_pbPos += got;
        } else {
            uint32_t tt = millis();
            while (got < want && millis() - tt < timeout_ms) {
                if (s.available()) {
                    int r = s.read(buf + carry + got, want - got);
                    if (r > 0) { got += (size_t)r; tt = millis(); }
                    else delay(1);
                } else {
                    if (!s.connected()) break;
                    delay(1);
                }
            }
        }
        if (got == 0) return false;
        scanned += (uint32_t)got;
        size_t total = carry + got;
        for (size_t i = 0; i + 4 <= total; i++) {
            if (buf[i] == 'P' && buf[i + 1] == 'K') {
                uint8_t a = buf[i + 2], b = buf[i + 3];
                if ((a == 3 && b == 4) || (a == 1 && b == 2) || (a == 5 && b == 6)) {
                    memcpy(next_sig, buf + i, 4);
                    s_pbReset();
                    size_t extra = total - (i + 4);
                    if (extra > sizeof(s_pb)) extra = sizeof(s_pb);
                    memcpy(s_pb, buf + i + 4, extra);
                    s_pbLen = extra;
                    return true;
                }
            }
        }
        size_t keep = total < 3 ? total : 3;
        memmove(buf, buf + total - keep, keep);
        carry = keep;
        if ((++s_yieldCnt & 3) == 0) vTaskDelay(1);
    }
}

size_t FtpsClient::_extractFromMf(const char *path, uint16_t plate_num,
                                  uint8_t *out_buf, size_t max_bytes) {
    s_pbReset();
    BambuTlsClient *data = _openData(path);
    if (!data) return 0;

    const uint32_t MAX_SCAN     = 3UL * 1024 * 1024;
    const uint32_t DATA_TIMEOUT = TIMEOUT_MS * 6;
    uint32_t scanned  = 0;
    size_t   result   = 0;
    bool     have_sig = false;
    uint8_t  next_sig[4] = {};

    // ── Preview-candidate accumulator ─────────────────────────────
    // We scan the WHOLE zip and buffer every Metadata preview (plate_* /
    // thumbnail) in PSRAM, then choose the best one after scanning.  This
    // handles multi-plate files (plate_1..N) AND single-plate sliced cache
    // files that normalise the preview to "plate_1" regardless of the plate
    // being printed — we never have to guess ordering or rewind the stream.
    struct Cand {
        char     name[64];
        uint8_t *comp;      // raw compressed bytes (PSRAM)
        size_t   clen;
        int      method;
        bool     exact;     // matches requested plate exactly
    };
    Cand cands[32];
    int   ncand = 0;

    while (scanned < MAX_SCAN) {
        uint8_t sig[4];
        if (have_sig) {
            memcpy(sig, next_sig, 4);
            have_sig = false;
        } else {
            if (!s_read(*data, sig, 4, DATA_TIMEOUT)) { log_w("FTPS ZIP: timeout @ sig"); break; }
            scanned += 4;
        }

        if (sig[0]=='P' && sig[1]=='K' &&
            ((sig[2]==1 && sig[3]==2) || (sig[2]==5 && sig[3]==6))) {
            log_i("FTPS ZIP: central-dir reached, thumbnail not found");
            break;
        }
        if (!(sig[0]=='P' && sig[1]=='K' && sig[2]==3 && sig[3]==4)) {
            log_w("FTPS ZIP: unexpected sig %02x%02x%02x%02x at offset %u",
                  sig[0], sig[1], sig[2], sig[3], scanned - 4);
            break;
        }

        uint8_t hdr[26];
        if (!s_read(*data, hdr, 26, DATA_TIMEOUT)) break;
        scanned += 26;

        uint16_t flags     = hdr[2]  | (uint16_t(hdr[3])  << 8);
        uint16_t method    = hdr[4]  | (uint16_t(hdr[5])  << 8);
        uint32_t comp_sz   = hdr[14] | (uint32_t(hdr[15]) << 8)
                           | (uint32_t(hdr[16]) << 16) | (uint32_t(hdr[17]) << 24);
        uint16_t fname_len = hdr[22] | (uint16_t(hdr[23]) << 8);
        uint16_t extra_len = hdr[24] | (uint16_t(hdr[25]) << 8);

        char fname[256] = {};
        uint16_t to_read_n = (fname_len < 255) ? fname_len : 255;
        if (!s_read(*data, (uint8_t *)fname, to_read_n, DATA_TIMEOUT)) break;
        scanned += fname_len;
        if (fname_len > to_read_n && !s_skip(*data, fname_len - to_read_n, DATA_TIMEOUT)) break;
        if (!s_skip(*data, extra_len, DATA_TIMEOUT)) break;
        scanned += extra_len;

        // Streaming = data-descriptor flag; comp_sz may be 0 in header
        bool streaming = (flags & 0x08) && (comp_sz == 0);

        // ── Preview candidate: buffer it, keep scanning ──────────────
        // Only image entries are previews.  The .3mf also contains
        // Metadata/plate_N.gcode and .json entries; treating those as
        // candidates picked the gcode (largest entry) and failed to inflate it.
        bool is_thumb = (strncmp(fname, "Metadata/thumbnail", 18) == 0) &&
                        isPreviewImageName(fname);
        bool is_plate = (strncmp(fname, "Metadata/plate_",  15) == 0) &&
                        isPreviewImageName(fname);
        if (!is_thumb && !is_plate) {
            if (streaming) {
                // Scan to next PK signature; bytes consumed are data + descriptor
                log_i("FTPS ZIP: scanning past '%s' (streaming entry)", fname);
                if (!s_scan_to_pk(*data, MAX_SCAN, DATA_TIMEOUT, next_sig)) break;
                have_sig = true;
            } else {
                if (!s_skip(*data, comp_sz, DATA_TIMEOUT)) break;
                scanned += comp_sz;
                if (flags & 0x08) { s_skip(*data, 16, DATA_TIMEOUT); scanned += 16; }
            }
            continue;
        }

        // Does this entry match the currently-printing plate exactly?
        bool exact = false;
        if (is_plate && plate_num > 0) {
            char want[24];
            snprintf(want, sizeof(want), "Metadata/plate_%u", plate_num);
            size_t wl = strlen(want);
            exact = (strncmp(fname, want, wl) == 0 && fname[wl] == '.');
        }

        if (ncand >= 32) {
            log_w("FTPS ZIP: too many preview candidates, skipping '%s'", fname);
            if (streaming) { if (!s_scan_to_pk(*data, MAX_SCAN, DATA_TIMEOUT, next_sig)) break; have_sig = true; }
            else { if (!s_skip(*data, comp_sz, DATA_TIMEOUT)) break; }
            continue;
        }

        Cand &c  = cands[ncand++];
        strncpy(c.name, fname, sizeof(c.name) - 1);
        c.method = method;
        c.exact  = exact;
        c.comp   = nullptr;
        c.clen   = 0;

        if (streaming) {
            // Collect bytes into PSRAM until next PK sig, then strip the
            // trailing data descriptor to get raw compressed data.
            // The buffer grows on demand (8 KB -> ... -> MAX_COMP): the raw
            // preview PNGs in Metadata/ are only a few KB each, so reserving
            // 512 KB per candidate quickly exhausted PSRAM on multi-plate files.
            const size_t MAX_COMP = 512 * 1024;
            size_t cap = 8192;
            uint8_t *cbuf = (uint8_t *)heap_caps_malloc(cap,
                                MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            if (!cbuf) cbuf = (uint8_t *)malloc(cap);
            if (!cbuf) {
                log_w("FTPS ZIP: OOM buffering streaming ptr");
                ncand--;
                if (!s_scan_to_pk(*data, MAX_SCAN, DATA_TIMEOUT, next_sig)) break;
                have_sig = true;
                continue;
            }

            size_t  clen = 0;
            uint8_t w[4] = {};
            int     wn   = 0;
            bool    overflow = false;
            for (;;) {
                uint8_t b;
                if (!s_read(*data, &b, 1, DATA_TIMEOUT)) break; // stream closed = end
                if (clen >= cap) {
                    if (cap >= MAX_COMP) { overflow = true; break; }
                    size_t ncap = cap * 2;
                    if (ncap > MAX_COMP) ncap = MAX_COMP;
                    uint8_t *nb = (uint8_t *)heap_caps_malloc(ncap,
                                      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
                    if (!nb) nb = (uint8_t *)malloc(ncap);
                    if (!nb) { overflow = true; break; }
                    memcpy(nb, cbuf, clen);
                    heap_caps_free(cbuf);
                    cbuf = nb;
                    cap  = ncap;
                }
                cbuf[clen++] = b;
                w[0]=w[1]; w[1]=w[2]; w[2]=w[3]; w[3]=b;
                if (++wn >= 4 && w[0]=='P' && w[1]=='K' &&
                    ((w[2]==3&&w[3]==4)||(w[2]==1&&w[3]==2)||(w[2]==5&&w[3]==6))) {
                    clen -= 4; // remove PK sig from buffer
                    memcpy(next_sig, w, 4);
                    have_sig = true;
                    break;
                }
            }
            if (overflow) {
                log_w("FTPS ZIP: streaming entry '%s' too large, skipped", fname);
                heap_caps_free(cbuf);
                ncand--;
                if (!s_scan_to_pk(*data, MAX_SCAN, DATA_TIMEOUT, next_sig)) break;
                have_sig = true;
                continue;
            }
            // Strip data descriptor: [optional sig 50 4B 07 08] CRC(4) compSz(4) uncompSz(4)
            if (clen >= 16 &&
                cbuf[clen-16]==0x50 && cbuf[clen-15]==0x4B &&
                cbuf[clen-14]==0x07 && cbuf[clen-13]==0x08) {
                clen -= 16;
            } else if (clen >= 12) {
                clen -= 12;
            }
            c.comp = cbuf;
            c.clen = clen;
            log_i("FTPS ZIP: buffered streaming '%s' %uB (cap %uB)", fname,
                  (unsigned)clen, (unsigned)cap);
        } else {
            // Non-streaming: comp_sz is known in the local header
            if (comp_sz == 0 || comp_sz > 1024UL * 1024) {
                log_w("FTPS ZIP: cand comp_sz=%u out of range", comp_sz);
                ncand--;
                // Consume the entry so the next header is not read from payload.
                if (comp_sz <= 1024UL * 1024) {
                    if (!s_skip(*data, comp_sz, DATA_TIMEOUT)) break;
                    scanned += comp_sz;
                    if (flags & 0x08) { s_skip(*data, 16, DATA_TIMEOUT); scanned += 16; }
                }
                continue;
            }
            uint8_t *cbuf = (uint8_t *)heap_caps_malloc(comp_sz,
                                MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            if (!cbuf) cbuf = (uint8_t *)malloc(comp_sz);
            if (!cbuf) {
                log_w("FTPS ZIP: OOM non-streaming cand");
                ncand--;
                if (!s_skip(*data, comp_sz, DATA_TIMEOUT)) break;
                scanned += comp_sz;
                if (flags & 0x08) { s_skip(*data, 16, DATA_TIMEOUT); scanned += 16; }
                continue;
            }
            if (s_read(*data, cbuf, comp_sz, DATA_TIMEOUT * 2)) {
                c.comp = cbuf;
                c.clen = comp_sz;
                log_i("FTPS ZIP: buffered '%s' %uB", fname, (unsigned)comp_sz);
            } else {
                free(cbuf);
                ncand--;
            }
        }
    }

    // ── Pick the best buffered preview after the full scan ────────
    // Priority: exact requested plate > generic thumbnail > any plate_*.
    int pickExact = -1, pickGeneric = -1, pickPlate = -1;
    for (int i = 0; i < ncand; i++) {
        Cand &d = cands[i];
        if (d.exact) {
            if (pickExact < 0 || d.clen > cands[pickExact].clen) pickExact = i;
        } else if (strncmp(d.name, "Metadata/thumbnail", 18) == 0) {
            if (pickGeneric < 0 || d.clen > cands[pickGeneric].clen) pickGeneric = i;
        } else if (strncmp(d.name, "Metadata/plate_", 15) == 0) {
            if (pickPlate < 0 || d.clen > cands[pickPlate].clen) pickPlate = i;
        }
    }
    int pick = (pickExact >= 0) ? pickExact
             : (pickGeneric >= 0) ? pickGeneric
             : (pickPlate >= 0)  ? pickPlate : -1;

    if (pick >= 0 && cands[pick].comp && cands[pick].clen > 0) {
        Cand &d = cands[pick];
        log_i("FTPS ZIP: thumb from '%s' (%uB, method=%d)", d.name,
              (unsigned)d.clen, d.method);
        if (d.method == 0) {
            size_t n = min(d.clen, max_bytes);
            memcpy(out_buf, d.comp, n);
            result = n;
        } else if (d.method == 8) {
            unsigned long destlen = (unsigned long)max_bytes;
            unsigned long srclen  = (unsigned long)d.clen;
            int ret = puff(out_buf, &destlen, d.comp, &srclen);
            if (ret == 0) result = (size_t)destlen;
            else log_w("FTPS inflate error %d [%s]", ret, d.name);
        } else {
            log_w("FTPS ZIP: unsupported method %d for '%s'", d.method, d.name);
        }
    } else {
        log_w("FTPS ZIP: no usable preview found (%d candidates)", ncand);
    }

    for (int i = 0; i < ncand; i++) {
        if (cands[i].comp) free(cands[i].comp);
    }

    data->stop();
    delete data;
    _drainCtrl();
    if (result > 0) LOG_I("FTPS: 3mf %s -> %u bytes (%d prev)", path, (unsigned)result, ncand);
    else            LOG_W("FTPS: 3mf %s no preview (%d prev)", path, ncand);
    return result;
}

// ═════════════════════════════════════════════════════════════════════════════
// _listNames — CWD → PASV → LIST/NLST → TLS data (session resumed) → names
// ═════════════════════════════════════════════════════════════════════════════
static const char *listEntryName(const char *line, int pass) {
    // Skip blank lines, "total N" and similarly uninteresting entries.
    while (*line == ' ' || *line == '\t') line++;
    if (!*line) return nullptr;
    if (strncmp(line, "total ", 6) == 0) return nullptr;

    if (pass == 1) return line;  // NLST returns bare names

    // UNIX LIST: perms links owner group size Mon DD HH:MM name
    // Find the three-letter month token and skip the following day/time field.
    static const char *months = "JanFebMarAprMayJunJulAugSepOctNovDec";
    for (const char *p = line; p[0] && p[1] && p[2]; p++) {
        if ((p == line || p[-1] == ' ') && p[3] == ' ') {
            bool mon = false;
            for (int m = 0; m < 12; m++) {
                if (strncmp(p, months + m * 3, 3) == 0) { mon = true; break; }
            }
            if (mon) {
                const char *q = p + 3;
                for (int fields = 0; fields < 2; fields++) {  // day, time/year
                    while (*q == ' ') q++;
                    while (*q && *q != ' ') q++;
                }
                while (*q == ' ') q++;
                if (*q) return q;
            }
        }
    }
    // DOS LIST or unknown format: last whitespace-separated token.
    const char *last = strrchr(line, ' ');
    if (last && last[1]) return last + 1;
    return line;
}

int FtpsClient::_listNames(const char *dir, char names[][96], int maxNames) {
    if (!_ctrl || !_ensureControl() || maxNames <= 0) return 0;
    s_pbReset();
    int found = 0;

    char cwd_cmd[160];
    snprintf(cwd_cmd, sizeof(cwd_cmd), "CWD %s", dir);
    if (!_sendCmd(cwd_cmd, 250)) {
        log_w("FTPS CWD failed for listing: %s", dir);
        return 0;
    }

    for (int pass = 0; pass < 2 && found == 0; pass++) {
        char pasv_reply[128] = {};
        if (!_sendCmd("PASV", 227, pasv_reply, sizeof(pasv_reply))) return 0;
        char     data_ip[20] = {};
        uint16_t data_port   = 0;
        if (!_parsePasv(pasv_reply, data_ip, data_port)) return 0;

        const char *list_cmd = (pass == 0) ? "LIST\r\n" : "NLST\r\n";
        _ctrl->print(list_cmd);
        _ctrl->flush();

        BambuTlsClient *data = new BambuTlsClient();
        bool conn_ok = data->connect(data_ip, data_port,
                                     _has_session ? &_session : nullptr,
                                     TIMEOUT_MS, /*use_psram=*/true);
        if (!conn_ok) {
            log_w("FTPS list data connect failed for %s", dir);
            delete data;
            _ctrl->print("ABOR\r\n"); _ctrl->flush();
            _drainCtrl(2000);
            return 0;
        }

        char reply[128] = {};
        uint32_t t = millis();
        bool started = false;
        while (millis() - t < 5000) {
            if (_ctrl->available()) {
                s_readLine(*_ctrl, reply, sizeof(reply), 1000);
                int code = atoi(reply);
                if (reply[3] == ' ' && code > 0) {
                    if (code == 150 || code == 125) { started = true; break; }
                    if (code >= 400) {
                        log_w("FTPS list rejected (%d) for %s", code, dir);
                        data->stop(); delete data;
                        _drainCtrl(2000);
                        return 0;
                    }
                }
            }
            delay(2);
        }
        if (!started) {
            log_w("FTPS list no 150 for %s", dir);
            data->stop(); delete data;
            _ctrl->print("ABOR\r\n"); _ctrl->flush();
            _drainCtrl(2000);
            return 0;
        }

        char line[256];
        size_t lineLen = 0;
        uint32_t lastRx = millis();
        bool gotAny = false;
        while ((data->connected() || data->available()) &&
               millis() - lastRx < 5000) {
            if (!data->available()) { delay(1); continue; }
            int ch = data->read();
            if (ch < 0) { if (!data->connected()) break; continue; }
            gotAny = true;
            lastRx = millis();
            if (ch == '\r') continue;
            if (ch != '\n') {
                if (lineLen + 1 < sizeof(line)) line[lineLen++] = (char)ch;
                continue;
            }
            line[lineLen] = '\0';
            lineLen = 0;
            const char *name = listEntryName(line, pass);
            if (!name || !*name) continue;
            if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
            while (*name == '/') name++;
            if (!*name || strlen(name) >= 96) continue;
            bool dup = false;
            for (int i = 0; i < found; i++) {
                if (strcmp(names[i], name) == 0) { dup = true; break; }
            }
            if (dup) continue;
            if (found < maxNames) {
                strncpy(names[found], name, 95);
                names[found][95] = '\0';
                found++;
            }
        }
        if (lineLen > 0) {
            line[lineLen] = '\0';
            const char *name = listEntryName(line, pass);
            if (name && *name && strcmp(name, ".") != 0 && strcmp(name, "..") != 0 &&
                strlen(name) < 96 && found < maxNames) {
                bool dup = false;
                for (int i = 0; i < found; i++) {
                    if (strcmp(names[i], name) == 0) { dup = true; break; }
                }
                if (!dup) { strncpy(names[found], name, 95); names[found][95] = '\0'; found++; }
            }
        }
        (void)gotAny;
        data->stop();
        delete data;
        _drainCtrl(3000);
    }
    return found;
}

// ═════════════════════════════════════════════════════════════════════════════
// _listDir — CWD → PASV → LIST → TLS data (session resumed) → drain ctrl
// ═════════════════════════════════════════════════════════════════════════════
void FtpsClient::_listDir(const char *dir) {
    if (!_ctrl) return;
    s_pbReset();

    char cwd_cmd[160];
    snprintf(cwd_cmd, sizeof(cwd_cmd), "CWD %s", dir);
    if (!_sendCmd(cwd_cmd, 250)) {
        log_w("FTPS CWD failed for listing: %s", dir);
        return;
    }

    for (int pass = 0; pass < 2; pass++) {
        char     pasv_reply[128] = {};
        if (!_sendCmd("PASV", 227, pasv_reply, sizeof(pasv_reply))) return;
        char     data_ip[20] = {};
        uint16_t data_port   = 0;
        if (!_parsePasv(pasv_reply, data_ip, data_port)) return;

        const char *list_cmd = (pass == 0) ? "LIST\r\n" : "NLST\r\n";
        _ctrl->print(list_cmd);
        _ctrl->flush();

        // TLS data channel — session resumed from ctrl (same logic as _openData)
        BambuTlsClient *data = new BambuTlsClient();
        bool conn_ok = data->connect(data_ip, data_port,
                                     _has_session ? &_session : nullptr,
                                     TIMEOUT_MS, /*use_psram=*/true);
        if (!conn_ok) {
            log_w("FTPS LIST data connect failed for %s", dir);
            delete data;
            _drainCtrl();
            return;
        }

        // Wait for 150 on ctrl
        char     reply[128] = {};
        uint32_t t          = millis();
        bool     started    = false;
        while (millis() - t < 5000) {
            if (_ctrl->available()) {
                s_readLine(*_ctrl, reply, sizeof(reply), 1000);
                int code = atoi(reply);
                if (reply[3] == ' ' && code > 0) {
                    log_i("FTPS < %s", reply);
                    if (code == 150 || code == 125) { started = true; break; }
                    if (code >= 400) {
                        log_w("FTPS LIST rejected (%d) for %s", code, dir);
                        data->stop(); delete data;
                        return;
                    }
                }
            }
            delay(5);
        }
        if (!started) {
            log_w("FTPS LIST no 150 for %s", dir);
            data->stop(); delete data;
            _drainCtrl();
            return;
        }

        log_i("FTPS DIR %s (pass %d):", dir, pass);
        uint32_t dt = millis();
        String   line;
        int      count = 0;
        while ((data->connected() || data->available()) && millis() - dt < 5000) {
            if (data->available()) {
                char c = (char)data->read();
                if (c == '\n') {
                    line.trim();
                    if (line.length()) { log_i("  %s", line.c_str()); count++; }
                    line = "";
                    dt   = millis();
                } else {
                    line += c;
                }
            } else delay(1);
        }
        if (line.length()) { log_i("  %s", line.c_str()); count++; }
        data->stop();
        delete data;
        _drainCtrl();

        if (count > 0) break;
        if (pass == 0) log_i("FTPS LIST empty for %s, retrying with NLST", dir);
    }
}

// ═════════════════════════════════════════════════════════════════════════════
// Public entry point
// ═════════════════════════════════════════════════════════════════════════════
size_t FtpsClient::downloadThumbnail(const char *job_name,
                                     const char *gcode_file,
                                     uint16_t    plate_num,
                                     uint8_t    *out_buf,
                                     size_t      max_bytes) {
    log_i("FTPS thumb job='%s' gcode='%s' plate=%u",
          job_name   ? job_name   : "(null)",
          gcode_file ? gcode_file : "(null)",
          plate_num);
    LOG_I("FTPS: job='%s' gcode='%s' plate=%u",
          job_name ? job_name : "", gcode_file ? gcode_file : "",
          (unsigned)plate_num);
    if (!_ensureControl()) {
        log_w("FTPS ctrl connect failed");
        LOG_W("FTPS: control connect failed");
        return 0;
    }

    size_t got = 0;

    // ── 0. Primary: derive path from gcode_file hint ─────────────────────────
    if (gcode_file && strlen(gcode_file) > 6) {
        char base[128] = {};
        strncpy(base, gcode_file, sizeof(base) - 1);
        const char *gcode_exts[] = { ".gcode", ".g", nullptr };
        for (int i = 0; gcode_exts[i]; i++) {
            size_t blen = strlen(base), elen = strlen(gcode_exts[i]);
            if (blen > elen && strcmp(base + blen - elen, gcode_exts[i]) == 0) {
                base[blen - elen] = '\0';
                break;
            }
        }

        const char *img_exts[] = { ".png", ".jpg", nullptr };

        // Try A: full path as-is
        for (int i = 0; img_exts[i] && !got; i++) {
            char path[160];
            snprintf(path, sizeof(path), "%s%s", base, img_exts[i]);
            log_i("FTPS trying (full path): %s", path);
            if (_ensureControl())
                got = _downloadFile(path, out_buf, max_bytes);
        }

        // Try B: strip SD mount prefix ("/data/" or "/sdcard/")
        const char *ftp_base = base;
        if      (strncmp(base, "/data/",   6) == 0) ftp_base = base + 5;
        else if (strncmp(base, "/sdcard/", 8) == 0) ftp_base = base + 7;

        if (ftp_base != base) {
            for (int i = 0; img_exts[i] && !got; i++) {
                char path[160];
                snprintf(path, sizeof(path), "%s%s", ftp_base, img_exts[i]);
                log_i("FTPS trying (stripped): %s", path);
                if (_ensureControl())
                    got = _downloadFile(path, out_buf, max_bytes);
            }
        }
    }

    // ── 1. .3mf in / then /cache/ ────────────────────────────────────────────
    // Bambu stores files as "{name}.gcode.3mf" (not just "{name}.3mf"),
    // so try the .gcode.3mf variant first, then the bare .3mf as a fallback.
    // The printer appends "_plate_N" to subtask_name for multi-plate prints
    // (e.g. "BambuTagger-FaceBuddy_plate_2") while the cached file keeps the
    // project name ("BambuTagger-FaceBuddy.gcode.3mf").  Try the full name first,
    // then the name with the "_plate_N" suffix stripped.
    char job_base[96];
    strlcpy(job_base, job_name ? job_name : "", sizeof(job_base));
    {
        char *suf = strstr(job_base, "_plate_");
        if (suf && suf > job_base) {
            const char *d = suf + 7;
            bool digits = (*d != '\0');
            for (const char *q = d; *q; q++) {
                if (*q < '0' || *q > '9') { digits = false; break; }
            }
            if (digits) {
                if (plate_num == 0) {
                    int v = atoi(d);
                    if (v > 0 && v <= 65535) plate_num = (uint16_t)v;
                }
                *suf = '\0';
                log_i("FTPS thumb: using base job '%s' (plate %u)", job_base, (unsigned)plate_num);
            }
        }
    }
    const char *jobs[2] = {job_name, job_base};
    int jobCount = (job_base[0] && strcmp(job_name, job_base) != 0) ? 2 : 1;

    if (!got) {
        const char *dirs[]    = { "/cache/", "/", nullptr };
        const char *mf_exts[] = { ".gcode.3mf", ".3mf", nullptr };
        for (int j = 0; j < jobCount && !got; j++) {
            for (int d = 0; dirs[d] && !got; d++) {
                for (int e = 0; mf_exts[e] && !got; e++) {
                    char mf_path[160];
                    snprintf(mf_path, sizeof(mf_path), "%s%s%s", dirs[d], jobs[j], mf_exts[e]);
                    log_i("FTPS trying .3mf: %s", mf_path);
                    if (_ensureControl())
                        got = _extractFromMf(mf_path, plate_num, out_buf, max_bytes);
                }
            }
        }
    }

    // ── 2. Flat image named after job in / and /cache/ ───────────────────────
    if (!got) {
        const char *dirs[] = { "/", "/cache/", nullptr };
        const char *exts[] = { ".jpg", ".png", ".jpeg", nullptr };
        for (int j = 0; j < jobCount && !got; j++) {
            for (int d = 0; dirs[d] && !got; d++) {
                for (int i = 0; exts[i] && !got; i++) {
                    if (!_ensureControl()) break;
                    char path[128];
                    snprintf(path, sizeof(path), "%s%s%s", dirs[d], jobs[j], exts[i]);
                    log_i("FTPS trying flat: %s", path);
                    got = _downloadFile(path, out_buf, max_bytes);
                }
            }
        }
    }

    // ── 3. Last-resort generic thumb names ───────────────────────────────────
    if (!got) {
        const char *generic[] = { "/thumb.jpg", "/cache/thumb.jpg", nullptr };
        for (int i = 0; generic[i] && !got; i++) {
            if (_ensureControl())
                got = _downloadFile(generic[i], out_buf, max_bytes);
        }
    }

    // ── 4. Directory listing fallback ────────────────────────────────────────
    // Printer cache filenames do not always match the MQTT subtask/job name
    // (multi-plate projects, renamed files, prints started from another app).
    // List the cache/root and pick the entry that actually matches this job.
    if (!got && job_name && job_name[0]) {
        const char *listDirs[] = { "/cache", "/", nullptr };
        char names[24][96];
        for (int d = 0; listDirs[d] && !got; d++) {
            if (!_ensureControl()) break;
            int n = _listNames(listDirs[d], names, 24);
            if (n <= 0) {
                LOG_W("FTPS: list %s empty", listDirs[d]);
                continue;
            }
            // Log a compact sample so a future failure is diagnosable from the
            // web log without serial access.
            char sample[96] = {};
            for (int i = 0; i < n && i < 3; i++) {
                if (i && strlen(sample) + 2 < sizeof(sample)) strcat(sample, ",");
                if (strlen(sample) + strlen(names[i]) + 1 < sizeof(sample))
                    strcat(sample, names[i]);
            }
            LOG_I("FTPS: list %s %d [%.80s]", listDirs[d], n, sample);
            for (int i = 0; i < n && !got; i++) {
                const char *name = names[i];
                // Match against the job name with and without trailing _plate_N.
                bool match = false;
                if (job_name[0] && strstr(name, job_name)) match = true;
                if (!match && job_base[0] && strstr(name, job_base)) match = true;
                if (!match) continue;
                bool is3mf = endsWithIgnoreCase(name, ".3mf");
                bool isImg = endsWithIgnoreCase(name, ".jpg") ||
                             endsWithIgnoreCase(name, ".jpeg") ||
                             endsWithIgnoreCase(name, ".png");
                if (!is3mf && !isImg) continue;
                char path[160];
                snprintf(path, sizeof(path), "%s/%s", listDirs[d], name);
                if (!_ensureControl()) break;
                if (is3mf) got = _extractFromMf(path, plate_num, out_buf, max_bytes);
                else       got = _downloadFile(path, out_buf, max_bytes);
                if (got) LOG_I("FTPS: listed match %s", path);
            }
        }
    }

    _disconnect();
    log_i("FTPS thumb result: %u bytes", got);
    if (got) LOG_I("FTPS: result %u bytes", (unsigned)got);
    else     LOG_W("FTPS: no preview found for '%s'", job_name ? job_name : "");
    return got;
}
