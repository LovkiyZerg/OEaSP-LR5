#include <iostream>
#include <string>
#include <thread>
#include <mutex>
#include <winsock2.h>
#include <ws2tcpip.h>

#include "../Common/Config.h"
#include "../Common/SocketUtils.h"

std::mutex consoleMutex;

void PrintError(const char* functionName) {
    std::lock_guard<std::mutex> lock(consoleMutex);

    std::cerr << functionName
        << " failed. WSA error: "
        << WSAGetLastError() << std::endl;
}

void HandleClient(SOCKET clientSocket) {
    {
        std::lock_guard<std::mutex> lock(consoleMutex);
        std::cout << "Client handler started" << std::endl;
    }

    while (true) {
        std::string request;

        if (!chat::ReceivePacket(clientSocket, request)) {
            break;
        }

        {
            std::lock_guard<std::mutex> lock(consoleMutex);
            std::cout << "Received: " << request << std::endl;
        }

        std::string response = "Server received: " + request;

        if (!chat::SendPacket(clientSocket, response)) {
            PrintError("SendPacket");
            break;
        }
    }

    closesocket(clientSocket);

    {
        std::lock_guard<std::mutex> lock(consoleMutex);
        std::cout << "Client disconnected" << std::endl;
    }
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

    while (true) {
        SOCKET clientSocket = accept(
            serverSocket,
            nullptr,
            nullptr
        );

        if (clientSocket == INVALID_SOCKET) {
            PrintError("accept");
            break;
        }

        std::cout << "New client connected" << std::endl;

        std::thread clientThread(
            HandleClient,
            clientSocket
        );

        clientThread.detach();
    }

    closesocket(serverSocket);
    WSACleanup();

    return 0;
}