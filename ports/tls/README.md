# TLS for programs

`tls.h` opens TLS 1.2 connections that check who the server is, with BearSSL.
Smallest example: `programs/tlsget`. To use it, give the program this `flags` file:

```
-Iports/tls ports/tls/tls.c -Iports/bearssl/src/inc ports/bearssl/obj/*.o
```

```c
netResolve("blackoutburst.com", &address);
long tls = tlsConnect(address, 443, "blackoutburst.com");
if (tls < 0) print(tlsErrorText(tls));      // refused: nothing was sent
```

`tlsConnect` fails unless all of this holds. Nothing turns a check off, and there
is no fallback:

| Check | Error |
|---|---|
| the CPU has random numbers (RDRAND) | `TLS_ERR_RANDOM` |
| the CMOS clock has a date, not before December 2026 | `TLS_ERR_CLOCK` |
| the certificates lead to an authority of `anchors.h` | `TLS_ERR_UNTRUSTED` |
| the server's certificate is for the host asked for | `TLS_ERR_NAME` |
| each certificate the server sends is valid today | `TLS_ERR_DATE` |

A self-signed certificate and one of an unknown authority are the same error. A
certificate with several problems gives one of them. Revoked certificates are not
detected.

## Trusted authorities

Only the roots of Let's Encrypt (ISRG), which signs blackoutburst.com:

| Root | Key | Until | SHA-256 of the certificate |
|---|---|---|---|
| ISRG Root X1 | RSA 4096 | 2035-06-04 | `96BCEC06264976F37460779ACF28C5A7CFE8A3C0AAE11A8FFCEE05C0BDDF08C6` |
| ISRG Root X2 | ECDSA P-384 | 2040-09-17 | `69729B8E15A86EFC177A57AFB7171DFC64ADD28C2FCA8CF1507E34453CCB1470` |
| ISRG Root YR | RSA 4096 | 2045-09-02 | `E57B7E6F150C419102E8D5C055729FF967B9D1A829BF00CEC89CA604EBF4A86F` |
| ISRG Root YE | ECDSA P-384 | 2045-09-02 | `E14FFCAD5B0025731006CAA43A121A22D8E9700F4FB9CF852F02A708AA5D5666` |

In December 2026 the site's certificate comes from YR (through YR1). YE is what
an ECDSA certificate would come from, X1 and X2 are the older roots. BearSSL does
not look at the dates of the roots themselves: remove one once it has expired.

To add one: check its fingerprint against what the authority publishes, then put
this at the end of the certificates in `anchors.h` (8 at most):

```sh
openssl x509 -in root.pem -noout -subject -enddate -fingerprint -sha256
openssl x509 -in root.pem | sed 's/.*/"&\\n"/'
```

## The date

It comes from the CMOS clock (`date()`, kernel API v13), read as UTC, and from
nowhere else.

- No date (dead battery, impossible values), or one before December 2026:
  every connection is refused with `TLS_ERR_CLOCK`.
- Another wrong date: good certificates are refused with `TLS_ERR_DATE` once the
  error is larger than what is left of them. In return, a clock that is late
  accepts certificates that expired in the meantime.
- Local time instead of UTC (what Windows writes) is an error of a few hours.
  Let's Encrypt certificates are normally renewed weeks before they end, so that
  rarely shows. West of Greenwich the clock is late: a certificate made in the last
  hours is "not valid yet", and an expired one passes for some hours more.

## Random numbers

Only from RDRAND. Without it (Intel Atoms of the Eee PC, CPUs before about 2012)
every connection is refused before anything is sent, with "Refused: no safe
random numbers on this computer (no RDRAND)." The browser's `tls.c` uses timings
(RDTSC, uptime) there, which can be guessed: too weak for a login token.

## Where the certificate rules differ from a browser's

Read in BearSSL's `x509_minimal.t0`. None of the looser ones lets in a server that
has no certificate for the host from an authority of `anchors.h`.

Looser:

- What a certificate is for (extended key usage) is not looked at, unless marked
  critical: then it is refused.
- A CA certificate's name constraints are the same: ignored, or refused if critical.
- The common name counts when there are no alternative names.
- SHA-1 signatures are accepted. Let's Encrypt makes none.
- No revocation, no certificate transparency. An authority's own dates and path
  length are not checked.

Stricter:

- The server has to send its certificates in order, with none missing.
- RSA-PSS and Ed25519 signatures, and keys of RSA under 2048 bits, are refused.
- A certificate for an IP address does not count, only names.
- TLS 1.2 only.
