#include <iostream>
#include <string>
#include <thread>
#include <mutex>
#include <winsock2.h>
#include <ws2tcpip.h>

#include "../Common/Config.h"
#include "../Common/SocketUtils.h"

std::mutex outputMutex;

void PrintLine(const std::string& message) {
    std::lock_guard<std::mutex> lock(outputMutex);
    std::cout << message << std::endl;
}

void PrintError(const char* functionName) {
    PrintLine(
        std::string(functionName) +
        " failed. WSA error: " +
        std::to_string(WSAGetLastError())
    );
}

void ReceiveMessages(SOCKET socket) {
    std::string response;

    while (chat::ReceivePacket(socket, response)) {
        if (response.rfind("USERS|", 0) == 0) {
            std::string userList = response.substr(6);

            if (userList.empty()) {
                PrintLine("Online users: none");
            }
            else {
                PrintLine("Online users: " + userList);
            }
        }
        else if (response.rfind("MESSAGE|", 0) == 0) {
            std::size_t first = response.find('|', 8);

            if (first == std::string::npos) {
                PrintLine("Invalid incoming message");
                continue;
            }

            std::size_t second = response.find('|', first + 1);
            std::size_t third = response.find('|', second + 1);

            if (second == std::string::npos ||
                third == std::string::npos) {
                PrintLine("Invalid incoming message");
                continue;
            }

            std::string id = response.substr(8, first - 8);
            std::string sender = response.substr(
                first + 1,
                second - first - 1
            );

            std::string recipient = response.substr(
                second + 1,
                third - second - 1
            );

            std::string text = response.substr(third + 1);

            try {
                std::stoull(id);
            }
            catch (...) {
                PrintLine("Invalid message ID");
                continue;
            }

            PrintLine(
                "[Message #" + id + "] "
                + sender + " -> " + recipient + ": " + text
            );
        }
        else if (response.rfind("OK|SEND|", 0) == 0) {
            PrintLine(
                "[Server] Message sent. ID: " + response.substr(8)
            );
        }
        else if (response.rfind("OK|", 0) == 0) {
            PrintLine("[Server] " + response.substr(3));
        }
        else if (response.rfind("ERROR|", 0) == 0) {
            std::size_t separator = response.find('|', 6);

            if (separator == std::string::npos) {
                PrintLine("[Error] " + response.substr(6));
            }
            else {
                std::string code = response.substr(
                    6,
                    separator - 6
                );

                std::string description = response.substr(
                    separator + 1
                );

                PrintLine("[Error " + code + "] " + description);
            }
        }
        else {
            PrintLine("Unknown server response: " + response);
        }
    }

    PrintLine("Server connection closed");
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

    std::string username;

    std::cout << "Enter username: ";
    std::getline(std::cin, username);

    if (!std::cin || !chat::SendPacket(
        clientSocket,
        "LOGIN|" + username
    )) {
        std::cerr << "Failed to send login request" << std::endl;
        closesocket(clientSocket);
        WSACleanup();
        return 1;
    }

    std::string response;

    if (!chat::ReceivePacket(clientSocket, response)) {
        std::cerr << "Failed to receive login response" << std::endl;
        closesocket(clientSocket);
        WSACleanup();
        return 1;
    }

    if (response.rfind("OK|LOGIN|", 0) != 0) {
        std::size_t separator = response.find('|', 6);

        if (response.rfind("ERROR|", 0) == 0 &&
            separator != std::string::npos) {
            std::cerr << response.substr(separator + 1) << std::endl;
        }
        else {
            std::cerr << response << std::endl;
        }

        closesocket(clientSocket);
        WSACleanup();
        return 1;
    }

    std::cout << response.substr(9) << std::endl;

    std::cout << response.substr(3) << std::endl;

    std::thread receiverThread(
        ReceiveMessages,
        clientSocket
    );

    std::cout << "Commands:" << std::endl;
    std::cout << "/users" << std::endl;
    std::cout << "/send username message" << std::endl;
    std::cout << "/quit" << std::endl;

    std::string input;

    while (true) {
        std::cout << "> ";
        std::getline(std::cin, input);

        if (!std::cin || input == "/quit") {
            if (!chat::SendPacket(clientSocket, "LOGOUT")) {
                PrintError("SendPacket");
                shutdown(clientSocket, SD_BOTH);
            }

            break;
        }

        if (input == "/users") {
            if (!chat::SendPacket(clientSocket, "LIST_USERS")) {
                PrintError("SendPacket");
                break;
            }

            continue;
        }

        if (input.rfind("/send ", 0) == 0) {
            std::string content = input.substr(6);

            std::size_t separator = content.find(' ');

            if (separator == std::string::npos ||
                separator == 0 ||
                separator + 1 >= content.size()) {
                PrintLine("Usage: /send username message");
                continue;
            }

            std::string recipient = content.substr(0, separator);
            std::string message = content.substr(separator + 1);

            if (!chat::SendPacket(
                clientSocket,
                "SEND|" + recipient + "|" + message
            )) {
                PrintError("SendPacket");
                break;
            }

            continue;
        }

        PrintLine("Unknown command. Use /users, /send or /quit");
    }

    receiverThread.join();

    closesocket(clientSocket);
    WSACleanup();

    std::cout << "Connection closed" << std::endl;

    return 0;
}