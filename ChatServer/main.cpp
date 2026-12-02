#include <iostream>
#include <string>
#include <thread>
#include <mutex>
#include <unordered_map>
#include <algorithm>
#include <cctype>
#include <winsock2.h>
#include <ws2tcpip.h>

#include "../Common/Config.h"
#include "../Common/SocketUtils.h"

std::mutex consoleMutex;
std::mutex usersMutex;
std::unordered_map<std::string, SOCKET> users;

void PrintError(const char* functionName) {
    std::lock_guard<std::mutex> lock(consoleMutex);

    std::cerr << functionName
        << " failed. WSA error: "
        << WSAGetLastError() << std::endl;
}

bool IsValidUsername(const std::string& username) {
    if (username.empty() || username.size() > 20) {
        return false;
    }

    return std::all_of(
        username.begin(),
        username.end(),
        [](unsigned char ch) {
            return std::isalnum(ch) || ch == '_' || ch == '-';
        }
    );
}

void HandleClient(SOCKET clientSocket) {
    std::string loginRequest;

    if (!chat::ReceivePacket(clientSocket, loginRequest)) {
        closesocket(clientSocket);
        return;
    }

    const std::string prefix = "LOGIN|";

    if (loginRequest.rfind(prefix, 0) != 0) {
        chat::SendPacket(clientSocket, "ERROR|Login required");
        closesocket(clientSocket);
        return;
    }

    std::string username = loginRequest.substr(prefix.size());

    if (!IsValidUsername(username)) {
        chat::SendPacket(
            clientSocket,
            "ERROR|Invalid username"
        );

        closesocket(clientSocket);
        return;
    }

    bool registered = false;

    {
        std::lock_guard<std::mutex> lock(usersMutex);

        if (users.find(username) == users.end()) {
            users.emplace(username, clientSocket);
            registered = true;
        }
    }

    if (!registered) {
        chat::SendPacket(
            clientSocket,
            "ERROR|Username already taken"
        );

        closesocket(clientSocket);
        return;
    }

    if (!chat::SendPacket(
        clientSocket,
        "OK|Welcome, " + username
    )) {
        std::lock_guard<std::mutex> lock(usersMutex);
        users.erase(username);
        closesocket(clientSocket);
        return;
    }

    {
        std::lock_guard<std::mutex> lock(consoleMutex);

        std::cout << "User logged in: "
            << username << std::endl;
    }

    while (true) {
        std::string request;

        if (!chat::ReceivePacket(clientSocket, request)) {
            break;
        }

        {
            std::lock_guard<std::mutex> lock(consoleMutex);

            std::cout << "[" << username << "] "
                << request << std::endl;
        }

        std::string response =
            "Server received from " + username + ": " + request;

        if (!chat::SendPacket(clientSocket, response)) {
            break;
        }
    }

    {
        std::lock_guard<std::mutex> lock(usersMutex);

        auto it = users.find(username);

        if (it != users.end() && it->second == clientSocket) {
            users.erase(it);
        }
    }

    closesocket(clientSocket);

    {
        std::lock_guard<std::mutex> lock(consoleMutex);

        std::cout << "User disconnected: "
            << username << std::endl;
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