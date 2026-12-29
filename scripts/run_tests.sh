#!/usr/bin/env bash
# Correctness and edge case tests for the Parallel Processing Engine.
#
# Usage: bash scripts/run_tests.sh      (or: make test)
#
# What is checked:
#   1. known answers on tests/data_small (numbers checked with wc and grep)
#   2. parallel result == sequential result for many process counts and options
#   3. edge cases (empty folder, one file, more workers than files, long line, ...)
#   4. bad arguments give exit code 1 with a message
#   5. a crashed worker is reported, unreadable files are counted, Ctrl+C is handled
#   6. no leftover shared memory, no zombie or stray processes
#   7. the sanitizer build runs clean
# Exit code is 0 only if every test passed.

cd "$(dirname "$0")/.." || exit 1
export LC_ALL=C

PPE=./ppe
if [ ! -x "$PPE" ]; then
    echo "ppe is not built yet. Run 'make' first."
    exit 1
fi

TMP=$(mktemp -d)
chmod 755 "$TMP"
trap 'rm -rf "$TMP"' EXIT

PASS=0
FAIL=0
SKIP=0
ok()   { echo "PASS  $1"; PASS=$((PASS + 1)); }
bad()  { echo "FAIL  $1${2:+  ($2)}"; FAIL=$((FAIL + 1)); }
skip() { echo "SKIP  $1${2:+  ($2)}"; SKIP=$((SKIP + 1)); }

# Run a command, keep stdout in $OUT, stderr in $ERR, exit code in $RC.
run() {
    OUT=$("$@" 2>"$TMP/stderr")
    RC=$?
    ERR=$(cat "$TMP/stderr")
}
# Read "Label: value" from $OUT.
field() { printf '%s\n' "$OUT" | awk -F': *' -v k="$1" '$1 == k { print $2; exit }'; }
# check "name" expected actual
check() { if [ "$2" = "$3" ]; then ok "$1"; else bad "$1" "expected '$2', got '$3'"; fi; }

# expected numbers for tests/data_small
set -a
# shellcheck disable=SC1090
. <(grep -E '^[a-z_]+=' tests/data_small/expected.cfg)
set +a
SMALL=tests/data_small

echo "== 1. Known answers on tests/data_small =="
for mode in "--mode sequential" "--ipc pipe --procs 1" "--ipc pipe --procs 3" "--ipc shm --procs 2" "--ipc shm --procs 8"; do
    # shellcheck disable=SC2086
    run $PPE --task wordcount --dir $SMALL $mode
    got="$(field 'Files processed'),$(field Lines),$(field Words),$(field Characters)"
    check "wordcount ($mode)" "$files,$lines,$words,$chars" "$got"

    # shellcheck disable=SC2086
    run $PPE --task search --dir $SMALL --keyword "$keyword" $mode
    got="$(field 'Matching lines'),$(field 'Total matches')"
    check "search ($mode)" "$matching_lines,$total_matches" "$got"

    # shellcheck disable=SC2086
    run $PPE --task search --dir $SMALL --keyword "$keyword" --ignore-case $mode
    got="$(field 'Matching lines'),$(field 'Total matches')"
    check "search --ignore-case ($mode)" "$ic_matching_lines,$ic_total_matches" "$got"
done

echo "== 2. Parallel equals sequential =="
bash scripts/generate_dataset.sh "$TMP/gen" 60 20 11 >/dev/null
mismatch=0
runs=0
for task in "wordcount" "search --keyword error" "search --keyword Error --ignore-case"; do
    for p in 1 2 4 8; do
        for ipc in pipe shm; do
            for part in count size; do
                # shellcheck disable=SC2086
                run $PPE --task $task --dir "$TMP/gen" --procs $p --ipc $ipc --partition $part --verify
                runs=$((runs + 1))
                if [ $RC -ne 0 ] || ! printf '%s' "$OUT" | grep -q "Verification:    PASS"; then
                    mismatch=$((mismatch + 1))
                    echo "      mismatch: task='$task' procs=$p ipc=$ipc partition=$part rc=$RC"
                fi
            done
        done
    done
done
check "all $runs parallel runs match sequential" 0 "$mismatch"

echo "== 3. Edge cases =="
mkdir "$TMP/empty"
run $PPE --task wordcount --dir "$TMP/empty" --procs 4
check "empty folder: exit code 0" 0 "$RC"
check "empty folder: no files processed" 0 "$(field 'Files processed')"

mkdir "$TMP/one" && cp $SMALL/a.txt "$TMP/one/"
run $PPE --task wordcount --dir "$TMP/one" --procs 4 --verify
check "one file, 4 workers requested" "0:PASS" "$RC:$(printf '%s' "$OUT" | grep -c 'Verification:    PASS' | sed 's/1/PASS/')"

run $PPE --task wordcount --dir $SMALL --procs 8 --ipc shm --verify
check "more workers than files (exit code)" 0 "$RC"
printf '%s' "$OUT" | grep -q "fewer than the 8 requested" && ok "more workers than files (note printed)" || bad "more workers than files (note printed)"

run $PPE --task wordcount --dir /no/such/folder
check "missing folder: exit code 2" 2 "$RC"
printf '%s' "$ERR" | grep -q "does not exist" && ok "missing folder: clear message" || bad "missing folder: clear message" "$ERR"

mkdir "$TMP/onlyempty" && : > "$TMP/onlyempty/e.txt"
run $PPE --task wordcount --dir "$TMP/onlyempty" --procs 2 --verify
check "only an empty file: words" "0" "$(field Words)"
check "only an empty file: files processed" "1" "$(field 'Files processed')"

run $PPE --task search --dir $SMALL --keyword zzzqqq --procs 3 --verify
check "keyword not found: matches" "0,0,0" "$(field 'Matching lines'),$(field 'Total matches'),$RC"

mkdir "$TMP/long"
{ head -c 5000000 /dev/zero | tr '\0' 'a'; echo; head -c 3000000 /dev/zero | tr '\0' 'b'; printf ' error\n'; } > "$TMP/long/long.txt"
run $PPE --task wordcount --dir "$TMP/long" --procs 2 --verify
check "very long lines (wordcount)" 0 "$RC"
run $PPE --task search --dir "$TMP/long" --keyword error --procs 2 --ipc shm --verify
check "very long lines (search)" "0,1" "$RC,$(field 'Total matches')"

echo "== 4. Bad arguments (exit code 1) =="
for args in "" "--task wordcount" "--dir x" "--task foo --dir x" "--task search --dir x" \
            "--task wordcount --dir x --procs 0" "--task wordcount --dir x --procs 65" \
            "--task wordcount --dir x --procs abc" "--task wordcount --dir x --ipc foo" \
            "--task wordcount --dir x --partition foo" "--task wordcount --dir x --mode foo" \
            "--task wordcount --dir x --repeats 0" "--task wordcount --dir x --procs-list 1,x" \
            "--task wordcount --dir x --nonsense" "--task wordcount --dir"; do
    # shellcheck disable=SC2086
    run $PPE $args
    if [ $RC -eq 1 ] && [ -n "$ERR" ]; then ok "bad args: '$args'"; else bad "bad args: '$args'" "rc=$RC"; fi
done
run $PPE --help
check "--help exits with 0" 0 "$RC"

echo "== 5. Failures and interrupts =="
for ipc in pipe shm; do
    PPE_TEST_CRASH_WORKER=1 run $PPE --task wordcount --dir "$TMP/gen" --procs 4 --ipc $ipc
    if [ $RC -eq 2 ] && printf '%s' "$ERR" | grep -q "exited with code 7"; then
        ok "crashed worker is reported ($ipc)"
    else
        bad "crashed worker is reported ($ipc)" "rc=$RC err=$ERR"
    fi
done

# An unreadable file must be counted as an error, not crash the run. Root can
# read everything, so as root we run a copy of the program as user "nobody".
mkdir -p "$TMP/perm/data"
cp $SMALL/a.txt $SMALL/sub/b.txt "$TMP/perm/data/"
cp "$PPE" "$TMP/perm/ppe"
chmod -R a+rX "$TMP/perm"
chmod 000 "$TMP/perm/data/a.txt"
if [ "$(id -u)" -ne 0 ]; then
    run "$TMP/perm/ppe" --task wordcount --dir "$TMP/perm/data" --procs 2
    check "unreadable file is counted as an error" "0,1,1" "$RC,$(field 'Read errors'),$(field 'Files processed')"
elif command -v setpriv >/dev/null 2>&1; then
    run setpriv --reuid=65534 --regid=65534 --clear-groups "$TMP/perm/ppe" --task wordcount --dir "$TMP/perm/data" --procs 2
    check "unreadable file is counted as an error" "0,1,1" "$RC,$(field 'Read errors'),$(field 'Files processed')"
else
    skip "unreadable file" "running as root and setpriv is missing"
fi
chmod 644 "$TMP/perm/data/a.txt"

# Ctrl+C (SIGINT) while workers are busy. PPE_TEST_DELAY_MS slows each file down.
for ipc in pipe shm; do
    PPE_TEST_DELAY_MS=50 $PPE --task wordcount --dir "$TMP/gen" --procs 4 --ipc $ipc >/dev/null 2>"$TMP/int_err" &
    pid=$!
    sleep 0.25
    kill -INT $pid 2>/dev/null
    wait $pid
    rc=$?
    if [ $rc -eq 2 ] && grep -q "interrupted" "$TMP/int_err"; then ok "Ctrl+C stops the run cleanly ($ipc)"; else bad "Ctrl+C stops the run cleanly ($ipc)" "rc=$rc"; fi
done
$PPE --task wordcount --dir "$TMP/gen" --benchmark --repeats 5000 --procs-list 1,2 --csv "$TMP/int.csv" >/dev/null 2>&1 &
pid=$!
sleep 1
kill -INT $pid 2>/dev/null
wait $pid
rc=$?
check "Ctrl+C stops a benchmark" 2 "$rc"

echo "== 6. Cleanup after all of the above =="
sleep 0.3
left=$(ls /dev/shm 2>/dev/null | grep -c '^ppe_')
check "no shared memory left in /dev/shm" 0 "$left"
zombies=$(ps -eo stat,args | awk '$1 ~ /^Z/ && /ppe/' | wc -l)
check "no zombie processes" 0 "$zombies"
stray=$(pgrep -x ppe | wc -l)
check "no stray ppe processes" 0 "$stray"

echo "== 7. Sanitizer build =="
if echo 'int main(){}' | g++ -fsanitize=address,undefined -x c++ - -o /dev/null 2>/dev/null; then
    if make -s debug >"$TMP/debug_build.log" 2>&1; then
        for ipc in pipe shm; do
            run ./ppe_debug --task wordcount --dir "$TMP/gen" --procs 4 --ipc $ipc --verify
            if [ $RC -eq 0 ] && ! printf '%s' "$ERR" | grep -qE "ERROR: (Address|Leak)Sanitizer|runtime error"; then
                ok "sanitizer build is clean ($ipc)"
            else
                bad "sanitizer build is clean ($ipc)" "rc=$RC $ERR"
            fi
        done
    else
        bad "debug build" "see $TMP/debug_build.log"
        tail -5 "$TMP/debug_build.log"
    fi
else
    skip "sanitizer build" "libasan/libubsan not available"
fi

echo
echo "Result: $PASS passed, $FAIL failed, $SKIP skipped"
[ "$FAIL" -eq 0 ]
