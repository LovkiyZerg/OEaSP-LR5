#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <winsock2.h>
#include <string>

namespace chat {

    bool InitializeWinsock(std::string& errorMessage);

    bool SendAll(SOCKET socket, const char* data, int size);

    bool ReceiveExact(SOCKET socket, char* buffer, int size);

    bool SendPacket(SOCKET socket, const std::string& payload);

    bool ReceivePacket(SOCKET socket, std::string& payload);

}