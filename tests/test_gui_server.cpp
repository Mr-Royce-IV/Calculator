// test_gui_server.cpp - Black-box HTTP tests for gui/gui_server.cpp (POSIX only).
//
// The server must already be running. This program connects to it over raw
// TCP sockets on 127.0.0.1, so it needs no dependencies.
//
// Build:
//   g++ -std=c++17 -Wall -Wextra -o test_gui_server tests/test_gui_server.cpp
// Run (server started separately, e.g. `calculator_gui 18080 &`):
//   ./test_gui_server 18080
//
// Prints each failure, then pass/fail counts. Exit code is nonzero on failure.
// Tests run one at a time because the server is single-threaded.

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <cctype>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <map>
#include <string>

namespace {

int g_passed = 0;
int g_failed = 0;
int g_port = 18080;

void report(bool ok, int line, const std::string& what) {
    if (ok) {
        ++g_passed;
    } else {
        ++g_failed;
        std::cout << "FAIL line " << line << ": " << what << "\n";
    }
}

#define CHECK(cond, what) report(static_cast<bool>(cond), __LINE__, what)

struct Response {
    bool ok = false;      // a parsable HTTP response was received
    int status = 0;
    std::map<std::string, std::string> headers;  // lowercase names
    std::string body;
    std::string raw;
};

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s) {
    size_t b = s.find_first_not_of(" \t");
    if (b == std::string::npos) return "";
    size_t e = s.find_last_not_of(" \t");
    return s.substr(b, e - b + 1);
}

std::string printable(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '\r') out += "\\r";
        else if (c == '\n') out += "\\n";
        else out += c;
    }
    return out.size() > 300 ? out.substr(0, 300) + "..." : out;
}

int connectTo(in_addr_t addr, int timeoutSec) {
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    timeval tv{timeoutSec, 0};
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    sockaddr_in sa{};
    sa.sin_family = AF_INET;
    sa.sin_port = htons(static_cast<uint16_t>(g_port));
    sa.sin_addr.s_addr = addr;
    if (::connect(fd, reinterpret_cast<sockaddr*>(&sa), sizeof sa) < 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

int connectLocal(int timeoutSec = 8) { return connectTo(htonl(INADDR_LOOPBACK), timeoutSec); }

bool sendAll(int fd, const std::string& data) {
    size_t sent = 0;
    while (sent < data.size()) {
        ssize_t n = ::send(fd, data.data() + sent, data.size() - sent, MSG_NOSIGNAL);
        if (n <= 0) return false;
        sent += static_cast<size_t>(n);
    }
    return true;
}

std::string readAll(int fd) {
    std::string out;
    char buf[4096];
    for (;;) {
        ssize_t n = ::recv(fd, buf, sizeof buf, 0);
        if (n <= 0) break;
        out.append(buf, static_cast<size_t>(n));
    }
    return out;
}

Response parse(const std::string& raw) {
    Response r;
    r.raw = raw;
    size_t end = raw.find("\r\n\r\n");
    if (end == std::string::npos) return r;
    std::string head = raw.substr(0, end);
    r.body = raw.substr(end + 4);
    size_t lineEnd = head.find("\r\n");
    std::string statusLine = head.substr(0, lineEnd);
    if (statusLine.compare(0, 9, "HTTP/1.1 ") != 0 || statusLine.size() < 12) return r;
    r.status = std::atoi(statusLine.substr(9, 3).c_str());
    size_t pos = (lineEnd == std::string::npos) ? head.size() : lineEnd + 2;
    while (pos < head.size()) {
        size_t e = head.find("\r\n", pos);
        if (e == std::string::npos) e = head.size();
        std::string line = head.substr(pos, e - pos);
        size_t colon = line.find(':');
        if (colon != std::string::npos)
            r.headers[lower(trim(line.substr(0, colon)))] = trim(line.substr(colon + 1));
        pos = e + 2;
    }
    r.ok = r.status != 0;
    return r;
}

// Sends raw bytes and reads until the server closes the connection.
Response raw(const std::string& request) {
    int fd = connectLocal();
    if (fd < 0) return Response{};
    sendAll(fd, request);
    std::string got = readAll(fd);
    ::close(fd);
    return parse(got);
}

Response eval(const std::string& expr) {
    return raw("POST /eval HTTP/1.1\r\nHost: localhost\r\nContent-Type: text/plain\r\n"
               "Content-Length: " + std::to_string(expr.size()) + "\r\n\r\n" + expr);
}

std::string describe(const Response& r) {
    return r.ok ? "status " + std::to_string(r.status) + ", body \"" + printable(r.body) + "\""
                : "no valid response (raw \"" + printable(r.raw) + "\")";
}

void expectStatus(int line, const std::string& name, const Response& r, int status) {
    report(r.ok && r.status == status, line,
           name + ": expected status " + std::to_string(status) + ", got " + describe(r));
}

#define EXPECT_STATUS(name, resp, status) expectStatus(__LINE__, name, resp, status)

void expectEval(int line, const std::string& expr, const std::string& expected) {
    Response r = eval(expr);
    report(r.ok && r.status == 200 && r.body == expected, line,
           "POST /eval \"" + printable(expr) + "\": expected 200 \"" + expected + "\", got " +
               describe(r));
}

#define EXPECT_EVAL(expr, expected) expectEval(__LINE__, expr, expected)

// Checks that the server still answers a normal request correctly.
void expectAlive(int line, const std::string& after) {
    Response r = eval("1+1");
    report(r.ok && r.status == 200 && r.body == "2", line,
           "server not healthy after " + after + ": " + describe(r));
}

#define EXPECT_ALIVE(after) expectAlive(__LINE__, after)

// ---------------------------------------------------------------- tests

void testPage() {
    Response r = raw("GET / HTTP/1.1\r\nHost: localhost\r\n\r\n");
    EXPECT_STATUS("GET /", r, 200);
    CHECK(r.headers["content-type"].compare(0, 9, "text/html") == 0,
          "GET / content-type should be text/html, got \"" + r.headers["content-type"] + "\"");
    CHECK(r.body.find("data-action=\"equals\"") != std::string::npos,
          "GET / body should contain the calculator page");
    CHECK(r.body.find("<html") != std::string::npos || r.body.find("<!DOCTYPE") != std::string::npos ||
              r.body.find("<!doctype") != std::string::npos,
          "GET / body should be an HTML document");
    CHECK(r.headers.count("content-length") &&
              r.headers["content-length"] == std::to_string(r.body.size()),
          "GET / Content-Length should match body size (" + std::to_string(r.body.size()) +
              "), got \"" + r.headers["content-length"] + "\"");
    CHECK(lower(r.headers["connection"]) == "close", "GET / should send Connection: close");
    CHECK(r.headers["cache-control"] == "no-store", "GET / should send Cache-Control: no-store");
    CHECK(r.headers["x-content-type-options"] == "nosniff",
          "GET / should send X-Content-Type-Options: nosniff");

    Response idx = raw("GET /index.html HTTP/1.1\r\nHost: localhost\r\n\r\n");
    EXPECT_STATUS("GET /index.html", idx, 200);
    CHECK(idx.body == r.body, "GET /index.html should serve the same page as GET /");

    Response head = raw("HEAD / HTTP/1.1\r\nHost: localhost\r\n\r\n");
    EXPECT_STATUS("HEAD /", head, 200);
    CHECK(head.body.empty(), "HEAD / should have no body, got " + std::to_string(head.body.size()) + " bytes");
    CHECK(head.headers["content-type"].compare(0, 9, "text/html") == 0, "HEAD / content-type should be text/html");

    // No Host header is allowed.
    EXPECT_STATUS("GET / without Host", raw("GET / HTTP/1.1\r\n\r\n"), 200);
    EXPECT_STATUS("GET / HTTP/1.0", raw("GET / HTTP/1.0\r\n\r\n"), 200);
}

void testRoutingAndMethods() {
    Response nf = raw("GET /nope HTTP/1.1\r\nHost: localhost\r\n\r\n");
    EXPECT_STATUS("GET /nope", nf, 404);
    CHECK(nf.body == "Not found\n", "404 body should be \"Not found\\n\", got \"" + printable(nf.body) + "\"");
    EXPECT_STATUS("GET /eval/extra", raw("GET /eval/extra HTTP/1.1\r\nHost: localhost\r\n\r\n"), 404);
    EXPECT_STATUS("GET /INDEX.HTML", raw("GET /INDEX.HTML HTTP/1.1\r\nHost: localhost\r\n\r\n"), 404);
    EXPECT_STATUS("POST /nope", raw("POST /nope HTTP/1.1\r\nHost: localhost\r\nContent-Length: 1\r\n\r\n1"), 404);

    Response getEval = raw("GET /eval HTTP/1.1\r\nHost: localhost\r\n\r\n");
    EXPECT_STATUS("GET /eval", getEval, 405);
    CHECK(getEval.headers["allow"] == "POST",
          "GET /eval should send Allow: POST, got \"" + getEval.headers["allow"] + "\"");
    CHECK(getEval.body == "Method not allowed\n", "405 body mismatch: \"" + printable(getEval.body) + "\"");

    Response postRoot = raw("POST / HTTP/1.1\r\nHost: localhost\r\nContent-Length: 3\r\n\r\n1+1");
    EXPECT_STATUS("POST /", postRoot, 405);
    CHECK(postRoot.headers["allow"] == "GET, HEAD",
          "POST / should send Allow: GET, HEAD, got \"" + postRoot.headers["allow"] + "\"");
    EXPECT_STATUS("DELETE /", raw("DELETE / HTTP/1.1\r\nHost: localhost\r\n\r\n"), 405);
    EXPECT_STATUS("PUT /eval", raw("PUT /eval HTTP/1.1\r\nHost: localhost\r\nContent-Length: 3\r\n\r\n1+1"), 405);
    EXPECT_STATUS("lowercase post /eval",
                  raw("post /eval HTTP/1.1\r\nHost: localhost\r\nContent-Length: 3\r\n\r\n1+1"), 405);

    // Query string is ignored when routing.
    Response q = raw("POST /eval?x=1 HTTP/1.1\r\nHost: localhost\r\nContent-Length: 3\r\n\r\n2*4");
    report(q.ok && q.status == 200 && q.body == "8", __LINE__, "POST /eval?x=1 should evaluate, got " + describe(q));
}

void testHost() {
    EXPECT_STATUS("Host 127.0.0.1:18080", raw("GET / HTTP/1.1\r\nHost: 127.0.0.1:" + std::to_string(g_port) + "\r\n\r\n"), 200);
    EXPECT_STATUS("Host [::1]", raw("GET / HTTP/1.1\r\nHost: [::1]\r\n\r\n"), 200);
    EXPECT_STATUS("Host localhost:port", raw("GET / HTTP/1.1\r\nhost: localhost:" + std::to_string(g_port) + "\r\n\r\n"), 200);
    Response bad = raw("GET / HTTP/1.1\r\nHost: evil.example.com\r\n\r\n");
    EXPECT_STATUS("Host evil.example.com", bad, 403);
    CHECK(bad.body == "Forbidden host\n", "403 body mismatch: \"" + printable(bad.body) + "\"");
    EXPECT_STATUS("Host localhost.evil.com", raw("GET / HTTP/1.1\r\nHost: localhost.evil.com\r\n\r\n"), 403);
    EXPECT_STATUS("POST /eval bad Host",
                  raw("POST /eval HTTP/1.1\r\nHost: attacker\r\nContent-Length: 3\r\n\r\n1+1"), 403);
}

void testEvalValid() {
    EXPECT_EVAL("2+3*4", "14");
    EXPECT_EVAL("2^3^2", "512");
    EXPECT_EVAL("-2^2", "-4");
    EXPECT_EVAL("2^-1", "0.5");
    EXPECT_EVAL("-7%3", "-1");
    EXPECT_EVAL("(1+2)*3", "9");
    EXPECT_EVAL("1.5+2.25", "3.75");
    EXPECT_EVAL(".5*4", "2");
    EXPECT_EVAL("0.1+0.2", "0.3");
    EXPECT_EVAL("1/3", "0.333333333333");
    EXPECT_EVAL("10/4", "2.5");
    EXPECT_EVAL("  2 + 3 \n", "5");
    EXPECT_EVAL("10^400", "inf");

    Response r = eval("2+3*4");
    CHECK(r.headers["content-type"] == "text/plain; charset=utf-8",
          "/eval content-type should be text/plain; charset=utf-8, got \"" + r.headers["content-type"] + "\"");
    CHECK(r.headers["content-length"] == std::to_string(r.body.size()),
          "/eval Content-Length should match body size");
    CHECK(lower(r.headers["connection"]) == "close", "/eval should send Connection: close");

    // Only Content-Length bytes are used; trailing bytes ignored.
    Response extra = raw("POST /eval HTTP/1.1\r\nHost: localhost\r\nContent-Length: 3\r\n\r\n1+1GARBAGE");
    report(extra.ok && extra.status == 200 && extra.body == "2", __LINE__,
           "bytes beyond Content-Length should be ignored, got " + describe(extra));

    // Exactly at the cap is accepted (4096 bytes: "1+1+...+1" padded with spaces).
    std::string atCap = "1";
    while (atCap.size() + 2 <= 4096) atCap += "+1";
    atCap.resize(4096, ' ');
    Response cap = eval(atCap);
    report(cap.ok && cap.status == 200 && cap.body == "2048", __LINE__,
           "4096-byte body should be accepted, got " + describe(cap));
}

void testEvalErrors() {
    EXPECT_EVAL("1/0", "Error: Division by zero");
    EXPECT_EVAL("5%0", "Error: Modulo by zero");
    EXPECT_EVAL("0^-1", "Error: Zero raised to a negative power");
    EXPECT_EVAL("(-8)^0.5", "Error: Negative base with non-integer exponent");
    EXPECT_EVAL("(", "Error: Unexpected end of input");
    EXPECT_EVAL("", "Error: Empty expression");
    EXPECT_EVAL("2(3)", "Error: Unexpected '(' at position 1");

    const char* const errs[] = {"1 2", "abc", "1+$", "@@@", "1+", "1..2", "0x10"};
    for (const char* e : errs) {
        Response r = eval(e);
        report(r.ok && r.status == 200 && r.body.compare(0, 7, "Error: ") == 0 && r.body.size() > 7,
               __LINE__, std::string("POST /eval \"") + e + "\" should give 200 \"Error: ...\", got " + describe(r));
    }
    // Non-ASCII / binary bytes.
    std::string bin("\x01\xff\x80\xc3\xa9", 5);
    Response b = eval(bin);
    report(b.ok && b.status == 200 && b.body.compare(0, 7, "Error: ") == 0, __LINE__,
           "binary body should give \"Error: ...\", got " + describe(b));
    std::string nul("1+\0" "1", 4);
    Response n = eval(nul);
    report(n.ok && n.status == 200 && n.body.compare(0, 7, "Error: ") == 0, __LINE__,
           "body with NUL byte should give \"Error: ...\", got " + describe(n));
    EXPECT_ALIVE("eval errors");
}

void testRobustness() {
    // Oversized body: rejected from the header alone, before the body is sent.
    EXPECT_STATUS("Content-Length 4097",
                  raw("POST /eval HTTP/1.1\r\nHost: localhost\r\nContent-Length: 4097\r\n\r\n"), 413);
    {
        std::string big(100000, '1');
        EXPECT_STATUS("100000-byte body",
                      raw("POST /eval HTTP/1.1\r\nHost: localhost\r\nContent-Length: 100000\r\n\r\n" + big), 413);
    }
    EXPECT_STATUS("Content-Length 18 digits",
                  raw("POST /eval HTTP/1.1\r\nHost: localhost\r\nContent-Length: 999999999999999999\r\n\r\n"), 413);
    EXPECT_ALIVE("oversized body");

    // Content-Length problems.
    EXPECT_STATUS("missing Content-Length", raw("POST /eval HTTP/1.1\r\nHost: localhost\r\n\r\n1+1"), 411);
    EXPECT_STATUS("Content-Length abc",
                  raw("POST /eval HTTP/1.1\r\nHost: localhost\r\nContent-Length: abc\r\n\r\n1+1"), 400);
    EXPECT_STATUS("Content-Length empty",
                  raw("POST /eval HTTP/1.1\r\nHost: localhost\r\nContent-Length:\r\n\r\n1+1"), 400);
    EXPECT_STATUS("Content-Length -1",
                  raw("POST /eval HTTP/1.1\r\nHost: localhost\r\nContent-Length: -1\r\n\r\n1+1"), 400);
    EXPECT_STATUS("Content-Length 3x",
                  raw("POST /eval HTTP/1.1\r\nHost: localhost\r\nContent-Length: 3x\r\n\r\n1+1"), 400);
    EXPECT_STATUS("Content-Length 19 digits",
                  raw("POST /eval HTTP/1.1\r\nHost: localhost\r\nContent-Length: 1000000000000000000\r\n\r\n"), 400);
    EXPECT_STATUS("Content-Length huge",
                  raw("POST /eval HTTP/1.1\r\nHost: localhost\r\nContent-Length: 99999999999999999999999999\r\n\r\n"), 400);
    EXPECT_STATUS("conflicting Content-Length",
                  raw("POST /eval HTTP/1.1\r\nHost: localhost\r\nContent-Length: 3\r\nContent-Length: 5\r\n\r\n1+1"), 400);
    EXPECT_STATUS("Transfer-Encoding chunked",
                  raw("POST /eval HTTP/1.1\r\nHost: localhost\r\nTransfer-Encoding: chunked\r\n\r\n3\r\n1+1\r\n0\r\n\r\n"), 501);
    EXPECT_STATUS("Transfer-Encoding + Content-Length",
                  raw("POST /eval HTTP/1.1\r\nHost: localhost\r\nContent-Length: 3\r\nTransfer-Encoding: identity\r\n\r\n1+1"), 501);
    EXPECT_ALIVE("bad Content-Length");

    // Malformed request lines and headers.
    EXPECT_STATUS("garbage request line", raw("HELLO\r\n\r\n"), 400);
    EXPECT_STATUS("one space", raw("GET /\r\n\r\n"), 400);
    EXPECT_STATUS("three spaces", raw("GET / HTTP/1.1 extra\r\n\r\n"), 400);
    EXPECT_STATUS("double space", raw("GET  / HTTP/1.1\r\n\r\n"), 400);
    EXPECT_STATUS("bad version", raw("GET / FTP/1.0\r\n\r\n"), 400);
    EXPECT_STATUS("empty request line", raw("\r\n\r\n"), 400);
    Response mh = raw("GET / HTTP/1.1\r\nNoColonHere\r\n\r\n");
    EXPECT_STATUS("header without colon", mh, 400);
    CHECK(mh.body == "Malformed header\n", "malformed header body: \"" + printable(mh.body) + "\"");
    EXPECT_STATUS("header with leading colon", raw("GET / HTTP/1.1\r\n: value\r\n\r\n"), 400);
    {
        std::string huge = "GET / HTTP/1.1\r\nHost: localhost\r\nX-Big: " + std::string(9000, 'a') + "\r\n\r\n";
        EXPECT_STATUS("9000-byte header", raw(huge), 431);
    }
    {
        std::string noEnd = "GET / HTTP/1.1\r\nX-Big: " + std::string(20000, 'a');
        EXPECT_STATUS("20000 header bytes, no terminator", raw(noEnd), 431);
    }
    EXPECT_ALIVE("malformed requests");

    // Client disconnects mid-request (half a request line, half headers, half body).
    const char* const partial[] = {
        "GET / HT",
        "POST /eval HTTP/1.1\r\nHost: localhost\r\nContent-Le",
        "POST /eval HTTP/1.1\r\nHost: localhost\r\nContent-Length: 100\r\n\r\n1+",
    };
    for (const char* p : partial) {
        int fd = connectLocal();
        CHECK(fd >= 0, "connect for partial request");
        if (fd >= 0) {
            sendAll(fd, p);
            ::close(fd);
        }
        EXPECT_ALIVE(std::string("disconnect after \"") + printable(p) + "\"");
    }
    // Connect and close immediately without sending anything.
    {
        int fd = connectLocal();
        if (fd >= 0) ::close(fd);
        EXPECT_ALIVE("connect-and-close");
    }
    // Abortive close (RST) mid-body.
    {
        int fd = connectLocal();
        if (fd >= 0) {
            sendAll(fd, "POST /eval HTTP/1.1\r\nHost: localhost\r\nContent-Length: 50\r\n\r\n1+");
            linger lg{1, 0};
            ::setsockopt(fd, SOL_SOCKET, SO_LINGER, &lg, sizeof lg);
            ::close(fd);
        }
        EXPECT_ALIVE("RST mid-body");
    }
    // Client sends a request then closes without reading the response.
    {
        int fd = connectLocal();
        if (fd >= 0) {
            sendAll(fd, "GET / HTTP/1.1\r\nHost: localhost\r\n\r\n");
            linger lg{1, 0};
            ::setsockopt(fd, SOL_SOCKET, SO_LINGER, &lg, sizeof lg);
            ::close(fd);
        }
        EXPECT_ALIVE("client closing before reading response");
    }
    // Stalled client: partial request held open -> 408 after ~5 s.
    {
        int fd = connectLocal(10);
        if (fd >= 0) {
            sendAll(fd, "POST /eval HTTP/1.1\r\nHost: localhost\r\nContent-Length: 10\r\n\r\n1+");
            Response r = parse(readAll(fd));
            ::close(fd);
            EXPECT_STATUS("stalled mid-body", r, 408);
        }
        fd = connectLocal(10);
        if (fd >= 0) {
            sendAll(fd, "GET / HTTP/1.1\r\nHost: loc");
            Response r = parse(readAll(fd));
            ::close(fd);
            EXPECT_STATUS("stalled mid-headers", r, 408);
        }
    }
    // Stalled client that sends nothing: closed without a response.
    {
        int fd = connectLocal(10);
        if (fd >= 0) {
            std::string got = readAll(fd);
            ::close(fd);
            CHECK(got.empty(), "silent client should get no response, got \"" + printable(got) + "\"");
        }
    }
    // Bare LF line endings must not crash it either (any status is acceptable).
    {
        (void)raw("GET / HTTP/1.1\nHost: localhost\n\n");
        EXPECT_ALIVE("bare-LF request");
    }
    // Pipelined second request in the same connection is ignored (one request per connection).
    {
        Response r = raw("POST /eval HTTP/1.1\r\nHost: localhost\r\nContent-Length: 3\r\n\r\n1+1"
                         "POST /eval HTTP/1.1\r\nHost: localhost\r\nContent-Length: 3\r\n\r\n2+2");
        report(r.ok && r.status == 200 && r.body == "2", __LINE__,
               "pipelined requests: expected only first answered, got " + describe(r));
    }
    EXPECT_ALIVE("all robustness tests");
}

// True if s is well-formed UTF-8 (no overlongs, surrogates or values > U+10FFFF).
bool validUtf8(const std::string& s) {
    size_t i = 0;
    while (i < s.size()) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        size_t len = 0;
        unsigned cp = 0;
        if (c < 0x80) { ++i; continue; }
        if (c >= 0xC2 && c <= 0xDF) { len = 2; cp = c & 0x1F; }
        else if (c >= 0xE0 && c <= 0xEF) { len = 3; cp = c & 0x0F; }
        else if (c >= 0xF0 && c <= 0xF4) { len = 4; cp = c & 0x07; }
        else return false;
        if (i + len > s.size()) return false;
        for (size_t k = 1; k < len; ++k) {
            unsigned char cc = static_cast<unsigned char>(s[i + k]);
            if ((cc & 0xC0) != 0x80) return false;
            cp = (cp << 6) | (cc & 0x3F);
        }
        if ((len == 3 && (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF))) ||
            (len == 4 && (cp < 0x10000 || cp > 0x10FFFF)))
            return false;
        i += len;
    }
    return true;
}

bool contains(const std::string& hay, const std::string& needle) {
    return hay.find(needle) != std::string::npos;
}

// The page rewords the parser's nesting-depth error for display (JS friendlyError).
// No JS engine here, so check the served page for stable pieces of that code.
void testFriendlyNestingPage() {
    Response r = raw("GET / HTTP/1.1\r\nHost: localhost\r\n\r\n");
    EXPECT_STATUS("GET / (friendly nesting)", r, 200);
    const std::string& page = r.body;

    CHECK(contains(page, "function friendlyError"), "page should define friendlyError");
    CHECK(contains(page, "friendlyError("), "page should call friendlyError");
    CHECK(contains(page, "Error: Expression nested too deeply"),
          "page should detect the \"Error: Expression nested too deeply\" prefix");
    CHECK(contains(page, "Too deeply nested"), "page should contain \"Too deeply nested\"");
    CHECK(contains(page, "at most 256 levels of brackets, signs or ^"),
          "page should contain \"at most 256 levels of brackets, signs or ^\"");
    CHECK(contains(page, "problem near character"), "page should contain \"problem near character\"");
    CHECK(contains(page, "at position"), "page should parse the \"at position N\" suffix");

    // Em dash U+2014 between the two pieces, as raw UTF-8 or as a JS \u2014 escape.
    const std::string utf8Dash = "Too deeply nested \xE2\x80\x94 at most";
    const std::string escDash = "Too deeply nested \\u2014 at most";
    CHECK(contains(page, utf8Dash) || contains(page, escDash),
          "page should put an em dash (U+2014, UTF-8 or \\u2014) between "
          "\"Too deeply nested\" and \"at most\"");
    CHECK(validUtf8(page), "page body should be valid UTF-8");
    CHECK(!contains(page, "\xC3\xA2\xE2\x82\xAC"), "page should not contain mojibake \"\xC3\xA2\xE2\x82\xAC\"");
    const std::string ct = lower(r.headers["content-type"]);
    CHECK(!contains(ct, "charset") || contains(ct, "charset=utf-8"),
          "GET / charset should be utf-8, got \"" + r.headers["content-type"] + "\"");
    CHECK(contains(lower(page), "<meta charset=\"utf-8\">"), "page should declare <meta charset=\"utf-8\">");

    // Results are written as text, never parsed as HTML; raw message goes in the tooltip.
    CHECK(contains(page, "resultEl.textContent ="), "result should be set via textContent");
    CHECK(!contains(page, "innerHTML"), "page should not use innerHTML");
    CHECK(!contains(page, "outerHTML") && !contains(page, "insertAdjacentHTML") &&
              !contains(page, "document.write"),
          "page should not use other HTML-injection APIs");
    CHECK(contains(page, ".title"), "page should set the result's title tooltip");
}

// The server's /eval contract for nesting errors is unchanged by the page work.
void testNestingEvalContract() {
    auto rep = [](const std::string& s, size_t n) {
        std::string out;
        for (size_t i = 0; i < n; ++i) out += s;
        return out;
    };
    const std::string parens257 = rep("(", 257) + "1" + rep(")", 257);
    const std::string minus257 = rep("-", 257) + "1";
    const std::string power257 = rep("1^", 257) + "1";
    const std::string parens256 = rep("(", 256) + "1" + rep(")", 256);
    CHECK(parens257.size() < 4096 && minus257.size() < 4096 && power257.size() < 4096,
          "257-deep inputs must stay under the 4 KiB body cap");

    EXPECT_EVAL(parens257, "Error: Expression nested too deeply at position 256");
    EXPECT_ALIVE("257 nested parens");
    EXPECT_EVAL(minus257, "Error: Expression nested too deeply at position 256");
    EXPECT_ALIVE("257 leading '-'");
    EXPECT_EVAL(power257, "Error: Expression nested too deeply at position 513");
    EXPECT_ALIVE("257 carets");
    EXPECT_EVAL(parens256, "1");

    Response r = eval(parens257);
    CHECK(r.headers["content-type"] == "text/plain; charset=utf-8",
          "nesting error content-type should be text/plain; charset=utf-8");
    CHECK(r.body.find('\n') == std::string::npos, "nesting error body should have no trailing newline");

    // Far past the limit but still under the body cap: 2000 parens.
    EXPECT_EVAL(rep("(", 2000) + "1" + rep(")", 1999),  // 4000 bytes, under the cap
                "Error: Expression nested too deeply at position 256");
    EXPECT_ALIVE("2000-deep input");
}

void testLoopbackOnly() {
    // Try every non-loopback IPv4 address of this machine: connect must fail.
    ifaddrs* list = nullptr;
    int tried = 0;
    if (::getifaddrs(&list) == 0) {
        for (ifaddrs* a = list; a; a = a->ifa_next) {
            if (!a->ifa_addr || a->ifa_addr->sa_family != AF_INET) continue;
            in_addr_t addr = reinterpret_cast<sockaddr_in*>(a->ifa_addr)->sin_addr.s_addr;
            if ((ntohl(addr) >> 24) == 127) continue;
            ++tried;
            char text[INET_ADDRSTRLEN] = {};
            ::inet_ntop(AF_INET, &addr, text, sizeof text);
            int fd = connectTo(addr, 3);
            CHECK(fd < 0, std::string("server must not accept connections on ") + text);
            if (fd >= 0) ::close(fd);
        }
        ::freeifaddrs(list);
    }
    if (tried == 0) std::cout << "NOTE: no non-loopback IPv4 address found; loopback-only check skipped\n";
    // 127.0.0.2 is loopback but not 127.0.0.1: a 127.0.0.1-only bind refuses it.
    int fd = connectTo(inet_addr("127.0.0.2"), 3);
    CHECK(fd < 0, "server should be bound to 127.0.0.1 exactly, but 127.0.0.2 connected");
    if (fd >= 0) ::close(fd);
}

}  // namespace

int main(int argc, char** argv) {
    std::signal(SIGPIPE, SIG_IGN);
    if (argc > 1) g_port = std::atoi(argv[1]);
    if (g_port <= 0 || g_port > 65535) {
        std::cerr << "usage: test_gui_server [port]\n";
        return 2;
    }
    int probe = connectLocal(2);
    if (probe < 0) {
        std::cerr << "cannot connect to 127.0.0.1:" << g_port << " (" << std::strerror(errno)
                  << "); start the server first\n";
        return 2;
    }
    ::close(probe);

    testPage();
    testRoutingAndMethods();
    testHost();
    testEvalValid();
    testEvalErrors();
    testRobustness();
    testFriendlyNestingPage();
    testNestingEvalContract();
    testLoopbackOnly();
    EXPECT_ALIVE("full suite");

    std::cout << "\n" << g_passed << " passed, " << g_failed << " failed, "
              << (g_passed + g_failed) << " total\n";
    return g_failed == 0 ? 0 : 1;
}
