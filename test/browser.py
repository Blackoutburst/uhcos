#!/usr/bin/env python3
"""Boot to the desktop, start the browser, load a page from this machine."""
import http.server
import threading

import uhcos

COLOR = (0, 160, 90)
PAGE = b"""<html><head><title>Headless test</title></head>
<body style="background-color: #00a05a; color: #ffffff">
<h1>Hello from the host</h1>
<p>This page came over the e1000 network card, from a small HTTP server.</p>
</body></html>
"""

requests = []


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        requests.append((self.path, self.headers.get("User-Agent", "")))
        self.send_response(200 if self.path == "/test.html" else 404)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(PAGE)))
        self.end_headers()
        self.wfile.write(PAGE)

    def log_message(self, *args):
        pass


def test():
    # Only reachable from here. In QEMU's network the host is 10.0.2.2.
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()

    with uhcos.Machine("browser") as os:
        os.wait_desktop()
        os.screenshot("desktop")
        os.start("browser http://10.0.2.2:%d/test.html" % server.server_port)
        os.wait("request from the browser",
                lambda: any(path == "/test.html" and "UnholyBrowser" in agent for path, agent in requests))
        # The page's part of the window (120, 60, 960 x 640).
        os.wait_color("page", COLOR, box=(130, 100, 900, 560), share=0.8)
        os.screenshot("page")
    server.shutdown()


uhcos.main(test)
