#!/usr/bin/env python3
"""Loopback-only fixtures: page on 127.0.0.1 and sample ads on 127.0.0.2."""

from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from threading import Thread
from urllib.parse import urlsplit

PORT = 8765
PAGE = """<!doctype html>
<html lang="en">
<meta charset="utf-8">
<title>AdBlock demo</title>
<link rel="icon" href="data:,">
<style>
  body { font: 17px system-ui; background: #f3f5f8; color: #18263e; margin: 0; }
  main { max-width: 700px; margin: 8vh auto; padding: 24px; }
  h1 { font-size: 2.8rem; margin-bottom: 12px; }
  p { line-height: 1.55; }
  dl { display: grid; grid-template-columns: 1fr auto; gap: 15px 32px;
       background: white; padding: 24px; border: 1px solid #d8dfe8; border-radius: 12px; }
  dd { margin: 0; font-weight: 600; color: #06584b; }
  aside { display: none; padding: 20px; background: #fff0ca; border-radius: 12px; }
</style>
<main>
  <h1>AdBlock demo</h1>
  <p>Toggle AdBlock in the browser toolbar to reload this page. The sample ad and the
      allowlisted script are both served from <code>127.0.0.2</code>.</p>
  <dl>
    <dt>First-party script</dt><dd id="content">Waiting</dd>
    <dt>Sample ad script</dt><dd id="ad">Waiting</dd>
    <dt>Allowlisted script</dt><dd id="essential">Waiting</dd>
  </dl>
  <aside id="banner">Sample ad · Visible when AdBlock is off</aside>
</main>
<script src="/content.js"></script>
<script type="module">
  // Insert the ad at runtime so the HTML preload scanner cannot request it
  // separately from the script element after the first request is blocked.
  function loadScript(url) {
    return new Promise(resolve => {
      const script = document.createElement("script");
      script.onload = resolve;
      script.onerror = resolve;
      script.src = url;
      document.head.append(script);
    });
  }
  await loadScript("http://127.0.0.2:8765/banner.js");
  await loadScript("http://127.0.0.2:8765/essential.js");
  const result = {content: Boolean(window.contentLoaded), ad: Boolean(window.adLoaded),
                  essential: Boolean(window.essentialLoaded)};
  for (const [id, loaded] of Object.entries(result)) {
    const missing = id === "ad" ? "Blocked / unavailable" : "Unavailable";
    document.getElementById(id).textContent = loaded ? "Loaded" : missing;
  }
  document.getElementById("banner").style.display = result.ad ? "block" : "none";
  const phase = new URLSearchParams(location.search).get("phase");
  if (["on", "off", "on-again"].includes(phase)) {
    document.title = "SB:" + phase + ":" + Object.entries(result)
      .map(([id, loaded]) => id + "=" + Number(loaded)).join(",");
  }
</script>
</html>
"""


class FixtureHandler(BaseHTTPRequestHandler):
    def do_GET(self):
        host = self.server.server_address[0]
        path = urlsplit(self.path).path
        if host == "127.0.0.1" and path == "/":
            self.respond("text/html; charset=utf-8", PAGE)
            return
        scripts = {
            ("127.0.0.1", "/content.js"): "window.contentLoaded = true;",
            ("127.0.0.2", "/banner.js"): "window.adLoaded = true;",
            ("127.0.0.2", "/essential.js"): "window.essentialLoaded = true;",
        }
        script = scripts.get((host, path))
        if script is None:
            self.respond("text/plain", "Not found", 404)
        else:
            self.respond("text/javascript; charset=utf-8", script)

    def respond(self, content_type, body, status=200):
        data = body.encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)


@contextmanager
def start_fixtures():
    with ThreadingHTTPServer(("127.0.0.1", PORT), FixtureHandler) as page:
        with ThreadingHTTPServer(("127.0.0.2", PORT), FixtureHandler) as resources:
            servers = (page, resources)
            workers = [Thread(target=server.serve_forever, daemon=True) for server in servers]
            for worker in workers:
                worker.start()
            try:
                yield
            finally:
                for server in servers:
                    server.shutdown()
                for worker in workers:
                    worker.join()


if __name__ == "__main__":
    from threading import Event

    try:
        with start_fixtures():
            print(f"Demo page at http://127.0.0.1:{PORT}/", flush=True)
            Event().wait()
    except KeyboardInterrupt:
        pass
