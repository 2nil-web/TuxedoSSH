#pragma once
#include <cstdint>
#include <functional>
#include <mutex>
#include <stdexcept>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <sys/types.h>
#include <sys/socket.h>
using SOCKET = int;
#ifndef INVALID_SOCKET
#define INVALID_SOCKET (-1)
#endif
#endif

struct _LIBSSH2_SESSION;
struct _LIBSSH2_CHANNEL;
typedef struct _LIBSSH2_SESSION LIBSSH2_SESSION;
typedef struct _LIBSSH2_CHANNEL LIBSSH2_CHANNEL;

namespace sm {

struct HostKeyInfo { std::string host; int port; std::string algorithm; std::string fingerprint; bool changed; };

class SshTransport {
public:
    using HostKeyVerifier = std::function<bool(const HostKeyInfo&)>;
    SshTransport(std::string host, int port, std::string user, std::string keyPem, std::string secret,
                 int cols, int rows, HostKeyVerifier verifyHostKey);
    ~SshTransport();
    void open();
    int read(char* buf, int len); // -1 eof
    void write(const std::string& text);
    void keepAlive();
    void close();
private:
    std::string host; int port; std::string user; std::string keyPem; std::string secret;
    int cols, rows; HostKeyVerifier verifyHostKey;
    SOCKET sock = INVALID_SOCKET;
    LIBSSH2_SESSION* session = nullptr;
    LIBSSH2_CHANNEL* channel = nullptr;
    std::mutex writeMtx;
    bool closed = false;
    void cleanup();
    std::string hostKeyFingerprint();
};

} // namespace sm
