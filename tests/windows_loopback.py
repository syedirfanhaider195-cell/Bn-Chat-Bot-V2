"""Native Windows four-process loopback regression, with original application.
Run from repository root after build.bat. Logs are preserved in integration-evidence.
This is not a multi-machine LAN or source-termination test.
"""
import hashlib
import os
from pathlib import Path
import re
import subprocess
import time
import sys

exe = Path("peerconnect.exe").resolve()
out = Path("integration-evidence").resolve()
out.mkdir(exist_ok=True)
work = out / "work"
work.mkdir(exist_ok=True)
processes = {}
logs = {}
results = {}
filename = "bcb41-test-payload.bin"
payload = bytes(range(256)) * 256
digest = hashlib.sha256(payload).hexdigest()
(work / filename).write_bytes(payload)

def start(peer, drop=None):
    log = open(out / f"peer-{peer}.log", "wb")
    env = os.environ.copy()
    env.pop("PEERCONNECT_LOSS_PERCENT", None)
    env.pop("PEERCONNECT_DROP_SHARD", None)
    if drop is not None:
        env["PEERCONNECT_DROP_SHARD"] = str(drop)
    p = subprocess.Popen([str(exe), str(peer)], cwd=work, env=env,
                         stdin=subprocess.PIPE, stdout=log, stderr=subprocess.STDOUT)
    processes[peer] = p
    logs[peer] = log

def cmd(peer, *lines, pause=1):
    p = processes[peer]
    p.stdin.write(("\n".join(str(x) for x in lines) + "\n").encode())
    p.stdin.flush()
    time.sleep(pause)

def check(key, passed, detail):
    results[key] = ("PASS" if passed else "FAIL", detail)

def sha(path):
    try:
        return hashlib.sha256(path.read_bytes()).hexdigest()
    except OSError:
        return ""

transfer_ok = False
tamper_attempted = False
try:
    for peer in (1, 2, 3):
        start(peer, 0 if peer == 1 else None)
    time.sleep(2)
    for peer in (1, 2, 3):
        cmd(peer, 29)
    time.sleep(6)
    cmd(1, 30)
    start(4)
    time.sleep(2)
    cmd(4, 29, pause=6)
    for peer in range(1, 5):
        cmd(peer, 4)
    cmd(1, 31, 4, pause=7)
    for idx in range(1, 4):
        cmd(1, 8, f"BCB41-GROUP-{idx:02}", pause=2)
    cmd(1, 9, 2, "BCB41-PRIVATE-ONLY", pause=4)
    for peer in range(1, 5):
        cmd(peer, 10)
        cmd(peer, 13)
    cmd(1, 14, filename, pause=15)
    cmd(2, 27, filename, pause=5)
    cmd(2, 27, "bcb41-absent-file-does-not-exist.bin", pause=4)
    cmd(2, 16)
    cmd(1, 32)
    cmd(1, 33)
    cmd(1, 32, pause=4)
    cmd(2, 20, 1, pause=3)
    downloaded = work / "downloads_peer_2" / f"{digest[:12]}_{filename}"
    for _ in range(60):
        if sha(downloaded) == digest:
            transfer_ok = True
            break
        time.sleep(1)
    if transfer_ok:
        time.sleep(3)
        cmd(2, 21)
        cmd(2, 22, pause=3)
        downloaded.write_bytes(b"deliberate test corruption")
        tamper_attempted = True
        cmd(2, 22, pause=3)
except Exception as e:
    print(f"Execution error: {e!r}", flush=True)
    results["Execution"] = ("FAIL", repr(e))
finally:
    for p in processes.values():
        try:
            p.stdin.write(b"26\n")
            p.stdin.flush()
        except OSError:
            pass
    for peer, p in processes.items():
        try:
            p.wait(timeout=15)
        except subprocess.TimeoutExpired:
            p.kill()
            p.wait()
        logs[peer].close()

data = {peer: (out / f"peer-{peer}.log").read_text(encoding="utf-8", errors="replace")
        for peer in processes}
t1, t2, t3, t4 = (data.get(i, "") for i in range(1, 5))
check("FT-01", "[SEARCH STARTED]" in t1 and "[SEARCH STOPPED]" in t1
      and bool(re.search(r"^4\t[^\n]*5004\tDISCOVERED", t1, re.M))
      and "[CONNECTED] Handshake completed with Peer 4" in t1,
      "Peer 4 started after Peer 1 stopped search; verify discovery and handshake.")
def history(text):
    return text.split("========== CHAT HISTORY ==========")[-1].split("============================================")[0]
group = [f"Peer 1: BCB41-GROUP-{i:02}" for i in range(1, 4)]
def ordered(text):
    h = history(text)
    positions = [h.find(msg) for msg in group]
    return all(p >= 0 for p in positions) and positions == sorted(set(positions))
check("FT-02", all(ordered(t) for t in (t2,t3,t4))
      and "Peer 1 (private): BCB41-PRIVATE-ONLY" in history(t2)
      and all("BCB41-PRIVATE-ONLY" not in t for t in (t3,t4)),
      "Group history on three receivers, private message only on target.")
check("FT-03-recoverable", all(ordered(t) and t.count("[FEC RECOVERY] Chat sequence") >= 3
      for t in (t2,t3,t4)) and "Always dropping shard 0" in t1,
      "Ordered group messages reconstructed with one deterministic shard loss; permanent loss not tested.")
check("FT-04", f"[SHARED] {filename}" in t1 and filename in t2 and transfer_ok
      and "[VERIFIED] Download complete:" in t2,
      "Publish, select catalog file and reconstruct matching original SHA-256.")
known = re.search(r"Searching for: "+re.escape(filename)+r"\s+\[HASH TABLE\] Local matches: ([1-9]\d*)",t2)
absent = re.search(r"Searching for: bcb41-absent-file-does-not-exist\.bin\s+\[HASH TABLE\] Local matches: 0",t2)
check("FT-05", bool(known or "[HASH TABLE] File found: "+filename in t2) and bool(absent)
      and "File found: bcb41-absent-file-does-not-exist.bin" not in t2,
      "DHT positive and absent-name queries.")
check("FT-06-replication-only", bool(re.search(re.escape(filename)+r": 4/4 chunks with >=2 active copies",t1))
      and "[SELECTED] Option 33:" in t1, "Replication status and repair command; source departure not tested.")
check("FT-07", transfer_ok and tamper_attempted and "SHA-256 VERIFIED" in t2
      and "HASH MISMATCH" in t2, "Original hash verification followed by deliberate corruption.")
summary = "\n".join(f"{key}: {status} — {detail}" for key,(status,detail) in results.items())
summary = "Windows same-host four-process loopback; NOT a physical multi-PC LAN test.\n" + summary
(out / "summary.txt").write_text(summary + "\n",encoding="utf-8")
print(summary)
sys.exit(0 if all(status == "PASS" for status,_ in results.values()) else 1)
