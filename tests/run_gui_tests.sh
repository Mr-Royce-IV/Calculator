#!/usr/bin/env bash
# run_gui_tests.sh - Build the GUI server and its tests, run them, and clean up.
#
# Usage: tests/run_gui_tests.sh [--all] [PORT]
#   PORT   port for the test server (default 18080); must be free
#   --all  also build and run the calculator unit tests (tests/test_calculator.cpp) first
#
# Builds into a temporary directory (mktemp -d, honoring $TMPDIR), never into the
# project. The server it starts is always stopped by PID on exit.
# Exit code: 0 if all tests pass, nonzero otherwise.

set -euo pipefail

usage() {
    echo "usage: $(basename "$0") [--all] [PORT]" >&2
    exit 2
}

RUN_ALL=0
PORT=18080
PORT_SET=0
for arg in "$@"; do
    case "$arg" in
        --all) RUN_ALL=1 ;;
        -h|--help) usage ;;
        *)
            if [[ "$arg" =~ ^[0-9]+$ ]] && (( PORT_SET == 0 )) && (( 10#$arg >= 1 && 10#$arg <= 65535 )); then
                PORT=$((10#$arg))
                PORT_SET=1
            else
                echo "error: invalid argument '$arg'" >&2
                usage
            fi
            ;;
    esac
done

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
CXXFLAGS=(-std=c++17 -Wall -Wextra -I"$ROOT/include")
LIB_SRCS=("$ROOT/src/calculator.cpp" "$ROOT/src/parser.cpp" "$ROOT/src/ui.cpp")

WORK_DIR=""
SERVER_PID=""

cleanup() {
    if [[ -n "$SERVER_PID" ]] && kill -0 "$SERVER_PID" 2>/dev/null; then
        kill "$SERVER_PID" 2>/dev/null || true
        wait "$SERVER_PID" 2>/dev/null || true
    fi
    SERVER_PID=""
    if [[ -n "$WORK_DIR" && -d "$WORK_DIR" ]]; then
        rm -rf -- "$WORK_DIR"
    fi
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

# Returns 0 if something is listening on 127.0.0.1:$1 (or any address on that port).
port_in_use() {
    local port="$1"
    if command -v ss >/dev/null 2>&1; then
        ss -Hltn "sport = :$port" 2>/dev/null | grep -q .
        return
    fi
    # Fallback: try to connect with bash's /dev/tcp.
    (exec 3<>"/dev/tcp/127.0.0.1/$port") 2>/dev/null
}

WORK_DIR="$(mktemp -d)"

overall=0

if (( RUN_ALL )); then
    echo "== Building calculator unit tests"
    g++ "${CXXFLAGS[@]}" "$ROOT/tests/test_calculator.cpp" "${LIB_SRCS[@]}" -o "$WORK_DIR/test_calculator"
    echo "== Running calculator unit tests"
    calc_rc=0
    "$WORK_DIR/test_calculator" || calc_rc=$?
    if (( calc_rc == 0 )); then
        echo "PASS: calculator unit tests"
    else
        echo "FAIL: calculator unit tests (exit $calc_rc)"
        overall=$calc_rc
    fi
fi

echo "== Building calculator_gui and test_gui_server"
g++ "${CXXFLAGS[@]}" "$ROOT/gui/gui_server.cpp" "${LIB_SRCS[@]}" -o "$WORK_DIR/calculator_gui"
g++ "${CXXFLAGS[@]}" "$ROOT/tests/test_gui_server.cpp" -o "$WORK_DIR/test_gui_server"

if port_in_use "$PORT"; then
    echo "error: port $PORT is already in use; refusing to test against another server." >&2
    echo "       Free the port or pass a different one: $(basename "$0") [--all] PORT" >&2
    exit 3
fi

echo "== Starting calculator_gui on 127.0.0.1:$PORT"
SERVER_LOG="$WORK_DIR/server.log"
"$WORK_DIR/calculator_gui" "$PORT" >"$SERVER_LOG" 2>&1 &
SERVER_PID=$!

ready=0
for _ in $(seq 1 50); do
    if grep -q "running at" "$SERVER_LOG" 2>/dev/null; then
        ready=1
        break
    fi
    if ! kill -0 "$SERVER_PID" 2>/dev/null; then
        break
    fi
    sleep 0.1
done
if (( ! ready )); then
    echo "error: server did not start within 5 s. Server output:" >&2
    sed 's/^/  | /' "$SERVER_LOG" >&2 || true
    exit 4
fi

echo "== Running GUI server tests (takes ~11 s)"
gui_rc=0
"$WORK_DIR/test_gui_server" "$PORT" || gui_rc=$?

if (( gui_rc == 0 )); then
    echo "PASS: GUI server tests"
else
    echo "FAIL: GUI server tests (exit $gui_rc)"
fi

if (( gui_rc != 0 )); then
    exit "$gui_rc"
fi
exit "$overall"
