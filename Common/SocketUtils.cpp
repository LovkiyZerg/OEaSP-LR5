#include "SocketUtils.h"

namespace chat {

    bool InitializeWinsock(std::string& errorMessage) {
        WSADATA wsaData{};

        int result = WSAStartup(MAKEWORD(2, 2), &wsaData);

        if (result != 0) {
            errorMessage = "WSAStartup failed: "
                + std::to_string(result);
            return false;
        }

        return true;
    }

    bool SendAll(SOCKET socket, const char* data, int size) {
        int totalSent = 0;

        while (totalSent < size) {
            int sent = send(
                socket,
                data + totalSent,
                size - totalSent,
                0
            );

            if (sent <= 0) {
                return false;
            }

            totalSent += sent;
        }

        return true;
    }

    bool ReceiveExact(SOCKET socket, char* buffer, int size) {
        int totalReceived = 0;

        while (totalReceived < size) {
            int received = recv(
                socket,
                buffer + totalReceived,
                size - totalReceived,
                0
            );

            if (received <= 0) {
                return false;
            }

            totalReceived += received;
        }

        return true;
    }

}