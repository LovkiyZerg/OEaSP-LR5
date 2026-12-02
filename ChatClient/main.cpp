#include <iostream>
#include <string>
#include <winsock2.h>
#include <ws2tcpip.h>

#include "../Common/Config.h"
#include "../Common/SocketUtils.h"

void PrintError(const char* functionName) {
    std::cerr << functionName
        << " failed. WSA error: "
        << WSAGetLastError() << std::endl;
}

int main() {
    std::string error;

    if (!chat::InitializeWinsock(error)) {
        std::cerr << error << std::endl;
        return 1;
    }

    SOCKET clientSocket = socket(
        AF_INET,
        SOCK_STREAM,
        IPPROTO_TCP
    );

    if (clientSocket == INVALID_SOCKET) {
        PrintError("socket");
        WSACleanup();
        return 1;
    }

    sockaddr_in serverAddress{};
    serverAddress.sin_family = AF_INET;
    serverAddress.sin_port = htons(chat::kDefaultPort);

    if (InetPtonA(
        AF_INET,
        chat::kDefaultHost,
        &serverAddress.sin_addr
    ) != 1) {
        std::cerr << "Invalid server IP address" << std::endl;
        closesocket(clientSocket);
        WSACleanup();
        return 1;
    }

    std::cout << "Connecting to server..." << std::endl;

    if (connect(
        clientSocket,
        reinterpret_cast<sockaddr*>(&serverAddress),
        sizeof(serverAddress)
    ) == SOCKET_ERROR) {
        PrintError("connect");
        closesocket(clientSocket);
        WSACleanup();
        return 1;
    }

    std::cout << "Connected to server" << std::endl;

    std::string message;

    std::cout << "Enter message: ";
    std::getline(std::cin, message);

    if (!chat::SendPacket(clientSocket, message)) {
        PrintError("SendPacket");
        closesocket(clientSocket);
        WSACleanup();
        return 1;
    }

    std::cout << "Message sent" << std::endl;

    std::string response;

    if (!chat::ReceivePacket(clientSocket, response)) {
        PrintError("ReceivePacket");
    }
    else {
        std::cout << "Server response: "
            << response << std::endl;
    }

    closesocket(clientSocket);
    WSACleanup();

    std::cout << "Connection closed" << std::endl;

    return 0;
}