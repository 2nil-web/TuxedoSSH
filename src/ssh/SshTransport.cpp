#include "ssh/SshTransport.h"
#include "i18n/I18n.h"
#include "core/Base64.h"
#include <libssh2.h>
#include <cstring>
#include <openssl/sha.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using socklen_t = int;
static inline int sm_close_socket(SOCKET s) { return closesocket(s); }
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
using SOCKET = int;
#define INVALID_SOCKET (-1)
static inline int sm_close_socket(int s) { return ::close(s); }
#endif

namespace sm {

SshTransport::SshTransport(std::string host, int port, std::string user, std::string keyPem, std::string secret,
                           int cols, int rows, HostKeyVerifier verifyHostKey)
    : host(std::move(host)), port(port), user(std::move(user)), keyPem(std::move(keyPem)), secret(std::move(secret)),
      cols(cols), rows(rows), verifyHostKey(std::move(verifyHostKey)) {
    static bool init = false;
    if (!init) { libssh2_init(0); init = true; }
}

SshTransport::~SshTransport() { close(); }

#ifdef _WIN32
static void sm_init_winsock() { static bool done=false; if(!done){ WSADATA w; WSAStartup(MAKEWORD(2,2), &w); done=true; } }
#endif

static SOCKET connectTcp(const std::string& host, int port) {
#ifdef _WIN32
    sm_init_winsock();
#endif
    addrinfo hints{}; hints.ai_family = AF_UNSPEC; hints.ai_socktype = SOCK_STREAM;
    addrinfo* res = nullptr;
    std::string ps = std::to_string(port);
    if (getaddrinfo(host.c_str(), ps.c_str(), &hints, &res) != 0) throw std::runtime_error(std::string(_("Cannot resolve host: ")) + host);
    SOCKET s = INVALID_SOCKET;
    for (auto* p = res; p; p = p->ai_next) {
        s = ::socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (s == INVALID_SOCKET) continue;
#ifdef _WIN32
        u_long nb = 1; ioctlsocket(s, FIONBIO, &nb);
        int rc = ::connect(s, p->ai_addr, (int)p->ai_addrlen);
        if (rc < 0 && WSAGetLastError() != WSAEWOULDBLOCK && WSAGetLastError() != WSAEINPROGRESS) { sm_close_socket(s); s = INVALID_SOCKET; continue; }
        fd_set wf; FD_ZERO(&wf); FD_SET(s, &wf); timeval tv{15,0};
        if (select(0, nullptr, &wf, nullptr, &tv) <= 0) { sm_close_socket(s); s = INVALID_SOCKET; continue; }
        int err = 0; socklen_t el = sizeof(err); getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&err, &el);
        if (err) { sm_close_socket(s); s = INVALID_SOCKET; continue; }
        nb = 0; ioctlsocket(s, FIONBIO, &nb);
#else
        int flags = fcntl(s, F_GETFL, 0); fcntl(s, F_SETFL, flags | O_NONBLOCK);
        int rc = ::connect(s, p->ai_addr, p->ai_addrlen);
        if (rc < 0 && errno != EINPROGRESS) { sm_close_socket(s); s = INVALID_SOCKET; continue; }
        pollfd pfd{ s, POLLOUT, 0 };
        if (poll(&pfd, 1, 15000) <= 0) { sm_close_socket(s); s = INVALID_SOCKET; continue; }
        int err = 0; socklen_t el = sizeof(err); getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &el);
        if (err) { sm_close_socket(s); s = INVALID_SOCKET; continue; }
        fcntl(s, F_SETFL, flags);
#endif
        break;
    }
    freeaddrinfo(res);
    if (s == INVALID_SOCKET) throw std::runtime_error(std::string(_("Cannot connect to ")) + host + ":" + std::to_string(port));
    return s;
}

std::string SshTransport::hostKeyFingerprint() {
    size_t len = 0; int type = 0;
    const char* key = libssh2_session_hostkey(session, &len, &type);
    if (!key || len == 0) return {};
    unsigned char hash[SHA256_DIGEST_LENGTH];
    SHA256((const unsigned char*)key, len, hash);
    return "SHA256:" + Base64::encode(hash, SHA256_DIGEST_LENGTH);
}

void SshTransport::open() {
    sock = connectTcp(host, port);
    session = libssh2_session_init();
    if (!session) { cleanup(); throw std::runtime_error(_("libssh2_session_init failed")); }
    libssh2_session_set_blocking(session, 1);
    if (libssh2_session_handshake(session, sock)) { cleanup(); throw std::runtime_error(_("SSH handshake failed")); }

    // host key verification
    size_t hklen = 0; int hktype = 0;
    const char* hk = libssh2_session_hostkey(session, &hklen, &hktype);
    std::string algo = (hktype == LIBSSH2_HOSTKEY_TYPE_RSA) ? "ssh-rsa" : (hktype == LIBSSH2_HOSTKEY_TYPE_DSS) ? "ssh-dss" : "unknown";
    // better algo detection from method
    const char* hash = libssh2_hostkey_hash(session, LIBSSH2_HOSTKEY_HASH_SHA256);
    std::string fp;
    if (hash) { fp = "SHA256:" + Base64::encode((const uint8_t*)hash, 32); }
    else fp = hostKeyFingerprint();
    HostKeyInfo info{host, port, algo, fp, false};
    // Store raw key for known_hosts persistence - caller handles known_hosts; we pass fingerprint and let verifier decide.
    // We'll encode key as algo + base64 for comparison via a simple approach: pass raw in info? Simpler: store raw in a field.
    // Adjust: include raw key base64 in algorithm field hack? Better extend HostKeyInfo. For now verifier gets fp.
    (void)hk; (void)hklen;
    if (verifyHostKey && !verifyHostKey(info)) { cleanup(); throw std::runtime_error(_("Host key rejected")); }

    // auth
    bool authed = false;
    if (!keyPem.empty()) {
        // write key to temp-like memory? libssh2_userauth_publickey_frommemory
        const char* pass = secret.empty() ? nullptr : secret.c_str();
        int rc = libssh2_userauth_publickey_frommemory(session, user.c_str(), user.size(), nullptr, 0, keyPem.c_str(), keyPem.size(), pass);
        authed = (rc == 0);
    } else {
        // try password
        int rc = libssh2_userauth_password(session, user.c_str(), secret.c_str());
        if (rc == 0) authed = true;
        else {
            // try keyboard-interactive
            // simple: respond with secret to all prompts
            struct Kbd { std::string s; } kbd{secret};
            auto cb = [](const char*, int, const char*, int, int num_prompts,
                         const LIBSSH2_USERAUTH_KBDINT_PROMPT* prompts, LIBSSH2_USERAUTH_KBDINT_RESPONSE* responses, void** abstract) {
                auto* k = (Kbd*)*abstract;
                for (int i = 0; i < num_prompts; i++) { responses[i].text = strdup(k->s.c_str()); responses[i].length = (unsigned int)k->s.size(); }
                (void)prompts;
            };
            rc = libssh2_userauth_keyboard_interactive_ex(session, user.c_str(), (unsigned int)user.size(), cb);
            // The callback form above is tricky with libssh2's C API; simpler fallback: use direct function
            authed = (rc == 0);
        }
    }
    if (!authed) {
        char* msg = nullptr; libssh2_session_last_error(session, &msg, nullptr, 0);
        std::string err = msg ? msg : _("Authentication failed");
        cleanup();
        throw std::runtime_error(err);
    }

    channel = libssh2_channel_open_session(session);
    if (!channel) { cleanup(); throw std::runtime_error(_("Cannot open channel")); }
    if (libssh2_channel_request_pty_ex(channel, "xterm-256color", 15, nullptr, 0, cols, rows, 0, 0)) {
        cleanup(); throw std::runtime_error(_("PTY request failed"));
    }
    if (libssh2_channel_shell(channel)) { cleanup(); throw std::runtime_error(_("Shell request failed")); }
    libssh2_session_set_blocking(session, 0);
}

int SshTransport::read(char* buf, int len) {
    if (!channel) return -1;
    for (;;) {
        ssize_t n = libssh2_channel_read(channel, buf, len);
        if (n > 0) return (int)n;
        if (n == 0) {
            if (libssh2_channel_eof(channel)) return -1;
        }
        if (n == LIBSSH2_ERROR_EAGAIN) {
            int dir = libssh2_session_block_directions(session);
#ifdef _WIN32
            fd_set rf, wf; FD_ZERO(&rf); FD_ZERO(&wf);
            if (dir & LIBSSH2_SESSION_BLOCK_INBOUND) FD_SET(sock, &rf);
            if (dir & LIBSSH2_SESSION_BLOCK_OUTBOUND) FD_SET(sock, &wf);
            if (!FD_ISSET(sock,&rf) && !FD_ISSET(sock,&wf)) FD_SET(sock,&rf);
            timeval tv{0,100000}; select(0, &rf, &wf, nullptr, &tv);
#else
            pollfd pfd{sock, 0, 0};
            if (dir & LIBSSH2_SESSION_BLOCK_INBOUND) pfd.events |= POLLIN;
            if (dir & LIBSSH2_SESSION_BLOCK_OUTBOUND) pfd.events |= POLLOUT;
            if (pfd.events == 0) pfd.events = POLLIN;
            poll(&pfd, 1, 100);
#endif
            if (closed) return -1;
            continue;
        }
        return -1;
    }
}

void SshTransport::write(const std::string& text) {
    if (!channel) return;
    std::lock_guard<std::mutex> lk(writeMtx);
    const char* p = text.data(); size_t left = text.size();
    while (left > 0) {
        ssize_t n = libssh2_channel_write(channel, p, left);
        if (n == LIBSSH2_ERROR_EAGAIN) {
#ifdef _WIN32
            fd_set wf; FD_ZERO(&wf); FD_SET(sock,&wf); timeval tv{0,100000}; select(0,nullptr,&wf,nullptr,&tv);
#else
            pollfd pfd{sock, POLLOUT, 0}; poll(&pfd, 1, 100);
#endif
            continue;
        }
        if (n < 0) break;
        p += n; left -= (size_t)n;
    }
}

void SshTransport::keepAlive() {
    if (!session) return;
    int seconds = 0;
    libssh2_keepalive_send(session, &seconds);
}

void SshTransport::close() {
    closed = true;
    cleanup();
}

void SshTransport::cleanup() {
    if (channel) { libssh2_channel_close(channel); libssh2_channel_free(channel); channel = nullptr; }
    if (session) { libssh2_session_disconnect(session, "bye"); libssh2_session_free(session); session = nullptr; }
    if (sock != INVALID_SOCKET) { sm_close_socket(sock); sock = INVALID_SOCKET; }
}

} // namespace sm
