// TLS 1.2 for programs, with BearSSL (ports/bearssl) over a kernel socket.
// Unlike programs/browser/tls.c, the server has to prove who it is.

#include <unholy.h>
#include <string.h>
#include <bearssl.h>
#include "tls.h"
#include "anchors.h"

#define TLS_TIMEOUT_MS  20000
#define MAX_ANCHORS     8
#define MAX_NAME        256

// 2026-12-01. A clock before this code was written is wrong: most likely it
// lost its battery and started again.
#define OLDEST_DATE     1796083200l

typedef struct {
    br_ssl_client_context client;
    br_x509_minimal_context x509;
    unsigned char records[BR_SSL_BUFSIZE_BIDI];
    long sock;
} Tls;

static Tls* connections[TLS_MAX];
static int detail;

// ---- trusted authorities ------------------------------------------------------

static br_x509_trust_anchor anchors[MAX_ANCHORS];
static unsigned char names[MAX_ANCHORS][MAX_NAME];
static unsigned char keys[MAX_ANCHORS][BR_X509_BUFSIZE_KEY];
static unsigned anchorCount;
static br_x509_decoder_context decoder;
static int anchorsBad;

static void addName(void* ctx, const void* data, size_t len) {
    br_x500_name* name = &anchors[anchorCount].dn;
    (void)ctx;
    if (len > MAX_NAME - name->len) {
        anchorsBad = 1;
        return;
    }
    memcpy(name->data + name->len, data, len);
    name->len += len;
}

static void addCertificate(void* ctx, const void* data, size_t len) {
    (void)ctx;
    br_x509_decoder_push(&decoder, data, len);
}

static void startAnchor(void) {
    if (anchorCount == MAX_ANCHORS) {
        anchorsBad = 1;
        return;
    }
    anchors[anchorCount].dn.data = names[anchorCount];
    anchors[anchorCount].dn.len = 0;
    br_x509_decoder_init(&decoder, addName, 0);
}

// The certificate is complete: keep its key, which is still in the decoder.
static void endAnchor(void) {
    br_x509_trust_anchor* a = &anchors[anchorCount];
    unsigned char* key = keys[anchorCount];
    const br_x509_pkey* pkey = br_x509_decoder_get_pkey(&decoder);
    if (!pkey || !br_x509_decoder_isCA(&decoder)) {
        anchorsBad = 1;
        return;
    }
    a->flags = BR_X509_TA_CA;
    a->pkey = *pkey;
    if (pkey->key_type == BR_KEYTYPE_RSA) {
        size_t n = pkey->key.rsa.nlen;
        size_t e = pkey->key.rsa.elen;
        if (n > BR_X509_BUFSIZE_KEY || e > BR_X509_BUFSIZE_KEY - n) {
            anchorsBad = 1;
            return;
        }
        memcpy(key, pkey->key.rsa.n, n);
        memcpy(key + n, pkey->key.rsa.e, e);
        a->pkey.key.rsa.n = key;
        a->pkey.key.rsa.e = key + n;
    } else {
        size_t q = pkey->key.ec.qlen;
        if (q > BR_X509_BUFSIZE_KEY) {
            anchorsBad = 1;
            return;
        }
        memcpy(key, pkey->key.ec.q, q);
        a->pkey.key.ec.q = key;
    }
    anchorCount++;
}

// Read anchors.h, the first time. Returns 0 if any of it is wrong.
static int loadAnchors(void) {
    static br_pem_decoder_context pem;
    static int done;
    const char* text = ANCHORS;
    size_t left = sizeof(ANCHORS) - 1;
    int inside = 0;
    if (done) return !anchorsBad;
    done = 1;
    br_pem_decoder_init(&pem);
    while (left && !anchorsBad) {
        size_t used = br_pem_decoder_push(&pem, text, left);
        text += used;
        left -= used;
        switch (br_pem_decoder_event(&pem)) {
            case BR_PEM_BEGIN_OBJ:
                startAnchor();
                br_pem_decoder_setdest(&pem, addCertificate, 0);
                inside = 1;
                break;
            case BR_PEM_END_OBJ:
                endAnchor();
                inside = 0;
                break;
            case BR_PEM_ERROR:
                anchorsBad = 1;
                break;
        }
    }
    if (inside || anchorCount == 0) anchorsBad = 1;
    return !anchorsBad;
}

// ---- random numbers -------------------------------------------------------------

static int hasRdrand(void) {
    unsigned int a = 1, b = 0, c = 0, d = 0;
    __asm__ volatile ("cpuid" : "+a"(a), "=b"(b), "+c"(c), "=d"(d));
    return (c >> 30) & 1;
}

// 32 bytes for BearSSL's generator, from the CPU's own (RDRAND) and nowhere
// else. Returns 0 if it has none or it does not work (some answer the same
// number forever).
static int seed(unsigned char* out) {
    unsigned long last = 0;
    if (!hasRdrand()) return 0;
    for (int i = 0; i < 4; i++) {
        unsigned long v = 0;
        unsigned char ok = 0;
        for (int tries = 0; tries < 100 && !ok; tries++) {
            __asm__ volatile ("rdrand %0; setc %1" : "=r"(v), "=qm"(ok) : : "cc");
        }
        if (!ok || v == 0 || v == ~0ul || v == last) return 0;
        last = v;
        memcpy(out + i * 8, &v, 8);
    }
    return 1;
}

// ---- records between the socket and BearSSL ---------------------------------------

// Why BearSSL stopped, as one of our errors. 0 = the server said goodbye.
static long failed(Tls* t) {
    int e = br_ssl_engine_last_error(&t->client.eng);
    detail = e;
    if (e == BR_ERR_OK) return 0;
    if (e == BR_ERR_NO_RANDOM) return TLS_ERR_RANDOM;
    if (e == BR_ERR_X509_TIME_UNKNOWN) return TLS_ERR_CLOCK;
    if (e == BR_ERR_X509_EXPIRED) return TLS_ERR_DATE;
    if (e == BR_ERR_X509_BAD_SERVER_NAME) return TLS_ERR_NAME;
    if (e > BR_ERR_X509_OK && e <= BR_ERR_X509_NOT_TRUSTED) return TLS_ERR_UNTRUSTED;
    return TLS_ERR_FAILED;
}

// Send the records BearSSL has ready. Returns 0 or a network error.
static long push(Tls* t) {
    size_t len = 0;
    while (br_ssl_engine_current_state(&t->client.eng) & BR_SSL_SENDREC) {
        unsigned char* buf = br_ssl_engine_sendrec_buf(&t->client.eng, &len);
        long r = netSend(t->sock, buf, len);
        if (r < 0) return r;
        br_ssl_engine_sendrec_ack(&t->client.eng, len);
    }
    return 0;
}

// Exchange records until BearSSL is ready for `want` (BR_SSL_SENDAPP or
// BR_SSL_RECVAPP). Returns 1, 0 if the server said goodbye, or an error.
static long until(Tls* t, unsigned want, unsigned long timeoutMs) {
    unsigned long start = uptime();
    while (1) {
        size_t len = 0;
        long r = push(t);
        if (r < 0) return r;
        unsigned state = br_ssl_engine_current_state(&t->client.eng);
        if (state & BR_SSL_CLOSED) return failed(t);
        if (state & want) return 1;
        if (!(state & BR_SSL_RECVREC)) return TLS_ERR_FAILED;
        unsigned long waited = uptime() - start;
        unsigned char* buf = br_ssl_engine_recvrec_buf(&t->client.eng, &len);
        r = netRecv(t->sock, buf, len, waited < timeoutMs ? timeoutMs - waited : 0);
        if (r == 0) return UNHOLY_ERR_NET_RESET;
        if (r < 0) return r;
        br_ssl_engine_recvrec_ack(&t->client.eng, r);
    }
}

static Tls* find(long connection) {
    if (connection < 1 || connection > TLS_MAX) return 0;
    return connections[connection - 1];
}

static void drop(Tls* t) {
    netClose(t->sock);
    memset(t, 0, sizeof(Tls));      // keys
    free(t);
}

// ---- for programs -------------------------------------------------------------------

// Only strong encryption, with keys that a stolen server key does not reveal.
static const uint16_t SUITES[] = {
    BR_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256,
    BR_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
    BR_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,
    BR_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256,
    BR_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384,
    BR_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384
};

long tlsConnect(unsigned int address, unsigned int port, const char* host) {
    unsigned char entropy[32];
    int slot = 0;
    detail = 0;

    // Everything we need to verify the server, before talking to it. BearSSL
    // checks no name at all if it gets an empty one.
    if (!host || !host[0]) return TLS_ERR_NAME;
    while (slot < TLS_MAX && connections[slot]) slot++;
    if (slot == TLS_MAX) return UNHOLY_ERR_NET_FULL;
    if (!loadAnchors()) return TLS_ERR_UNTRUSTED;
    long now = date();
    if (now < OLDEST_DATE) return TLS_ERR_CLOCK;
    if (!seed(entropy)) return TLS_ERR_RANDOM;

    long sock = netConnect(address, port);
    if (sock < 0) return sock;

    Tls* t = (Tls*)malloc(sizeof(Tls));
    br_ssl_engine_context* eng = &t->client.eng;
    t->sock = sock;
    br_ssl_client_init_full(&t->client, &t->x509, anchors, anchorCount);
    br_x509_minimal_set_time(&t->x509, 719528 + now / 86400, now % 86400);     // 719528: 1970-01-01
    br_x509_minimal_set_minrsa(&t->x509, 2048 / 8);
    br_ssl_engine_set_versions(eng, BR_TLS12, BR_TLS12);
    br_ssl_engine_set_suites(eng, SUITES, sizeof(SUITES) / sizeof(SUITES[0]));
    br_ssl_engine_add_flags(eng, BR_OPT_NO_RENEGOTIATION);
    br_ssl_engine_set_buffer(eng, t->records, sizeof(t->records), 1);
    br_ssl_engine_inject_entropy(eng, entropy, sizeof(entropy));
    memset(entropy, 0, sizeof(entropy));

    // The handshake. Ready to send means that the server was verified.
    long r = br_ssl_client_reset(&t->client, host, 0) ? until(t, BR_SSL_SENDAPP, TLS_TIMEOUT_MS) : failed(t);
    if (r != 1) {
        drop(t);
        return r ? r : UNHOLY_ERR_NET_RESET;
    }
    connections[slot] = t;
    return slot + 1;
}

long tlsSend(long connection, const void* data, unsigned long size) {
    Tls* t = find(connection);
    unsigned long done = 0;
    if (!t) return UNHOLY_ERR_NET_BAD_SOCKET;
    while (done < size) {
        size_t len = 0;
        long r = until(t, BR_SSL_SENDAPP, TLS_TIMEOUT_MS);
        if (r != 1) return r ? r : UNHOLY_ERR_NET_RESET;
        unsigned char* buf = br_ssl_engine_sendapp_buf(&t->client.eng, &len);
        if (len > size - done) len = size - done;
        memcpy(buf, (const unsigned char*)data + done, len);
        br_ssl_engine_sendapp_ack(&t->client.eng, len);
        done += len;
    }
    br_ssl_engine_flush(&t->client.eng, 0);
    long r = push(t);
    return r < 0 ? r : (long)size;
}

long tlsRecv(long connection, void* out, unsigned long max, unsigned long timeoutMs) {
    Tls* t = find(connection);
    size_t len = 0;
    if (!t) return UNHOLY_ERR_NET_BAD_SOCKET;
    if (max == 0) return 0;
    long r = until(t, BR_SSL_RECVAPP, timeoutMs);
    if (r != 1) return r;
    unsigned char* buf = br_ssl_engine_recvapp_buf(&t->client.eng, &len);
    if (len > max) len = max;
    memcpy(out, buf, len);
    br_ssl_engine_recvapp_ack(&t->client.eng, len);
    return (long)len;
}

void tlsClose(long connection) {
    Tls* t = find(connection);
    if (!t) return;
    connections[connection - 1] = 0;
    br_ssl_engine_close(&t->client.eng);
    push(t);        // our goodbye; the server's is not waited for
    drop(t);
}

const char* tlsErrorText(long error) {
    switch (error) {
        case TLS_ERR_FAILED:    return "The secure connection failed.";
        case TLS_ERR_RANDOM:    return "Refused: no safe random numbers on this computer (no RDRAND).";
        case TLS_ERR_CLOCK:     return "Refused: this computer's clock is not set (BIOS setup, UTC).";
        case TLS_ERR_UNTRUSTED: return "Refused: certificate not from an authority we trust.";
        case TLS_ERR_NAME:      return "Refused: the certificate is for another host.";
        case TLS_ERR_DATE:      return "Refused: certificate expired or not valid yet, or our clock is wrong.";
        case UNHOLY_ERR_NET_DOWN:    return "The network is not ready: no network card, or no address yet.";
        case UNHOLY_ERR_NET_TIMEOUT: return "No answer.";
        case UNHOLY_ERR_NET_RESET:   return "The connection was refused or dropped.";
        case UNHOLY_ERR_NET_NO_HOST: return "There is no such host.";
        case UNHOLY_ERR_NET_FULL:    return "Too many connections.";
    }
    return "Network error.";
}

int tlsRandom(unsigned char out[32]) {
    return seed(out);
}

int tlsDetail(void) {
    return detail;
}
