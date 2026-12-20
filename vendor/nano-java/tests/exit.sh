#!/bin/sh
# Run after tests/run.sh. Exercise a MIDlet's own exit key and the scheduler's
# forced exit path in a single process with audio playing across the cutoff.
set -eu
cd "$(dirname "$0")/.."
out=build/tests
# v1.6 still ran TestBasics' first timeslice after a poll requested shutdown.
timeout 5 build/host/nanojava --classlib build/classlib.jar --run-ms 0 \
    -cp "$out/classes" -main TestBasics > "$out/after-exit.log"
test ! -s "$out/after-exit.log"
run() {
    timeout 20 build/host/nanojava --classlib build/classlib.jar --runs 12 \
        --heap 1 --run-ms 250 --audio-out "$out/exit.wav" "$@"
}
run --keys 100:-7,150:-7:up build/midlets/exit.jar > "$out/softkey.log"
test "$(grep -c '^right soft key$' "$out/softkey.log")" = 12
run build/midlets/exit.jar
run build/midlets/Prism.jar
echo "PASS: 12 soft-key exits, 12 timed exits with audio, 12 timed 3D exits"
