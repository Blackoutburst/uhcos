// TLS connections that check who the server is. See ports/tls/README.md.
//
// Same shape as netConnect / netSend / netRecv / netClose, and same errors
// (UNHOLY_ERR_NET_*), plus the ones below. A server that cannot be verified is
// refused before anything is sent to it: there is no way to turn that off.

#ifndef UNHOLY_TLS_H
#define UNHOLY_TLS_H

#ifdef __cplusplus
extern "C" {
#endif

#define TLS_ERR_FAILED    -60   // anything else in the protocol: see tlsDetail
#define TLS_ERR_RANDOM    -61   // no good random numbers on this computer
#define TLS_ERR_CLOCK     -62   // no date, or an impossible one
#define TLS_ERR_UNTRUSTED -63   // certificate not signed by an authority of anchors.h
#define TLS_ERR_NAME      -64   // certificate of another host
#define TLS_ERR_DATE      -65   // certificate expired, or not valid yet

#define TLS_MAX 4               // connections open at once

// Connect to address:port (address: from netResolve) and check that it is
// `host`. Returns a connection (> 0) or an error.
long tlsConnect(unsigned int address, unsigned int port, const char* host);

// All of it: returns size, or an error.
long tlsSend(long connection, const void* data, unsigned long size);

// Bytes read; 0 = the server said it is done; UNHOLY_ERR_NET_TIMEOUT =
// nothing within timeoutMs (0 = don't wait). UNHOLY_ERR_NET_RESET = cut
// without a goodbye: what was read may not be all of it.
long tlsRecv(long connection, void* out, unsigned long max, unsigned long timeoutMs);

void tlsClose(long connection);

// A sentence for the user, for any error of these functions or of netResolve.
const char* tlsErrorText(long error);

// 32 random bytes from the CPU, for keys that must never repeat. 0 = it has none.
int tlsRandom(unsigned char out[32]);

// BearSSL's number for the last TLS error (BR_ERR_*; 256 + n: the server sent
// alert n). For bug reports.
int tlsDetail(void);

#ifdef __cplusplus
}
#endif

#endif
