// gui_server.cpp - Clickable browser calculator backed by the C++ engine.
//
// A tiny, dependency-free HTTP/1.1 server (POSIX sockets) bound to 127.0.0.1.
// It serves one embedded HTML/CSS/JS page and evaluates expressions with the
// existing engine (calc::evaluate + calc::formatResult); no math is done in JS.
//
// Routes:
//   GET  /       -> the calculator page (text/html)
//   POST /eval   -> body is the expression (text/plain, ASCII operators
//                   + - * / % ^ ( ) .); response is text/plain: the formatted
//                   result, or "Error: <message>" if evaluation throws.
//
// Usage: calculator_gui [port]      (default port 8080)
// Then open http://localhost:<port> in a browser.
//
// Safety: listens on 127.0.0.1 only, handles one request per connection
// (Connection: close), caps header size and body size, applies a socket
// read timeout, and answers malformed requests with 4xx instead of crashing.

#include "parser.h"
#include "ui.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <cctype>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <iostream>
#include <string>

namespace {

constexpr std::size_t kMaxHeaderBytes = 8 * 1024;
constexpr std::size_t kMaxBodyBytes = 4 * 1024;
constexpr int kReadTimeoutSeconds = 5;

const char* const kPage = R"PAGE(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Calculator</title>
<style>
  :root {
    --bg: #1e1f24; --panel: #2a2c33; --key: #3a3d46; --key-hi: #474b56;
    --op: #f39c3d; --op-hi: #f6b066; --fn: #5a5e6b; --fn-hi: #6a6f7d;
    --text: #f4f4f6; --muted: #a3a6b1; --err: #ff6b6b;
  }
  * { box-sizing: border-box; }
  body {
    margin: 0; min-height: 100vh; display: flex; align-items: center;
    justify-content: center; background: var(--bg); color: var(--text);
    font-family: system-ui, -apple-system, "Segoe UI", Roboto, sans-serif;
  }
  .calc {
    width: 340px; padding: 18px; border-radius: 20px; background: var(--panel);
    box-shadow: 0 12px 40px rgba(0,0,0,.45);
  }
  .display {
    background: #15161a; border-radius: 12px; padding: 14px 16px;
    margin-bottom: 16px; text-align: right; min-height: 96px;
    display: flex; flex-direction: column; justify-content: flex-end;
    overflow: hidden;
  }
  #expr {
    color: var(--muted); font-size: 18px; min-height: 24px;
    word-break: break-all; font-variant-numeric: tabular-nums;
  }
  #result {
    font-size: 34px; font-weight: 600; min-height: 44px; margin-top: 4px;
    word-break: break-all; font-variant-numeric: tabular-nums;
  }
  #result.error { color: var(--err); font-size: 18px; font-weight: 500; }
  .keys { display: grid; grid-template-columns: repeat(4, 1fr); gap: 10px; }
  button {
    font: inherit; font-size: 22px; height: 58px; border: 0; border-radius: 12px;
    background: var(--key); color: var(--text); cursor: pointer;
    transition: background .08s, transform .05s;
  }
  button:hover { background: var(--key-hi); }
  button:active, button.pressed { transform: scale(.96); }
  button:focus-visible { outline: 2px solid var(--op); outline-offset: 2px; }
  button.fn { background: var(--fn); }
  button.fn:hover { background: var(--fn-hi); }
  button.op { background: var(--op); color: #1e1f24; font-weight: 600; }
  button.op:hover { background: var(--op-hi); }
  button.eq { grid-column: span 2; }
  .hint { margin-top: 12px; color: var(--muted); font-size: 12px; text-align: center; }
</style>
</head>
<body>
<main class="calc">
  <div class="display" aria-live="polite">
    <div id="expr"></div>
    <div id="result">0</div>
  </div>
  <div class="keys">
    <button class="fn" data-action="clear" title="Clear (Esc)">C</button>
    <button class="fn" data-action="back" title="Backspace">&#9003;</button>
    <button class="fn" data-insert="(">(</button>
    <button class="fn" data-insert=")">)</button>

    <button data-insert="7">7</button>
    <button data-insert="8">8</button>
    <button data-insert="9">9</button>
    <button class="op" data-insert="/" title="Divide (/)">&divide;</button>

    <button data-insert="4">4</button>
    <button data-insert="5">5</button>
    <button data-insert="6">6</button>
    <button class="op" data-insert="*" title="Multiply (*)">&times;</button>

    <button data-insert="1">1</button>
    <button data-insert="2">2</button>
    <button data-insert="3">3</button>
    <button class="op" data-insert="-" title="Subtract (-)">&minus;</button>

    <button data-insert="0">0</button>
    <button data-insert=".">.</button>
    <button class="fn" data-action="negate" title="Toggle sign (n)">&plusmn;</button>
    <button class="op" data-insert="+" title="Add (+)">+</button>

    <button class="op" data-insert="%" title="Remainder (%)">%</button>
    <button class="op" data-insert="^" title="Power (^)">^</button>
    <button class="op eq" data-action="equals" title="Evaluate (Enter)">=</button>
  </div>
  <div class="hint">Keyboard: 0-9 . + - * / % ^ ( ) &middot; Enter = &middot; Backspace &middot; Esc clears &middot; n toggles sign</div>
</main>
<script>
(function () {
  "use strict";
  var exprEl = document.getElementById("expr");
  var resultEl = document.getElementById("result");
  var expr = "";          // ASCII expression sent to the server
  var justEvaluated = false;
  var lastResultOk = false;
  var pending = false;

  var pretty = { "*": "\u00d7", "/": "\u00f7", "-": "\u2212" };
  function show(s) {
    return s.replace(/[*\/-]/g, function (c) { return pretty[c]; });
  }
  function render() { exprEl.textContent = show(expr); }
  // `tooltip` (optional) becomes the result's title; omitted clears it.
  function setResult(text, isError, tooltip) {
    resultEl.textContent = text;
    resultEl.classList.toggle("error", !!isError);
    if (tooltip) resultEl.title = tooltip;
    else resultEl.removeAttribute("title");
  }

  // Display-only rewording of the parser's nesting-depth error; the raw
  // server message is kept (shown as the tooltip). Other text is unchanged.
  // The parser's position is 0-based; people count characters from 1.
  var NESTED_PREFIX = "Error: Expression nested too deeply";
  function friendlyError(raw) {
    if (raw.indexOf(NESTED_PREFIX) !== 0) return raw;
    var msg = "Too deeply nested \u2014 at most 256 levels of brackets, signs or ^";
    var m = /at position (\d+)\s*$/.exec(raw);
    if (m) msg += " (problem near character " + (parseInt(m[1], 10) + 1) + ")";
    return msg;
  }

  function insert(t) {
    if (justEvaluated) {
      // Operator after a successful result continues from it; anything
      // else starts a new expression.
      var isOperator = "+-*/%^".indexOf(t) >= 0;
      expr = (isOperator && lastResultOk) ? resultEl.textContent : "";
      justEvaluated = false;
    }
    expr += t;
    render();
  }

  function clearAll() {
    expr = ""; justEvaluated = false; render(); setResult("0", false);
  }

  function backspace() {
    if (justEvaluated) { justEvaluated = false; }
    expr = expr.slice(0, -1);
    render();
  }

  // Toggle a unary minus in front of the trailing number (or parenthesised
  // group); with nothing to negate, insert a unary minus.
  function negate() {
    if (justEvaluated) {
      expr = lastResultOk ? resultEl.textContent : "";
      justEvaluated = false;
    }
    var end = expr.length, start = end;
    if (end > 0 && expr[end - 1] === ")") {
      var depth = 0;
      for (start = end - 1; start >= 0; start--) {
        if (expr[start] === ")") depth++;
        else if (expr[start] === "(" && --depth === 0) break;
      }
      if (start < 0) { expr += "-"; render(); return; }
    } else {
      while (start > 0 && /[0-9.]/.test(expr[start - 1])) start--;
    }
    if (start === end) { expr += "-"; render(); return; }
    var before = expr.slice(0, start);
    var unaryMinus = before.length > 0 && before[before.length - 1] === "-" &&
        (before.length === 1 || "+-*/%^(".indexOf(before[before.length - 2]) >= 0);
    if (unaryMinus) {
      expr = before.slice(0, -1) + expr.slice(start);
    } else {
      expr = before + "-" + expr.slice(start);
    }
    render();
  }

  function equals() {
    if (pending) return;
    if (justEvaluated) return;
    if (expr.trim() === "") return;
    pending = true;
    var sent = expr;
    fetch("/eval", {
      method: "POST",
      headers: { "Content-Type": "text/plain; charset=utf-8" },
      body: sent
    }).then(function (r) {
      return r.text().then(function (t) {
        if (!r.ok) throw new Error(t || ("HTTP " + r.status));
        return t;
      });
    }).then(function (text) {
      var isErr = text.indexOf("Error:") === 0;
      var shown = isErr ? friendlyError(text) : text;
      setResult(shown, isErr, shown !== text ? text : "");
      lastResultOk = !isErr;
      exprEl.textContent = show(sent) + " =";
      justEvaluated = true;
    }).catch(function (e) {
      setResult("Error: " + (e && e.message ? e.message : "server unreachable"), true);
      lastResultOk = false;
    }).then(function () { pending = false; });
  }

  var actions = { clear: clearAll, back: backspace, negate: negate, equals: equals };

  document.querySelector(".keys").addEventListener("click", function (ev) {
    var b = ev.target.closest("button");
    if (!b) return;
    if (b.dataset.insert !== undefined) insert(b.dataset.insert);
    else if (actions[b.dataset.action]) actions[b.dataset.action]();
    b.blur();
  });

  function flash(sel) {
    var b = document.querySelector(sel);
    if (!b) return;
    b.classList.add("pressed");
    setTimeout(function () { b.classList.remove("pressed"); }, 100);
  }

  document.addEventListener("keydown", function (ev) {
    if (ev.ctrlKey || ev.metaKey || ev.altKey) return;
    var k = ev.key;
    if (/^[0-9.+\-*\/%^()]$/.test(k)) {
      insert(k); flash('button[data-insert="' + k + '"]');
    } else if (k === "x" || k === "X") {
      insert("*"); flash('button[data-insert="*"]');
    } else if (k === "Enter" || k === "=") {
      equals(); flash('button[data-action="equals"]');
    } else if (k === "Backspace") {
      backspace(); flash('button[data-action="back"]');
    } else if (k === "Escape" || k === "Delete" || k === "c" || k === "C") {
      clearAll(); flash('button[data-action="clear"]');
    } else if (k === "n" || k === "N") {
      negate(); flash('button[data-action="negate"]');
    } else {
      return;
    }
    ev.preventDefault();
  });

  render();
})();
</script>
</body>
</html>
)PAGE";

bool sendAll(int fd, const std::string& data) {
    std::size_t sent = 0;
    while (sent < data.size()) {
        ssize_t n = ::send(fd, data.data() + sent, data.size() - sent, MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        sent += static_cast<std::size_t>(n);
    }
    return true;
}

const char* reasonPhrase(int status) {
    switch (status) {
        case 200: return "OK";
        case 400: return "Bad Request";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 408: return "Request Timeout";
        case 411: return "Length Required";
        case 413: return "Payload Too Large";
        case 431: return "Request Header Fields Too Large";
        case 500: return "Internal Server Error";
        case 501: return "Not Implemented";
        default:  return "Error";
    }
}

void respond(int fd, int status, const std::string& contentType,
             const std::string& body, const std::string& extraHeaders = "") {
    std::string response = "HTTP/1.1 " + std::to_string(status) + " " +
                           reasonPhrase(status) + "\r\n";
    response += "Content-Type: " + contentType + "\r\n";
    response += "Content-Length: " + std::to_string(body.size()) + "\r\n";
    response += "Cache-Control: no-store\r\n";
    response += "X-Content-Type-Options: nosniff\r\n";
    response += "Connection: close\r\n";
    response += extraHeaders;
    response += "\r\n";
    response += body;
    sendAll(fd, response);
}

void respondText(int fd, int status, const std::string& body,
                 const std::string& extraHeaders = "") {
    respond(fd, status, "text/plain; charset=utf-8", body, extraHeaders);
}

std::string toLower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s) {
    const char* ws = " \t";
    std::size_t b = s.find_first_not_of(ws);
    if (b == std::string::npos) return "";
    std::size_t e = s.find_last_not_of(ws);
    return s.substr(b, e - b + 1);
}

// Accept only Host headers naming this machine (defends against DNS rebinding).
bool hostAllowed(const std::string& host) {
    std::string h = toLower(trim(host));
    std::string name = h;
    if (!h.empty() && h[0] == '[') {
        std::size_t close = h.find(']');
        name = (close == std::string::npos) ? h : h.substr(0, close + 1);
    } else {
        std::size_t colon = h.find(':');
        if (colon != std::string::npos) name = h.substr(0, colon);
    }
    return name == "localhost" || name == "127.0.0.1" || name == "[::1]";
}

std::string evaluateExpression(const std::string& expression) {
    try {
        return calc::formatResult(calc::evaluate(expression));
    } catch (const std::exception& e) {
        return std::string("Error: ") + e.what();
    } catch (...) {
        return "Error: Unknown error";
    }
}

// Reads, parses and answers one HTTP request on `fd`.
void handleConnection(int fd) {
    std::string buffer;
    char chunk[2048];
    std::size_t headerEnd = std::string::npos;

    // Read until the end of the headers.
    while (headerEnd == std::string::npos) {
        ssize_t n = ::recv(fd, chunk, sizeof chunk, 0);
        if (n == 0) return;  // client closed
        if (n < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                if (!buffer.empty()) respondText(fd, 408, "Request timeout\n");
            }
            return;
        }
        buffer.append(chunk, static_cast<std::size_t>(n));
        headerEnd = buffer.find("\r\n\r\n");
        if (headerEnd == std::string::npos && buffer.size() > kMaxHeaderBytes) {
            respondText(fd, 431, "Request headers too large\n");
            return;
        }
    }
    if (headerEnd > kMaxHeaderBytes) {
        respondText(fd, 431, "Request headers too large\n");
        return;
    }

    // Request line: METHOD SP TARGET SP VERSION
    std::size_t lineEnd = buffer.find("\r\n");
    std::string requestLine = buffer.substr(0, lineEnd);
    std::size_t sp1 = requestLine.find(' ');
    std::size_t sp2 = (sp1 == std::string::npos) ? std::string::npos
                                                  : requestLine.find(' ', sp1 + 1);
    if (sp1 == std::string::npos || sp2 == std::string::npos || sp1 == 0 ||
        sp2 == sp1 + 1 || requestLine.find(' ', sp2 + 1) != std::string::npos ||
        requestLine.compare(sp2 + 1, 5, "HTTP/") != 0) {
        respondText(fd, 400, "Malformed request line\n");
        return;
    }
    std::string method = requestLine.substr(0, sp1);
    std::string target = requestLine.substr(sp1 + 1, sp2 - sp1 - 1);
    std::size_t query = target.find('?');
    std::string path = target.substr(0, query);

    // Headers.
    long long contentLength = -1;
    bool haveHost = false;
    bool hostOk = false;
    bool chunked = false;
    std::size_t pos = lineEnd + 2;
    while (pos < headerEnd) {
        std::size_t eol = buffer.find("\r\n", pos);
        std::string line = buffer.substr(pos, eol - pos);
        pos = eol + 2;
        std::size_t colon = line.find(':');
        if (colon == std::string::npos || colon == 0) {
            respondText(fd, 400, "Malformed header\n");
            return;
        }
        std::string name = toLower(line.substr(0, colon));
        std::string value = trim(line.substr(colon + 1));
        if (name == "content-length") {
            if (value.empty() || value.size() > 18 ||
                value.find_first_not_of("0123456789") != std::string::npos) {
                respondText(fd, 400, "Invalid Content-Length\n");
                return;
            }
            long long v = std::stoll(value);
            if (contentLength >= 0 && contentLength != v) {
                respondText(fd, 400, "Conflicting Content-Length\n");
                return;
            }
            contentLength = v;
        } else if (name == "host") {
            haveHost = true;
            hostOk = hostAllowed(value);
        } else if (name == "transfer-encoding") {
            chunked = true;
        }
    }

    if (haveHost && !hostOk) {
        respondText(fd, 403, "Forbidden host\n");
        return;
    }

    if (path == "/" || path == "/index.html") {
        if (method != "GET" && method != "HEAD") {
            respondText(fd, 405, "Method not allowed\n", "Allow: GET, HEAD\r\n");
            return;
        }
        if (method == "HEAD") {
            std::string page(kPage);
            std::string head = "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
                               "Content-Length: " + std::to_string(page.size()) +
                               "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n";
            sendAll(fd, head);
            return;
        }
        respond(fd, 200, "text/html; charset=utf-8", kPage);
        return;
    }

    if (path == "/eval") {
        if (method != "POST") {
            respondText(fd, 405, "Method not allowed\n", "Allow: POST\r\n");
            return;
        }
        if (chunked) {
            respondText(fd, 501, "Transfer-Encoding not supported\n");
            return;
        }
        if (contentLength < 0) {
            respondText(fd, 411, "Content-Length required\n");
            return;
        }
        if (static_cast<unsigned long long>(contentLength) > kMaxBodyBytes) {
            respondText(fd, 413, "Expression too long (max " +
                                 std::to_string(kMaxBodyBytes) + " bytes)\n");
            return;
        }
        std::size_t want = static_cast<std::size_t>(contentLength);
        std::string body = buffer.substr(headerEnd + 4);
        while (body.size() < want) {
            ssize_t n = ::recv(fd, chunk, sizeof chunk, 0);
            if (n == 0) return;
            if (n < 0) {
                if (errno == EINTR) continue;
                if (errno == EAGAIN || errno == EWOULDBLOCK) {
                    respondText(fd, 408, "Request timeout\n");
                }
                return;
            }
            body.append(chunk, static_cast<std::size_t>(n));
        }
        body.resize(want);
        respondText(fd, 200, evaluateExpression(body));
        return;
    }

    respondText(fd, 404, "Not found\n");
}

bool parsePort(const char* text, int& port) {
    if (text == nullptr || *text == '\0') return false;
    char* end = nullptr;
    errno = 0;
    long v = std::strtol(text, &end, 10);
    if (errno != 0 || *end != '\0' || v < 1 || v > 65535) return false;
    port = static_cast<int>(v);
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    int port = 8080;
    if (argc > 2 || (argc == 2 && !parsePort(argv[1], port))) {
        std::cerr << "Usage: " << argv[0] << " [port]   (1-65535, default 8080)\n";
        return 2;
    }

    std::signal(SIGPIPE, SIG_IGN);

    int server = ::socket(AF_INET, SOCK_STREAM, 0);
    if (server < 0) {
        std::perror("socket");
        return 1;
    }
    int yes = 1;
    ::setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port));
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);  // 127.0.0.1 only

    if (::bind(server, reinterpret_cast<sockaddr*>(&addr), sizeof addr) < 0) {
        std::perror("bind");
        ::close(server);
        return 1;
    }
    if (::listen(server, 16) < 0) {
        std::perror("listen");
        ::close(server);
        return 1;
    }

    std::cout << "Calculator GUI running at http://localhost:" << port
              << "/  (Ctrl+C to stop)" << std::endl;

    for (;;) {
        int client = ::accept(server, nullptr, nullptr);
        if (client < 0) {
            if (errno == EINTR) continue;
            std::perror("accept");
            continue;
        }
        timeval tv{};
        tv.tv_sec = kReadTimeoutSeconds;
        ::setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        ::setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
        try {
            handleConnection(client);
        } catch (const std::exception& e) {
            std::cerr << "request failed: " << e.what() << '\n';
            respondText(client, 500, "Internal server error\n");
        } catch (...) {
            respondText(client, 500, "Internal server error\n");
        }
        ::shutdown(client, SHUT_WR);
        ::close(client);
    }
}
