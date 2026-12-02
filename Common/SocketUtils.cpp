#include "SocketUtils.h"
#include "Config.h"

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

    bool SendPacket(SOCKET socket, const std::string& payload) {
        if (payload.size() > kMaxPayloadSize) {
            return false;
        }

        std::uint32_t size =
            static_cast<std::uint32_t>(payload.size());

        std::uint32_t networkSize = htonl(size);

        if (!SendAll(
            socket,
            reinterpret_cast<const char*>(&networkSize),
            sizeof(networkSize)
        )) {
            return false;
        }

        if (size == 0) {
            return true;
        }

        return SendAll(
            socket,
            payload.data(),
            static_cast<int>(size)
        );
    }

    bool ReceivePacket(SOCKET socket, std::string& payload) {
        std::uint32_t networkSize = 0;

        if (!ReceiveExact(
            socket,
            reinterpret_cast<char*>(&networkSize),
            sizeof(networkSize)
        )) {
            return false;
        }

        std::uint32_t size = ntohl(networkSize);

        if (size > kMaxPayloadSize) {
            return false;
        }

        payload.assign(size, '\0');

        if (size == 0) {
            return true;
        }

        if (!ReceiveExact(
            socket,
            payload.data(),
            static_cast<int>(size)
        )) {
            payload.clear();
            return false;
        }

        return true;
    }

}