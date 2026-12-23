// TLS for the browser, with BearSSL (ports/bearssl) over a kernel socket.
// One connection at a time.
//
// NOT CHECKED: the server's certificate. What is sent and received is
// encrypted, but nothing proves who is at the other end: that needs a list
// of trusted authorities and the date, and the OS has no clock yet.

#include <unholy.h>
#include <string.h>
#include <bearssl.h>

#define TLS_ERR_FAILED  -60     // see tlsError()
#define TLS_TIMEOUT_MS  20000

// ---- "trust anyone": only read the server's key from its certificate ----

typedef struct {
    const br_x509_class* vtable;
    br_x509_decoder_context decoder;
    unsigned certificates;
} AnyoneX509;

static void anyoneStartChain(const br_x509_class** ctx, const char* serverName) {
    (void)serverName;
    ((AnyoneX509*)ctx)->certificates = 0;
}

// The first certificate of the chain is the server's own.
static void anyoneStartCert(const br_x509_class** ctx, uint32_t length) {
    AnyoneX509* x = (AnyoneX509*)ctx;
    (void)length;
    if (x->certificates == 0) br_x509_decoder_init(&x->decoder, 0, 0);
}

static void anyoneAppend(const br_x509_class** ctx, const unsigned char* buf, size_t len) {
    AnyoneX509* x = (AnyoneX509*)ctx;
    if (x->certificates == 0) br_x509_decoder_push(&x->decoder, buf, len);
}

static void anyoneEndCert(const br_x509_class** ctx) {
    ((AnyoneX509*)ctx)->certificates++;
}

static unsigned anyoneEndChain(const br_x509_class** ctx) {
    AnyoneX509* x = (AnyoneX509*)ctx;
    if (x->certificates == 0) return BR_ERR_X509_EMPTY_CHAIN;
    if (!br_x509_decoder_get_pkey(&x->decoder)) {
        int err = br_x509_decoder_last_error(&x->decoder);
        return err ? err : BR_ERR_X509_TRUNCATED;
    }
    return 0;
}

static const br_x509_pkey* anyoneGetPkey(const br_x509_class* const* ctx, unsigned* usages) {
    AnyoneX509* x = (AnyoneX509*)ctx;
    if (usages) *usages = BR_KEYTYPE_KEYX | BR_KEYTYPE_SIGN;
    return br_x509_decoder_get_pkey(&x->decoder);
}

static const br_x509_class ANYONE = {
    sizeof(AnyoneX509),
    anyoneStartChain, anyoneStartCert, anyoneAppend, anyoneEndCert, anyoneEndChain, anyoneGetPkey
};

// ---- state ----------------------------------------------------------------

static br_ssl_client_context client;
static br_x509_minimal_context unusedX509;      // br_ssl_client_init_full wants one
static AnyoneX509 anyone;
static unsigned char records[BR_SSL_BUFSIZE_BIDI];
static long sock;
static int lastError;
static int weakRandom;

#define ENGINE (&client.eng)

// ---- random numbers ---------------------------------------------------------

static unsigned long rdtsc(void) {
    unsigned int lo, hi;
    __asm__ volatile ("rdtsc" : "=a"(lo), "=d"(hi));
    return ((unsigned long)hi << 32) | lo;
}

static int hasRdrand(void) {
    unsigned int a = 1, b = 0, c = 0, d = 0;
    __asm__ volatile ("cpuid" : "+a"(a), "=b"(b), "+c"(c), "=d"(d));
    return (c >> 30) & 1;
}

// 32 bytes for BearSSL's generator: from the CPU's own (RDRAND) when it has
// one. Otherwise from how long things take, which is much easier to guess:
// tlsWeakRandom() then says so.
static void seed(unsigned char* out) {
    weakRandom = !hasRdrand();
    for (int i = 0; i < 4; i++) {
        unsigned long v = 0;
        if (!weakRandom) {
            unsigned char ok = 0;
            for (int tries = 0; tries < 100 && !ok; tries++) {
                __asm__ volatile ("rdrand %0; setc %1" : "=r"(v), "=qm"(ok));
            }
            if (!ok) weakRandom = 1;
        }
        if (weakRandom) {
            for (int k = 0; k < 64; k++) {
                yield();
                v = (v << 1) ^ (v >> 63) ^ rdtsc();
            }
            v ^= uptime() * 0x9E3779B97F4A7C15ul;
        }
        memcpy(out + i * 8, &v, 8);
    }
}

// ---- records between the socket and BearSSL ---------------------------------

// Send the records BearSSL has ready. Returns 0 or a network error.
static long push(void) {
    size_t len = 0;
    unsigned char* buf = br_ssl_engine_sendrec_buf(ENGINE, &len);
    long r = netSend(sock, buf, len);
    if (r < 0) return r;
    br_ssl_engine_sendrec_ack(ENGINE, len);
    return 0;
}

// Give BearSSL what arrived, waiting at most timeoutMs: like netRecv.
static long pull(unsigned long timeoutMs) {
    size_t len = 0;
    unsigned char* buf = br_ssl_engine_recvrec_buf(ENGINE, &len);
    long r = netRecv(sock, buf, len, timeoutMs);
    if (r > 0) br_ssl_engine_recvrec_ack(ENGINE, r);
    return r;
}

static long failed(void) {
    lastError = br_ssl_engine_last_error(ENGINE);
    return TLS_ERR_FAILED;
}

// ---- for the browser --------------------------------------------------------

// Start TLS on a connected socket, with `host` as the server's name. The
// handshake itself happens in the first tlsSend.
void tlsStart(long socket, const char* host) {
    unsigned char entropy[32];
    sock = socket;
    lastError = 0;
    br_ssl_client_init_full(&client, &unusedX509, 0, 0);
    anyone.vtable = &ANYONE;
    br_ssl_engine_set_x509(ENGINE, &anyone.vtable);
    br_ssl_engine_set_buffer(ENGINE, records, sizeof(records), 1);
    seed(entropy);
    br_ssl_engine_inject_entropy(ENGINE, entropy, sizeof(entropy));
    br_ssl_client_reset(&client, host, 0);
}

// Send everything. Returns `size`, a network error, or TLS_ERR_FAILED.
long tlsSend(const void* data, unsigned long size) {
    unsigned long done = 0;
    unsigned long start = uptime();
    while (1) {
        unsigned state = br_ssl_engine_current_state(ENGINE);
        if (state & BR_SSL_CLOSED) return failed();
        if (state & BR_SSL_SENDREC) {
            long r = push();
            if (r < 0) return r;
            continue;
        }
        if (done == size) return (long)size;        // all of it left as records
        if (state & BR_SSL_SENDAPP) {
            size_t len = 0;
            unsigned char* buf = br_ssl_engine_sendapp_buf(ENGINE, &len);
            if (len > size - done) len = size - done;
            memcpy(buf, (const unsigned char*)data + done, len);
            br_ssl_engine_sendapp_ack(ENGINE, len);
            done += len;
            if (done == size) br_ssl_engine_flush(ENGINE, 0);
            continue;
        }
        // Still in the handshake: BearSSL waits for the server.
        if (!(state & BR_SSL_RECVREC)) return failed();
        long r = pull(200);
        if (r == 0) return UNHOLY_ERR_NET_RESET;
        if (r < 0 && r != UNHOLY_ERR_NET_TIMEOUT) return r;
        if (uptime() - start > TLS_TIMEOUT_MS) return UNHOLY_ERR_NET_TIMEOUT;
    }
}

// Like netRecv with a timeout of 0: what is there now (> 0), 0 at the end,
// UNHOLY_ERR_NET_TIMEOUT if nothing yet, another network error, or
// TLS_ERR_FAILED.
long tlsRecv(void* out, unsigned long max) {
    while (1) {
        unsigned state = br_ssl_engine_current_state(ENGINE);
        if (state & BR_SSL_RECVAPP) {
            size_t len = 0;
            unsigned char* buf = br_ssl_engine_recvapp_buf(ENGINE, &len);
            if (len > max) len = max;
            memcpy(out, buf, len);
            br_ssl_engine_recvapp_ack(ENGINE, len);
            return (long)len;
        }
        if (state & BR_SSL_CLOSED) {
            int err = br_ssl_engine_last_error(ENGINE);
            return err == BR_ERR_OK ? 0 : failed();
        }
        if (state & BR_SSL_SENDREC) {
            long r = push();
            if (r < 0) return r;
            continue;
        }
        if (!(state & BR_SSL_RECVREC)) return failed();
        // Many servers just close the connection after the page: the end.
        long r = pull(0);
        if (r <= 0) return r;
    }
}

// Why the last call returned TLS_ERR_FAILED: a BearSSL error (BR_ERR_*).
// 256 + n is the alert n sent by the server (296: no common cipher, 326: it
// wants a newer TLS than 1.2).
int tlsError(void) {
    return lastError;
}

// 1 if the CPU has no random number generator: the encryption keys of the
// last connection could be guessed.
int tlsWeakRandom(void) {
    return weakRandom;
}
