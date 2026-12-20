#!/usr/bin/env bash
# Build (if needed) and start the calculator localhost server.
# Usage: ./run_server.sh [port]     (default port 8080)
set -euo pipefail

cd "$(dirname "$0")"
PORT="${1:-8080}"

if ! [[ "$PORT" =~ ^[0-9]+$ ]] || (( PORT < 1 || PORT > 65535 )); then
    echo "Port must be a number from 1 to 65535." >&2
    exit 1
fi

if ! command -v g++ >/dev/null 2>&1; then
    echo "g++ is not installed. Install it with:" >&2
    echo "    sudo apt update && sudo apt install g++" >&2
    exit 1
fi

SOURCES=(gui/gui_server.cpp src/calculator.cpp src/parser.cpp src/ui.cpp)

# Rebuild when the program is missing or any source/header is newer than it.
needs_build=false
if [[ ! -x calculator_gui ]]; then
    needs_build=true
else
    for f in "${SOURCES[@]}" include/*; do
        if [[ "$f" -nt calculator_gui ]]; then needs_build=true; break; fi
    done
fi

if $needs_build; then
    echo "Building calculator_gui..."
    g++ -std=c++17 -Wall -Wextra -pedantic -Iinclude "${SOURCES[@]}" -o calculator_gui
fi

URL="http://localhost:$PORT"
echo "Starting server at $URL  (press Ctrl+C to stop)"

# Open the page in the Windows browser shortly after the server starts.
if command -v explorer.exe >/dev/null 2>&1; then
    (sleep 1; explorer.exe "$URL" >/dev/null 2>&1 || true) &
fi

exec ./calculator_gui "$PORT"
