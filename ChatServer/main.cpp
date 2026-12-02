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

    SOCKET serverSocket = socket(
        AF_INET,
        SOCK_STREAM,
        IPPROTO_TCP
    );

    if (serverSocket == INVALID_SOCKET) {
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
        closesocket(serverSocket);
        WSACleanup();
        return 1;
    }

    if (bind(
        serverSocket,
        reinterpret_cast<sockaddr*>(&serverAddress),
        sizeof(serverAddress)
    ) == SOCKET_ERROR) {
        PrintError("bind");
        closesocket(serverSocket);
        WSACleanup();
        return 1;
    }

    if (listen(serverSocket, SOMAXCONN) == SOCKET_ERROR) {
        PrintError("listen");
        closesocket(serverSocket);
        WSACleanup();
        return 1;
    }

    std::cout << "Server is listening on "
        << chat::kDefaultHost << ":"
        << chat::kDefaultPort << std::endl;

    sockaddr_in clientAddress{};
    int clientAddressLength = sizeof(clientAddress);

    SOCKET clientSocket = accept(
        serverSocket,
        reinterpret_cast<sockaddr*>(&clientAddress),
        &clientAddressLength
    );

    if (clientSocket == INVALID_SOCKET) {
        PrintError("accept");
        closesocket(serverSocket);
        WSACleanup();
        return 1;
    }

    char clientIP[INET_ADDRSTRLEN]{};

    InetNtopA(
        AF_INET,
        &clientAddress.sin_addr,
        clientIP,
        sizeof(clientIP)
    );

    std::cout << "Client connected: "
        << clientIP << ":"
        << ntohs(clientAddress.sin_port) << std::endl;

    std::string request;

    if (!chat::ReceivePacket(clientSocket, request)) {
        std::cerr << "Failed to receive message" << std::endl;
    }
    else {
        std::cout << "Received: " << request << std::endl;

        std::string response = "Server received: " + request;

        if (chat::SendPacket(clientSocket, response)) {
            std::cout << "Response sent" << std::endl;
        }
        else {
            PrintError("SendPacket");
        }
    }

    closesocket(clientSocket);
    closesocket(serverSocket);
    WSACleanup();

    std::cout << "Server stopped" << std::endl;

    return 0;
}