#!/bin/sh
# usage: tests/run.sh <z3check> [z3run]   the second one also tests the mounted file (Linux, needs fuse3)
set -e
d=$(dirname "$0")
for n in small small4 small5; do # first, second and third block format
    t=$(mktemp -d)
    "$1" "$d/$n.z3" "$t/ref.gguf" | tee "$t/out"
    grep -q "fingerprint $(cat "$d/$n.fingerprint")" "$t/out"
    head -c 50000 "$d/$n.z3" > "$t/cut.z3"
    if "$1" "$t/cut.z3" 2>/dev/null; then echo "a cut file was accepted"; exit 1; fi
    if [ -n "$2" ]; then
        mkdir "$t/m"; "$2" "$d/$n.z3" --mount "$t/m" & p=$!
        i=0; while [ ! -f "$t/m/ple.gguf" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i+1)); done
        r=0; cmp "$t/m/ple.gguf" "$t/ref.gguf" || r=1
        if (: >> "$t/m/ple.gguf") 2>/dev/null; then echo "the mounted file is writable"; r=1; fi
        kill -TERM $p; wait $p || true; [ $r = 0 ]
        [ -z "$(ls -A "$t/m")" ] # unmounted
    fi
    rm -rf "$t"
done
echo "all tests passed"
