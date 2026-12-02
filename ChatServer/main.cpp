#include <iostream>
#include <string>
#include <thread>
#include <mutex>
#include <memory>
#include <vector>
#include <algorithm>
#include <cctype>
#include <unordered_map>
#include <winsock2.h>
#include <ws2tcpip.h>

#include "../Common/Config.h"
#include "../Common/SocketUtils.h"

#include <atomic>
#include "../Common/Protocol.h"

std::atomic<std::uint64_t> nextMessageId{ 1 };

struct ClientSession {
    SOCKET socket;
    std::mutex sendMutex;
    bool active = true;

    explicit ClientSession(SOCKET value) : socket(value) {}
};

std::mutex consoleMutex;
std::mutex usersMutex;

std::unordered_map<std::string, std::shared_ptr<ClientSession>> users;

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

bool SendToSession(
    const std::shared_ptr<ClientSession>& session,
    const std::string& message
) {
    std::lock_guard<std::mutex> lock(session->sendMutex);

    if (!session->active) {
        return false;
    }

    return chat::SendPacket(session->socket, message);
}

void DisconnectUser(
    const std::string& username,
    const std::shared_ptr<ClientSession>& session
) {
    {
        std::lock_guard<std::mutex> lock(usersMutex);

        auto it = users.find(username);

        if (it != users.end() && it->second == session) {
            users.erase(it);
        }
    }

    {
        std::lock_guard<std::mutex> lock(session->sendMutex);

        if (session->active) {
            session->active = false;
            shutdown(session->socket, SD_BOTH);
            closesocket(session->socket);
            session->socket = INVALID_SOCKET;
        }
    }

    {
        std::lock_guard<std::mutex> lock(consoleMutex);

        std::cout << "User disconnected: "
            << username << std::endl;
    }
}

void HandleClient(SOCKET clientSocket) {
    std::string loginRequest;

    if (!chat::ReceivePacket(clientSocket, loginRequest)) {
        closesocket(clientSocket);
        return;
    }

    const std::string loginPrefix = "LOGIN|";

    if (loginRequest.rfind(loginPrefix, 0) != 0) {
        chat::SendPacket(clientSocket, "ERROR|LOGIN_REQUIRED|Login required");
        closesocket(clientSocket);
        return;
    }

    std::string username = loginRequest.substr(loginPrefix.size());

    if (!IsValidUsername(username)) {
        chat::SendPacket(clientSocket, "ERROR|INVALID_USERNAME|Invalid username");
        closesocket(clientSocket);
        return;
    }

    auto session = std::make_shared<ClientSession>(clientSocket);

    bool registered = false;

    {
        std::lock_guard<std::mutex> lock(usersMutex);

        if (users.find(username) == users.end()) {
            users.emplace(username, session);
            registered = true;
        }
    }

    if (!registered) {
        chat::SendPacket(clientSocket, "ERROR|USERNAME_TAKEN|Username already taken");

        closesocket(clientSocket);
        return;
    }

    if (!SendToSession(session, "OK|LOGIN|Welcome, " + username)) {
        DisconnectUser(username, session);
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

        if (request == "LOGOUT") {
            SendToSession(session, "OK|LOGOUT|Logged out");
            break;
        }

        if (request == "LIST_USERS") {
            std::vector<std::string> usernames;

            {
                std::lock_guard<std::mutex> lock(usersMutex);

                for (const auto& user : users) {
                    usernames.push_back(user.first);
                }
            }

            std::sort(usernames.begin(), usernames.end());

            std::string response = "USERS|";

            for (std::size_t i = 0; i < usernames.size(); ++i) {
                if (i > 0) {
                    response += ",";
                }

                response += usernames[i];
            }

            if (!SendToSession(session, response)) {
                break;
            }

            continue;
        }

        const std::string sendPrefix = "SEND|";

        if (request.rfind(sendPrefix, 0) == 0) {
            std::size_t separator = request.find('|', sendPrefix.size());

            if (separator == std::string::npos) {
                SendToSession(
                    session,
                    "ERROR|INVALID_FORMAT|Expected SEND|recipient|text"
                );
                continue;
            }

            std::string recipient = request.substr(
                sendPrefix.size(),
                separator - sendPrefix.size()
            );

            std::string messageText = request.substr(separator + 1);

            if (!IsValidUsername(recipient)) {
                SendToSession(
                    session,
                    "ERROR|INVALID_RECIPIENT|Invalid recipient name"
                );
                continue;
            }

            if (messageText.empty()) {
                SendToSession(
                    session,
                    "ERROR|EMPTY_MESSAGE|Message text is empty"
                );
                continue;
            }

            std::shared_ptr<ClientSession> recipientSession;

            {
                std::lock_guard<std::mutex> lock(usersMutex);

                auto it = users.find(recipient);

                if (it != users.end()) {
                    recipientSession = it->second;
                }
            }

            if (!recipientSession) {
                SendToSession(
                    session,
                    "ERROR|USER_NOT_FOUND|User not found"
                );
                continue;
            }

            chat::Message message;

            message.id = nextMessageId.fetch_add(1);
            message.sender = username;
            message.recipient = recipient;
            message.text = messageText;

            std::string delivery = chat::SerializeMessage(message);

            if (delivery.size() > chat::kMaxPayloadSize) {
                SendToSession(
                    session,
                    "ERROR|MESSAGE_TOO_LARGE|Message exceeds maximum size"
                );
                continue;
            }

            if (!SendToSession(recipientSession, delivery)) {
                DisconnectUser(recipient, recipientSession);

                SendToSession(
                    session,
                    "ERROR|DELIVERY_FAILED|Message delivery failed"
                );

                continue;
            }

            if (!SendToSession(
                session,
                "OK|SEND|" + std::to_string(message.id)
            )) {
                break;
            }

            {
                std::lock_guard<std::mutex> lock(consoleMutex);

                std::cout << "Message #" << message.id
                    << " from " << username
                    << " to " << recipient << std::endl;
            }

            continue;
        }

        SendToSession(
            session,
            "ERROR|UNKNOWN_COMMAND|Unknown command"
        );
    }

    DisconnectUser(username, session);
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