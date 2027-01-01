#!/usr/bin/env bash
# Compiles, links and runs the programs in tests/fixtures/threads-v1. Each one
# starts real operating system threads.
#
# usage: scripts/test-native-threads.sh COMPILER OUTPUT [NAME...]
#
#   SANITIZE         1 for the address and undefined-behaviour sanitizers,
#                    thread for the thread sanitizer
#   ATTO_TEST_JOBS   programs at once, 4 by default
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)"
if [[ $# -lt 2 ]]; then printf 'usage: %s COMPILER OUTPUT [NAME...]\n' "$0" >&2; exit 2; fi
compiler="$1"
mkdir -p "$2"
output="$(cd "$2" && pwd -P)"
shift 2
fixtures="$root/tests/fixtures/threads-v1"
rm -rf "$output/runtime" "$output/results"
mkdir -p "$output/results"
export ATTO_RUNTIME_OBJECTS="$output/runtime"
export UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1${UBSAN_OPTIONS:+:$UBSAN_OPTIONS}"
export TSAN_OPTIONS="halt_on_error=1${TSAN_OPTIONS:+:$TSAN_OPTIONS}"

fail() { # fail NAME REASON [LOG]
    printf 'FAIL %s: %s\n' "$1" "$2"
    if [[ $# -gt 2 && -f "$3" ]]; then tail -n 40 "$3"; fi
    : > "$output/results/$1.failed"
}

# finish PID SECONDS: the exit status, or 124 after that many seconds.
finish() {
    local pid="$1" end=$((SECONDS + $2)) status=0
    while kill -0 "$pid" 2>/dev/null; do
        if ((SECONDS >= end)); then
            kill -KILL "$pid" 2>/dev/null || true
            wait "$pid" 2>/dev/null || true
            return 124
        fi
        sleep 0.05
    done
    wait "$pid" || status=$?
    return "$status"
}

build() { # build KIND NAME
    { "$compiler" --emit-nominal-llvm-v1 "$fixtures/$1/$2.atto" -o "$output/$2.ll" &&
        "${CLANG:-clang}" -O2 -c -x ir "$output/$2.ll" -o "$output/$2.o"; } > "$output/$2.log" 2>&1 ||
        { fail "$2" 'the compiler refused it' "$output/$2.log"; return 1; }
    bash "$root/scripts/build-native-source-cli.sh" "$output/$2.o" "$output/$2" > "$output/$2.log" 2>&1 ||
        { fail "$2" 'it did not link' "$output/$2.log"; return 1; }
}

run_pass() { # run_pass NAME
    local name="$1" expected=42 status=0
    local flags=(--threads 8)
    case "$name" in
        join-int) expected=186 ;;
        limit | many) flags=(--threads 2) ;;
        workers-stay-free) flags=(--threads 1 --carriers 1) ;;
        cancelled-wait) flags=(--threads 32) ;;
    esac
    "$output/$name/native-cli" "${flags[@]}" > "$output/$name.log" 2>&1 &
    finish $! 120 || status=$?
    if ((status != expected)); then
        fail "$name" "exit $status, expected $expected" "$output/$name.log"
        return
    fi
    printf 'ok   %s\n' "$name"
}

# The threads of these compute for hours. Being told to stop ends them anyway.
run_stopped() { # run_stopped NAME
    local name="$1" status=0 end pid begin
    "$output/$name/native-cli" --threads 8 > "$output/$name.log" 2>&1 &
    pid=$!
    end=$((SECONDS + 60))
    until grep -q started "$output/$name.log"; do
        if ((SECONDS >= end)) || ! kill -0 "$pid" 2>/dev/null; then
            kill -KILL "$pid" 2>/dev/null || true
            wait "$pid" 2>/dev/null || true
            fail "$name" 'it never started its thread' "$output/$name.log"
            return
        fi
        sleep 0.05
    done
    sleep 0.3
    begin=$SECONDS
    kill -TERM "$pid"
    finish "$pid" 20 || status=$?
    if ((status != 143)); then
        fail "$name" "exit $status after $((SECONDS - begin)) s, expected 143" "$output/$name.log"
        return
    fi
    printf 'ok   %s\n' "$name"
}

# Without --threads a program may start none, and says why it ended.
run_denied() {
    local status=0
    "$output/join-int/native-cli" > "$output/denied.log" 2>&1 &
    finish $! 60 || status=$?
    if ((status != 1)) || ! grep -q 'see --threads' "$output/denied.log"; then
        fail denied "exit $status, expected 1 and the reason" "$output/denied.log"
        return
    fi
    printf 'ok   denied\n'
}

one() { # one KIND NAME
    build "$1" "$2" || return 0
    "run_$1" "$2"
    if [[ "$2" == join-int ]]; then run_denied; fi
}

programs=()
for file in "$fixtures"/pass/*.atto "$fixtures"/stopped/*.atto; do
    name="$(basename "$file" .atto)"
    kind="$(basename "$(dirname "$file")")"
    if [[ $# -gt 0 && " $* " != *" $name "* ]]; then continue; fi
    programs+=("$kind $name")
done
if [[ ${#programs[@]} == 0 ]]; then printf 'no such program: %s\n' "$*" >&2; exit 2; fi
# The first program compiles the runtime for the others.
one ${programs[0]}
for program in "${programs[@]:1}"; do
    while (($(jobs -rp | wc -l) >= ${ATTO_TEST_JOBS:-4})); do sleep 0.1; done
    one $program &
done
wait
failed="$(find "$output/results" -name '*.failed' | wc -l | tr -d ' ')"
printf '%s programs, %s failed\n' "${#programs[@]}" "$failed"
[[ "$failed" == 0 ]]
