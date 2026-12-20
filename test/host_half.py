"""Stress the single-threaded host VM at half duty. Requires psutil.

This tests responsiveness under contention, not the clock speed of a 2DS.
Run after the host suite builds the test jars.
"""
import os
from pathlib import Path
import re
import subprocess
import time

import psutil


root = Path(__file__).resolve().parents[1] / 'vendor/nano-java'


def run(name):
    start = time.monotonic()
    proc = psutil.Popen(
        [root / ('build/host/nanojava.exe' if os.name == 'nt' else 'build/host/nanojava'),
         '--classlib', 'build/classlib.jar', '--heap', '1', '--runs', '3',
         '--run-ms', '2000', f'build/midlets/{name}.jar'],
        cwd=root, env=dict(os.environ, NANOJAVA_STATS='1'),
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    cpu = 0
    try:
        proc.cpu_affinity(proc.cpu_affinity()[:1])
        deadline = start
        while proc.poll() is None:
            if time.monotonic() - start > 10:
                raise TimeoutError(name)
            deadline += .010
            time.sleep(max(0, deadline - .005 - time.monotonic()))
            try:
                proc.suspend()
                usage = proc.cpu_times()
                cpu = usage.user + usage.system
                time.sleep(max(0, deadline - time.monotonic()))
                proc.resume()
            except psutil.NoSuchProcess:
                break
            except psutil.AccessDenied:
                # Windows denies suspension once process teardown starts.
                proc.wait(timeout=1)
                break
        out, err = proc.communicate(timeout=1)
        elapsed = time.monotonic() - start
        frames = re.search(r'(\d+) frames in', err)
        assert proc.returncode == 0 and frames and int(frames[1]) > 0, (out, err)
        assert 0 < cpu / elapsed <= .55, (cpu, elapsed)
        print(f'{name}: {frames[1]} host frames, {elapsed:.2f}s, {cpu/elapsed:.1%} of one CPU')
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.wait()


for workload in ('logic', 'scroll', 'Prism'):
    run(workload)
