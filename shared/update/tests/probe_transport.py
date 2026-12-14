"""Exercise the actual libcurl transport via disposable, loopback-only proxies."""
import concurrent.futures
import os
import socket
import subprocess
import sys
from pathlib import Path


def run_probe(mode, cancel=0):
    with socket.socket() as listener:
        listener.bind(("127.0.0.1", 0))
        listener.listen()
        listener.settimeout(4.0)

        def proxy():
            connection, _ = listener.accept()
            with connection:
                connection.settimeout(4.0)
                data = b""
                while b"\r\n\r\n" not in data:
                    chunk = connection.recv(4096)
                    if not chunk:
                        raise ConnectionError("Proxy request closed before its headers arrived")
                    data += chunk
                assert data.startswith(b"CONNECT raw.githubusercontent.com:443 HTTP/")
                if mode == "http-error":
                    connection.sendall(b"HTTP/1.1 503 Service Unavailable\r\nContent-Length: 0\r\n\r\n")
                if mode == "blackhole":
                    while connection.recv(4096):
                        pass

        env = dict(os.environ, HTTPS_PROXY=f"http://127.0.0.1:{listener.getsockname()[1]}")
        for key in ("https_proxy", "all_proxy", "ALL_PROXY", "no_proxy", "NO_PROXY"):
            env.pop(key, None)
        with concurrent.futures.ThreadPoolExecutor(max_workers=1) as pool:
            proxy_flow = pool.submit(proxy)
            result = subprocess.check_output((executable, str(cancel)), env=env, text=True, timeout=7)
            proxy_flow.result(timeout=5)
    return (int(value) for value in result.split())


executable = str(Path(sys.argv[1]).resolve())
state, duration = run_probe("http-error")
assert state == 5 and duration < 1000, (state, duration)
print(f"PASS HTTP tunnel error -> Connection error ({duration} ms)")
state, duration = run_probe("blackhole")
assert state == 5 and 2300 <= duration < 4000, (state, duration)
print(f"PASS stalled connection -> timeout ({duration} ms)")
state, duration = run_probe("blackhole", cancel=150)
assert state == 5 and 100 <= duration < 500, (state, duration)
print(f"PASS cancels actual stalled request ({duration} ms)")
state, duration = map(int, subprocess.check_output(
    (executable, "0", "http://raw.githubusercontent.com/gett1/manifest.json"), text=True).split())
assert state == 5 and duration < 100
print("PASS plaintext URL refused before I/O")
