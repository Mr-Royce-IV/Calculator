# Calculator GUI (browser front end)

`gui_server.cpp` is a small, dependency-free C++17 HTTP server (POSIX sockets)
that serves a clickable calculator page and evaluates expressions with the
existing engine: `calc::evaluate` + `calc::formatResult`. The page does no math.

## Build

```sh
g++ -std=c++17 -Wall -Wextra -pedantic -Iinclude \
    gui/gui_server.cpp src/calculator.cpp src/parser.cpp src/ui.cpp \
    -o calculator_gui
```

or with CMake: `cmake -S . -B build && cmake --build build --target calculator_gui`
(the target is only defined on UNIX/WSL).

## Run

```sh
./calculator_gui          # port 8080
./calculator_gui 9000     # custom port
```

Open http://localhost:8080 in a browser (from Windows too: WSL2 forwards
localhost). Stop with Ctrl+C.

## Using it

Buttons: 0-9 `.` `+ − × ÷ % ^` `( )` `±` (toggle the sign of the last number or
parenthesised group) `C` (clear) `⌫` (backspace) `=`.
Keyboard: digits, `. + - * / % ^ ( )`, `x` for ×, Enter or `=` to evaluate,
Backspace, Esc/Delete/`c` to clear, `n` to toggle the sign.
After a result, an operator continues from the result; a digit starts over.

Errors are shown in red exactly as the server returns them, with one
display-only exception: the parser's nesting-limit error
(`Error: Expression nested too deeply at position N`) is shown as
"Too deeply nested — at most 256 levels of brackets, signs or ^ (problem near
character N+1)", with the raw message as the tooltip. `/eval` itself is unchanged.

## HTTP API

| Request          | Response |
|------------------|----------|
| `GET /`          | the calculator page |
| `POST /eval`     | body = expression (ASCII operators), reply `text/plain`: the result, or `Error: <message>` |

```sh
curl --data-binary '2+3*4' http://localhost:8080/eval    # 14
```

## Safety limits

- Listens on 127.0.0.1 only; rejects `Host` headers other than localhost/127.0.0.1/[::1] (403).
- Headers capped at 8 KiB (431), body at 4 KiB (413); `Content-Length` required (411); chunked bodies refused (501).
- 5-second socket timeouts (408); one request per connection; malformed requests get 400.
- Single-threaded: requests are handled one at a time, fine for local use.
