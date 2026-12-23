// Wrong uses of ports/tls that must fail, for test/tls.py: returns the number
// of the first check that did not, 0 if all is well.
//
//   tlsapi <host> <port> <address>    a server that is accepted

#include <unholy.h>
#include <tls.h>

int main(int argc, char** argv) {
    static char big[40000];
    char longName[400];
    char c;
    unsigned int port = 0;
    unsigned int address = 0;
    if (argc < 4 || netResolve(argv[3], &address) < 0) return 1;
    for (const char* p = argv[2]; *p; p++) port = port * 10 + (*p - '0');
    for (int i = 0; i < 399; i++) longName[i] = 'a';
    longName[399] = 0;

    // No name to check, or one that cannot be checked.
    if (tlsConnect(address, port, 0) != TLS_ERR_NAME) return 2;
    if (tlsConnect(address, port, "") != TLS_ERR_NAME) return 3;
    if (tlsConnect(address, port, longName) >= 0) return 4;

    // Not a connection.
    if (tlsSend(0, "x", 1) != UNHOLY_ERR_NET_BAD_SOCKET) return 5;
    if (tlsRecv(-1, &c, 1, 0) != UNHOLY_ERR_NET_BAD_SOCKET) return 6;
    if (tlsRecv(TLS_MAX + 1, &c, 1, 0) != UNHOLY_ERR_NET_BAD_SOCKET) return 7;
    tlsClose(1);

    // As many as there may be, at once; then what is not there yet.
    for (int i = 1; i <= TLS_MAX; i++) if (tlsConnect(address, port, argv[1]) != i) return 8;
    if (tlsConnect(address, port, argv[1]) != UNHOLY_ERR_NET_FULL) return 9;
    if (tlsRecv(2, &c, 1, 100) != UNHOLY_ERR_NET_TIMEOUT) return 10;
    tlsClose(1);
    if (tlsSend(1, "x", 1) != UNHOLY_ERR_NET_BAD_SOCKET) return 11;
    if (tlsConnect(address, port, argv[1]) != 1) return 12;

    // More than a record both ways: the server sends it back.
    const char head[] = "POST /echo HTTP/1.0\r\nContent-Length: 40000\r\n\r\n";
    for (unsigned i = 0; i < sizeof(big); i++) big[i] = (char)(i * 7 + i / 251);
    if (tlsSend(3, head, sizeof(head) - 1) != sizeof(head) - 1) return 13;
    if (tlsSend(3, big, sizeof(big)) != sizeof(big)) return 14;
    for (unsigned i = 0; i < sizeof(big); ) {
        char back[1000];
        long n = tlsRecv(3, back, sizeof(back), 10000);
        if (n <= 0) return 15;
        for (long k = 0; k < n; k++, i++) if (i >= sizeof(big) || back[k] != big[i]) return 16;
    }
    if (tlsRecv(3, &c, 1, 10000) != 0) return 17;       // the server's goodbye
    return 0;
}
