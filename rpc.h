#pragma once

#include <iostream>
#include <stdlib.h>

enum StatPacketType {
    STAT_PACKET_INT_TYPE    = 0,
    STAT_PACKET_FLOAT_TYPE  = 1,
    STAT_PACKET_UNKNOWN     = 2,
    STAT_PACKET_ACHIEVEMENT = 3,
    STAT_PACKET_REQUEST_DB  = 4,
    STAT_PACKET_KEEPALIVE   = 5
};

struct StatPacket {
    char name[64];
    char type;
    unsigned char data[4];
};

struct NamePacket {
    char name[128];
};


#ifdef WIN32
#include <Windows.h>

HANDLE  gameHandle {INVALID_HANDLE_VALUE};
bool    isPipingHot = false;


void rpcInit() {
    
}

bool startRPC() {
    wchar_t name[] = TEXT("\\\\.\\pipe\\selacostats");
    isPipingHot = false;

    while(gameHandle == INVALID_HANDLE_VALUE) {

        gameHandle = CreateNamedPipeW(name,
            PIPE_ACCESS_DUPLEX,
            PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_NOWAIT,
            PIPE_UNLIMITED_INSTANCES,
            4096,
            4096,
            400,
            NULL
        );
            

        if (gameHandle == INVALID_HANDLE_VALUE) {
            auto lastError = GetLastError();
            if (lastError == ERROR_FILE_NOT_FOUND) {
                return false;
            } else if (lastError == ERROR_PIPE_BUSY) {
                if (!WaitNamedPipeW(name, 500)) return false;
            }
        }
    }

    isPipingHot = gameHandle != INVALID_HANDLE_VALUE;
    return isPipingHot;
}

void stopRPC() {
    CloseHandle(gameHandle);
    isPipingHot = false;
    gameHandle = INVALID_HANDLE_VALUE;
}

bool isRPCRunning() {
    return isPipingHot;
}

bool isRPCConnected() {
    return gameHandle != INVALID_HANDLE_VALUE;
}

void rpcTimeoutClient() {
    // Do nothing yet
}

bool rpcWaitForConnection() {
    return ConnectNamedPipe(gameHandle, NULL) ? TRUE : (GetLastError() == ERROR_PIPE_CONNECTED);
}

// Write size bytes or return false
bool writeRPC(const void* data, size_t size) {
    if (!size || !isRPCConnected() || data == nullptr) return false;

    DWORD bytes = (DWORD)size;
    DWORD numWritten = 0;
    
    return WriteFile(gameHandle, data, bytes, &numWritten, nullptr) && numWritten == size;
}

// Read size bytes or return false
bool readRPC(void* data, size_t size) {
    if (data == nullptr || size == 0 || !isRPCConnected()) return false;

    DWORD avail = 0;
    DWORD readSize = (DWORD)size;

    if (PeekNamedPipe(gameHandle, nullptr, 0, nullptr, &avail, nullptr)) {
        if (avail >= readSize) {
            DWORD numRead = 0;

            if (ReadFile(gameHandle, data, readSize, &numRead, nullptr)) {
                return true;
            }
            else stopRPC();
        }
    }
    else stopRPC();

    return false;
}

// Consume until the end of the pipe is reached
void clearRPC() {
    if (!isRPCConnected()) return;

    DWORD avail = 0;
    if (PeekNamedPipe(gameHandle, nullptr, 0, nullptr, &avail, nullptr)) {
        char dump[128];

        while (avail > 0) {
            DWORD numRead = 0;
            if (ReadFile(gameHandle, dump, min(avail, (DWORD)128), &numRead, nullptr)) {
                avail -= numRead;
            }
            else {
                stopRPC();
                return;
            }
        }
    }
}

bool checkRPCClient() {
    return isRPCConnected() && ConnectNamedPipe(gameHandle, NULL) ? TRUE : (GetLastError() == ERROR_PIPE_CONNECTED);
}

#endif // WIN32


#ifdef __linux__

#include <unistd.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <sys/un.h>

const std::string OUT_FILENAME = "selacoStat1";
std::string OUT_PIPE = "/tmp/" + OUT_FILENAME;

int sock = -1;
int client_fd = -1;
int outputFile = -1;
int inputFile = -1;


bool clearRPC() ;

void rpcInit() {
    char *tmpDir = std::getenv("TMPDIR");
    if(tmpDir != NULL) {
        OUT_PIPE = std::string(tmpDir) + OUT_FILENAME;
    }

    unlink(OUT_PIPE.c_str());

    std::cout << "Using pipe: " << OUT_PIPE << "\n";
}

bool isRPCConnected() {
    return sock >= 0;
}

bool checkRPCClient() {
    return sock >= 0 && client_fd >= 0;
}

void rpcTimeoutClient() {
    close(client_fd);
    client_fd = -1;
}

bool startRPC() {
    if(sock < 0) {
        sock = socket(AF_LOCAL, SOCK_STREAM | SOCK_NONBLOCK, 0);
        if(sock < 0) {
            std::cout << "Could not start RPC: " << strerror(errno) << "\n";
            return false;
        }

        int one = 1;
        if (setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, (char*)&one, sizeof(one)) < 0)
            std::cout << "No-reuse.\n";

        bool bindSuccess = false;

        unlink(OUT_PIPE.c_str());

        struct sockaddr_un saddr;
        memset(&saddr, 0, sizeof(saddr));
        saddr.sun_family = AF_LOCAL;
        strncpy(saddr.sun_path, OUT_PIPE.c_str(), sizeof(saddr.sun_path) - 1);

        if(bind(sock, (struct sockaddr *) &saddr, sizeof(saddr)) < 0) {
            close(sock);
            sock = -1;
            std::cout << "Could not start RPC  -  " << strerror(errno) << "\n";
            return false;
        }

        if(listen(sock, 2) < 0) {
            std::cout << "Could not start listening on RPC: " << strerror(errno) << "\n";
            return false;
        }

        return true;
    }

    if(listen(sock, 2) < 0) {
        std::cout << "Could not start listening on RPC: " << strerror(errno) << "\n";
        return false;
    }

    return true;
}


void stopRPC() {
    close(client_fd);
    if(close(sock) < 0) {
        std::cout << strerror(errno) << "\n";
    }
    
    sock = -1;
    client_fd = -1;

    unlink(OUT_PIPE.c_str());
}

// Gobble up everything in the file if anything exists
// returns true if it read anything
bool clearRPC() {
    if(!isRPCConnected()) return false;

    ssize_t total = 0;
    char b = '\0';
    auto ret = read(inputFile, &b, 1);
    while(ret == 1) {
        ret = read(inputFile, &b, 1);
        if(ret < 0) {
            std::cout << "Failed to read from RPC: " << strerror(errno) << "\n";
            
            // Reset read part of RPC
            close(inputFile);
            inputFile = -1;

            return false;
        }
        total += ret;
    }

    return total > 0;
}

bool readRPC(void* data, size_t size) {
    if (data == nullptr || size == 0 || !isRPCConnected()) return false;

    auto ret = read(client_fd, data, size);
    if(ret < 0) {
        if(errno != EAGAIN) {   // EAGAIN means we aren't ready to read yet, but not that there is no file
            std::cout << "Failed to read from RPC: " << strerror(errno) << "\n";
        
            // Reset client part of RPC
            close(client_fd);
            client_fd = -1;
        }

        return false;
    }

    return ret == size;
}


bool writeRPC(const void* data, size_t size) {
    if (!size || !isRPCConnected() || data == nullptr) return false;

    auto ret = write(client_fd, data, size);
    if(ret < 0) {
        std::cout << "Failed to write to RPC: " << strerror(errno) << "\n";
        close(client_fd);
        client_fd = -1;
    }

    return ret == size;
}


bool rpcWaitForConnection() {
    struct sockaddr_in clientAddress;
    socklen_t caSize = sizeof(clientAddress);

    client_fd = accept(sock, (struct sockaddr*) &clientAddress, &caSize);   // Accept new connections
    if (client_fd < 0) {
        if(errno != EAGAIN) {
            std::cout << "Failed to wait for RPC: " << strerror(errno) << "\n";
            close(sock);
            sock = -1;
        }
        return false;
    }
    // Attempt to set non-blocking
    int flags = fcntl(client_fd, F_GETFL, 0);
    fcntl(client_fd, F_SETFL, flags | O_NONBLOCK);

    return isRPCConnected();
}


#endif