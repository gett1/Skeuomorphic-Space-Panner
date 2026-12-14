"""Close the actual Linux editor process while its HTTPS transfer is stalled."""
import os
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

with tempfile.TemporaryDirectory() as home, socket.socket() as listener:
    listener.bind(("127.0.0.1", 0))
    listener.listen()
    listener.settimeout(3)
    env = dict(os.environ, HOME=home, HTTPS_PROXY=f"http://127.0.0.1:{listener.getsockname()[1]}")
    for key in ("https_proxy", "all_proxy", "ALL_PROXY", "no_proxy", "NO_PROXY"):
        env.pop(key, None)
    with subprocess.Popen((str(Path(sys.argv[1]).resolve()), "--shutdown"),
                          env=env, stdin=subprocess.PIPE, stderr=subprocess.PIPE) as child:
        try:
            connection, _ = listener.accept()
            with connection:
                connection.settimeout(2)
                data = b""
                while b"\r\n\r\n" not in data:
                    chunk = connection.recv(4096)
                    if not chunk:
                        raise ConnectionError("Proxy request closed before its headers arrived")
                    data += chunk
                assert data.startswith(b"CONNECT raw.githubusercontent.com:443 HTTP/")
                start = time.monotonic()
                _, stderr = child.communicate(input=b"\n", timeout=1)
                elapsed = time.monotonic() - start
                assert child.returncode == 0 and elapsed < 0.6, (child.returncode, elapsed, stderr)
                print(f"PASS actual Linux editor process exited during a stalled HTTPS request ({elapsed*1000:.0f} ms)")
        finally:
            if child.poll() is None:
                child.kill()
                child.wait()
