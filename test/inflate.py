"""Compare the JAR/PNG decoder with zlib, including block boundaries."""
import os
from pathlib import Path
import random
import struct
import subprocess
import tempfile
import zlib

root = Path(__file__).resolve().parents[1]
driver = r'''
#include <stdio.h>
#include <string.h>
#include "inflate.h"
int main(void) {
    static unsigned char src[131072], expected[131072], out[131072];
    uint32_t size[2];
    int test = 0;
    while (fread(size, sizeof size, 1, stdin)) {
        uint32_t n = size[0], len = size[1];
        if (n > sizeof src || len > sizeof out ||
            fread(src, 1, n, stdin) != n || fread(expected, 1, len, stdin) != len)
            return 2;
        ++test;
        if (nj_inflate(out, len, src, n) != (int32_t)len ||
            memcmp(expected, out, len) ||
            (len && nj_inflate(out, len-1, src, n) >= 0) ||
            nj_inflate(out, len, src, n-1) >= 0) {
            fprintf(stderr, "Mismatch at stream %d\n", test);
            return 1;
        }
    }
    printf("PASS: %d DEFLATE streams\n", test);
    return test == 0;
}
'''

rng = random.Random(18)
with tempfile.TemporaryDirectory() as work:
    exe = Path(work) / 'inflate.exe'
    util = root / 'vendor/nano-java/src/util'
    subprocess.run([os.environ.get('CC', 'cc'), '-O2', '-I', str(util),
                    str(util / 'inflate.c'), '-x', 'c', '-', '-o', str(exe)],
                   input=driver, text=True, check=True)
    with subprocess.Popen([exe], stdin=subprocess.PIPE) as proc:
        for i in range(500):
            size = rng.randrange(32768) if i >= 32 else i
            data = rng.randbytes(size)
            if i % 3:
                data = bytes(x & (15 if i % 3 == 1 else 1) for x in data)
            for strategy in (zlib.Z_DEFAULT_STRATEGY, zlib.Z_FIXED):
                c = zlib.compressobj(6, wbits=-15, strategy=strategy)
                stream = c.compress(data[:size//2])
                if i % 2:
                    stream += c.flush(zlib.Z_SYNC_FLUSH)
                stream += c.compress(data[size//2:]) + c.flush()
                proc.stdin.write(struct.pack('<II', len(stream), size) + stream + data)
    assert proc.returncode == 0
