#pragma once
#define WIN32_LEAN_AND_MEAN
#include <WinSock2.h>
#include <ws2tcpip.h>
#include <atomic>
#include <iostream>
using namespace std;

// Link against Winsock library
#pragma comment(lib, "ws2_32.lib")


// Winsock initializer
struct WinsockInit {
    WinsockInit() {
        WSADATA wsaData;
        if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0)
            throw runtime_error("WSAStartup failed");
    }
    ~WinsockInit() {
        WSACleanup();
    }
};

// TCP Client
class TCPClient{
    SOCKET fd = INVALID_SOCKET;
    bool nodelay;

    public:

    TCPClient(bool enableNodelay = true) : nodelay(enableNodelay){}

    ~TCPClient(){
        if(fd != INVALID_SOCKET) {
            shutdown(fd, SD_BOTH);
            closesocket(fd);
            fd = INVALID_SOCKET;
        }
    }

    void connect(const string& host, int port){

        // Create socket
        fd = socket(AF_INET, SOCK_STREAM, 0);
        if(fd == INVALID_SOCKET) throw runtime_error("socket() failed");

        // Set TCP_NODELAY before connecting
        if(nodelay){
            int flag = 1;
            setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (const char*)& flag, sizeof(flag));
            cout << "[TCPClient] TCP_NODELAY enabled\n";
        }

        // Increase buffer sizes
        int bufSize = 1 << 20;  // 1MB
        setsockopt(fd, SOL_SOCKET, SO_SNDBUF, (const char*)& bufSize, sizeof(bufSize));
        setsockopt(fd, SOL_SOCKET, SO_RCVBUF, (const char*)& bufSize, sizeof(bufSize));

        // Connect to server
        struct sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        inet_pton(AF_INET, host.c_str(), &addr.sin_addr);

        if (::connect(fd, (struct sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) throw runtime_error("connect() failed");
        cout << "[TCPClient] Connected to " << host << ":" << port << "\n";
    }

    int sendMsg(const string& msg) {
        int sent = send(fd, msg.c_str(), (int)msg.size(), 0);
        if (sent == SOCKET_ERROR) throw runtime_error("send() failed");
        return sent;
    }

    string recvMsg(int bufSize = 4096) {
        char buf[4096];
        int n = recv(fd, buf, bufSize - 1, 0);
        if (n <= 0) return "";
        buf[n] = '\0';
        return string(buf, n);
    }

    SOCKET getFd() const { return fd; }
};


// TCP Server
class TCPServer {
    SOCKET serverFd = INVALID_SOCKET;
    SOCKET clientFd = INVALID_SOCKET;
    int port;

public:
    TCPServer(int p) : port(p) {}

    ~TCPServer() {
        if (clientFd != INVALID_SOCKET) closesocket(clientFd);
        if (serverFd != INVALID_SOCKET) closesocket(serverFd);
    }

    void start(atomic<bool>& ready) {
        serverFd = socket(AF_INET, SOCK_STREAM, 0);
        if (serverFd == INVALID_SOCKET) throw runtime_error("socket() failed");

        // SO_REUSEADDR — restart without wait
        int reuse = 1;
        setsockopt(serverFd, SOL_SOCKET, SO_REUSEADDR, (const char*)&reuse, sizeof(reuse));

        struct sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        addr.sin_addr.s_addr = INADDR_ANY;

        if (bind(serverFd, (struct sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) throw runtime_error("bind() failed");

        listen(serverFd, 10);

        ready.store(true);
        cout << "[TCPServer] Listening on port " << port << "\n";

        clientFd = accept(serverFd, nullptr, nullptr);
        if (clientFd == INVALID_SOCKET) throw runtime_error("accept() failed");

        cout << "[TCPServer] Client connected\n";
    }

    string recvMsg() {
        char buf[4096];
        int n = recv(clientFd, buf, sizeof(buf) - 1, 0);
        if (n <= 0) return "";
        buf[n] = '\0';
        return string(buf, n);
    }

    void sendMsg(const string& msg) {
        send(clientFd, msg.c_str(), (int)msg.size(), 0);
    }
};