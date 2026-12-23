#!/usr/bin/env python3
"""ports/tls: which servers it accepts and which it refuses, and why.

The servers run here, with certificates made for this run in headless/tls/.
--offline leaves out https://blackoutburst.com. Needs the openssl command.
"""
import concurrent.futures
import datetime
import glob
import os as host
import shutil
import ssl
import subprocess
import sys
import threading
import http.server

import uhcos

DIR = host.path.join(uhcos.OUT, "tls")
NAME = "good.test"
RANDOM, CLOCK, UNTRUSTED, WRONG_NAME, DATE = 61, 62, 63, 64, 65     # ports/tls/tls.h


# ---- certificates --------------------------------------------------------------

def openssl(*arguments):
    done = subprocess.run(("openssl",) + arguments, cwd=DIR, stdin=subprocess.DEVNULL,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if done.returncode:
        raise uhcos.Failure("openssl %s: %s" % (arguments[0], done.stdout))


def key(name):
    openssl("genpkey", "-algorithm", "RSA", "-pkeyopt", "rsa_keygen_bits:2048", "-out", name + ".key")


def self_signed(name, common_name, authority):
    key(name)
    openssl("req", "-x509", "-new", "-key", name + ".key", "-out", name + ".crt", "-days", "30",
            "-subj", "/CN=" + common_name, "-addext", "subjectAltName=DNS:" + common_name,
            "-addext", "basicConstraints=critical,CA:" + ("TRUE" if authority else "FALSE"))


def signed(name, common_name, authority, first=-1, last=30):
    """A certificate valid from `first` to `last`, in days from now."""
    key(name)
    openssl("req", "-new", "-key", name + ".key", "-out", name + ".csr", "-subj", "/CN=" + common_name)
    with open(host.path.join(DIR, name + ".cnf"), "w") as f:
        f.write("[ca]\ndefault_ca=a\n[a]\ndatabase=%s.db\nnew_certs_dir=.\nrand_serial=yes\ndefault_md=sha256\n"
                "policy=p\nx509_extensions=e\n[p]\ncommonName=supplied\n"
                "[e]\nsubjectAltName=DNS:%s\nbasicConstraints=CA:FALSE\n" % (name, common_name))
    open(host.path.join(DIR, name + ".db"), "w").close()
    now = datetime.datetime.now(datetime.timezone.utc)
    dates = [(now + datetime.timedelta(days=d)).strftime("%Y%m%d%H%M%SZ") for d in (first, last)]
    openssl("ca", "-batch", "-notext", "-config", name + ".cnf", "-cert", authority + ".crt",
            "-keyfile", authority + ".key", "-in", name + ".csr", "-out", name + ".crt",
            "-startdate", dates[0], "-enddate", dates[1])


def certificates():
    shutil.rmtree(DIR, ignore_errors=True)
    host.makedirs(DIR)
    self_signed("trusted", "Authority of this test", True)
    self_signed("stranger", "Authority nobody knows", True)
    # The trusted one's name, but another key.
    self_signed("impostor", "Authority of this test", True)
    signed("good", NAME, "trusted")
    signed("wrongname", "other.test", "trusted")
    signed("expired", NAME, "trusted", -30, -1)
    signed("future", NAME, "trusted", 50, 70)
    signed("unknown", NAME, "stranger")
    signed("forged", NAME, "impostor")
    self_signed("selfsigned", NAME, False)
    with open(host.path.join(DIR, "trusted.crt")) as f, open(host.path.join(DIR, "anchor.h"), "w") as out:
        out.writelines('"%s\\n"\n' % line.strip() for line in f)


# ---- servers -------------------------------------------------------------------------

class Handler(http.server.BaseHTTPRequestHandler):
    timeout = 60

    def reply(self, body):
        self.server.requests.append(self.path)
        self.wfile.write(body)

    def do_GET(self):
        self.reply(b"HTTP/1.0 200 OK\r\n\r\nhello\n")

    def do_POST(self):
        self.reply(self.rfile.read(int(self.headers["Content-Length"])))

    def finish(self):
        super().finish()
        try:
            self.connection.unwrap()        # TLS's goodbye, which Python leaves out
        except (OSError, ValueError):
            pass

    def log_message(self, *args):
        pass


class Server(http.server.ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self, certificate):
        super().__init__(("127.0.0.1", 0), Handler)
        self.requests = []
        self.context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        path = host.path.join(DIR, certificate)
        self.context.load_cert_chain(path + ".crt", path + ".key")
        threading.Thread(target=self.serve_forever, daemon=True).start()

    def finish_request(self, request, address):     # in the connection's own thread
        request.settimeout(60)
        with self.context.wrap_socket(request, server_side=True) as connection:
            super().finish_request(connection, address)

    def handle_error(self, request, address):
        pass        # refused by the client: what we are here for


# ---- test --------------------------------------------------------------------------

class Run:
    """One machine, with its own servers."""

    def __init__(self, name, disk, **options):
        self.machine = uhcos.Machine(name, disk, **options)
        self.servers = {}

    def expect(self, what, command, code, certificate=None):
        """`command`, connecting to our server with `certificate`, exits with `code`."""
        before = 0
        server = None
        if certificate:
            if certificate not in self.servers:
                self.servers[certificate] = Server(certificate)
            server = self.servers[certificate]
            before = len(server.requests)
            command = "%s %s %d 10.0.2.2" % (command, NAME, server.server_port)
        found = self.machine.finish(self.machine.start(command), timeout=60)
        if found != code:
            raise uhcos.Failure("%s: exit code %d instead of %d" % (what, found, code))
        if server and (len(server.requests) > before) != (code == 0):
            raise uhcos.Failure("%s: requests that reached the server: %r" % (what, server.requests[before:]))
        uhcos.log("ok: %s: %s" % (what, "refused, %d" % code if code else "accepted"))


def certificate_checks(disk):
    run = Run("tls", disk)
    with run.machine as os:
        os.wait_desktop()
        if "--offline" not in sys.argv[1:]:
            run.expect("blackoutburst.com", "tlsget blackoutburst.com", 0)
        run.expect("good certificate", "tlstest", 0, "good")
        os.screenshot("accepted")
        run.expect("self-signed", "tlstest", UNTRUSTED, "selfsigned")
        run.expect("wrong host name", "tlstest", WRONG_NAME, "wrongname")
        run.expect("expired", "tlstest", DATE, "expired")
        run.expect("not valid yet", "tlstest", DATE, "future")
        run.expect("unknown authority", "tlstest", UNTRUSTED, "unknown")
        run.expect("forged authority", "tlstest", UNTRUSTED, "forged")
        run.expect("good for the test only, real program", "tlsget", UNTRUSTED, "good")
        os.screenshot("certificates")


def other_checks(disk):
    run = Run("tls-other", disk)
    with run.machine as os:
        os.wait_desktop()
        run.expect("wrong uses, 4 at once, 40000 bytes", "tlsapi", 0, "good")
        os.finish(os.start("badclock"))
        run.expect("clock without a valid date", "tlstest", CLOCK, "good")
        os.screenshot("badclock")


def no_rdrand(disk):
    run = Run("tls-weak", disk, rdrand=False)
    with run.machine as os:
        os.wait_desktop()
        run.expect("CPU without RDRAND", "tlstest", RANDOM, "good")
        os.screenshot("refused")


def clock_reset(disk):
    run = Run("tls-reset", disk, date="2009-01-01T00:00:00")
    with run.machine as os:
        os.wait_desktop()
        run.expect("clock back at 2009", "tlstest", CLOCK, "good")
        os.screenshot("refused")


def clock_ahead(disk):
    # The clock decides: nothing else knows the date.
    date = datetime.datetime.now(datetime.timezone.utc) + datetime.timedelta(days=60)
    run = Run("tls-ahead", disk, date=date.strftime("%Y-%m-%dT%H:%M:%S"))
    with run.machine as os:
        os.wait_desktop()
        run.expect("clock 60 days ahead, good certificate", "tlstest", DATE, "good")
        run.expect("clock 60 days ahead, the one not valid yet", "tlstest", 0, "future")


def flags(program):
    """The flags of programs/<program>, to build it so that it also trusts this
    run's authority: else every local server would be refused for that alone."""
    with open(host.path.join(uhcos.ROOT, "programs", program, "flags")) as f:
        found = [path for word in f.read().split()
                 for path in (sorted(glob.glob(host.path.join(uhcos.ROOT, word))) if "*" in word else [word])]
    return found + ['-DTLS_TEST_ANCHOR="%s"' % host.path.join(DIR, "anchor.h")]


def test():
    if not shutil.which("openssl"):
        raise uhcos.BuildFailure("missing: openssl")
    certificates()

    disk = host.path.join(DIR, "tls.img")
    shutil.copyfile(uhcos.DISK, disk)
    uhcos.add_program(disk, "tlstest", ["programs/tlsget/main.uhc"] + flags("tlsget"))
    uhcos.add_program(disk, "tlsapi", ["test/guest/tlsapi.c"] + flags("tlsget"))
    uhcos.add_program(disk, "badclock", ["test/guest/badclock.c"])

    # Each on its own machine, at the same time.
    checks = (certificate_checks, other_checks, no_rdrand, clock_reset, clock_ahead)
    with concurrent.futures.ThreadPoolExecutor(max(1, min(len(checks), (host.cpu_count() or 2) // 2))) as pool:
        for done in [pool.submit(check, disk) for check in checks]:
            done.result()


if __name__ == "__main__":
    uhcos.main(test)
