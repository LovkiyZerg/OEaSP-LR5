#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <iostream>
#include <string>
#include <vector>
#include <memory>
#include <thread>
#include <atomic>
#include <fstream>
#include <iomanip>

#include "../Common/Config.h"
#include "../Common/SocketUtils.h"

constexpr int kMessagesPerClient = 100;
constexpr int kTimeoutMs = 60000;

struct TestClient {
    SOCKET socket = INVALID_SOCKET;
    std::string username;

    std::atomic<int> receivedMessages{ 0 };
    std::atomic<int> acknowledgements{ 0 };
    std::atomic<int> errors{ 0 };

    std::thread receiverThread;
};

struct ScenarioResult {
    int run = 0;
    int clients = 0;
    int totalSent = 0;
    int totalDelivered = 0;
    int totalAcks = 0;
    int errors = 0;

    double durationMs = 0.0;
    double throughput = 0.0;

    bool success = false;
};

void PrintSocketError(const char* operation) {
    std::cerr << operation
        << " failed. WSA error: "
        << WSAGetLastError() << std::endl;
}

double ElapsedMilliseconds(
    LARGE_INTEGER start,
    LARGE_INTEGER end,
    LARGE_INTEGER frequency
) {
    return static_cast<double>(
        end.QuadPart - start.QuadPart
        ) * 1000.0 / frequency.QuadPart;
}

bool ConnectAndLogin(TestClient& client) {
    client.socket = socket(
        AF_INET,
        SOCK_STREAM,
        IPPROTO_TCP
    );

    if (client.socket == INVALID_SOCKET) {
        PrintSocketError("socket");
        return false;
    }

    DWORD receiveTimeout = 60000;
    DWORD sendTimeout = 10000;

    setsockopt(
        client.socket,
        SOL_SOCKET,
        SO_RCVTIMEO,
        reinterpret_cast<const char*>(&receiveTimeout),
        sizeof(receiveTimeout)
    );

    setsockopt(
        client.socket,
        SOL_SOCKET,
        SO_SNDTIMEO,
        reinterpret_cast<const char*>(&sendTimeout),
        sizeof(sendTimeout)
    );

    sockaddr_in serverAddress{};
    serverAddress.sin_family = AF_INET;
    serverAddress.sin_port = htons(chat::kDefaultPort);

    if (InetPtonA(
        AF_INET,
        chat::kDefaultHost,
        &serverAddress.sin_addr
    ) != 1) {
        std::cerr << "Invalid server IP address" << std::endl;
        return false;
    }

    if (connect(
        client.socket,
        reinterpret_cast<sockaddr*>(&serverAddress),
        sizeof(serverAddress)
    ) == SOCKET_ERROR) {
        PrintSocketError("connect");
        return false;
    }

    if (!chat::SendPacket(
        client.socket,
        "LOGIN|" + client.username
    )) {
        PrintSocketError("Login SendPacket");
        return false;
    }

    std::string response;

    if (!chat::ReceivePacket(client.socket, response)) {
        PrintSocketError("Login ReceivePacket");
        return false;
    }

    if (response.rfind("OK|LOGIN|", 0) != 0) {
        std::cerr << "Login rejected for "
            << client.username << ": "
            << response << std::endl;
        return false;
    }

    return true;
}

void ReceiveLoop(TestClient* client) {
    std::string response;

    while (chat::ReceivePacket(client->socket, response)) {
        if (response.rfind("MESSAGE|", 0) == 0) {
            client->receivedMessages.fetch_add(1);
        }
        else if (response.rfind("OK|SEND|", 0) == 0) {
            client->acknowledgements.fetch_add(1);
        }
        else if (response.rfind("ERROR|", 0) == 0) {
            client->errors.fetch_add(1);
        }
    }
}

void ShutdownClients(
    std::vector<std::unique_ptr<TestClient>>& clients
) {
    for (auto& client : clients) {
        if (client->socket != INVALID_SOCKET) {
            shutdown(client->socket, SD_BOTH);
        }
    }
}

void CloseClients(
    std::vector<std::unique_ptr<TestClient>>& clients
) {
    for (auto& client : clients) {
        if (client->socket != INVALID_SOCKET) {
            closesocket(client->socket);
            client->socket = INVALID_SOCKET;
        }
    }
}

ScenarioResult RunScenario(int clientCount, int runNumber) {
    ScenarioResult result;
    result.run = runNumber;
    result.clients = clientCount;

    std::vector<std::unique_ptr<TestClient>> clients;

    for (int i = 0; i < clientCount; ++i) {
        clients.push_back(std::make_unique<TestClient>());

        TestClient& client = *clients.back();

        client.username = "Test" + std::to_string(i);

        if (!ConnectAndLogin(client)) {
            ShutdownClients(clients);
            CloseClients(clients);
            return result;
        }
    }

    for (auto& client : clients) {
        client->receiverThread = std::thread(
            ReceiveLoop,
            client.get()
        );
    }

    std::atomic<bool> startSending{ false };
    std::atomic<bool> sendFailed{ false };
    std::atomic<int> totalSent{ 0 };

    std::vector<std::thread> senderThreads;

    LARGE_INTEGER frequency{};
    LARGE_INTEGER start{};
    LARGE_INTEGER end{};

    QueryPerformanceFrequency(&frequency);

    for (int i = 0; i < clientCount; ++i) {
        senderThreads.emplace_back([&, i]() {
            while (!startSending.load()) {
                std::this_thread::yield();
            }

            int recipientIndex = (i + 1) % clientCount;

            std::string recipient =
                clients[recipientIndex]->username;

            for (int j = 1; j <= kMessagesPerClient; ++j) {
                if (sendFailed.load()) {
                    break;
                }

                std::string message =
                    "SEND|" + recipient +
                    "|Test message " + std::to_string(j) +
                    " from " + clients[i]->username;

                if (!chat::SendPacket(
                    clients[i]->socket,
                    message
                )) {
                    sendFailed.store(true);
                    break;
                }

                totalSent.fetch_add(1);
            }
            });
    }

    QueryPerformanceCounter(&start);
    startSending.store(true);

    for (auto& sender : senderThreads) {
        sender.join();
    }

    bool complete = false;

    while (!sendFailed.load()) {
        complete = true;

        int errorCount = 0;

        for (auto& client : clients) {
            if (client->receivedMessages.load() <
                kMessagesPerClient ||
                client->acknowledgements.load() <
                kMessagesPerClient) {
                complete = false;
            }

            errorCount += client->errors.load();
        }

        if (complete || errorCount > 0) {
            break;
        }

        LARGE_INTEGER current{};
        QueryPerformanceCounter(&current);

        if (ElapsedMilliseconds(start, current, frequency) >
            kTimeoutMs) {
            break;
        }

        Sleep(5);
    }

    QueryPerformanceCounter(&end);

    result.durationMs = ElapsedMilliseconds(
        start,
        end,
        frequency
    );

    result.totalSent = totalSent.load();

    for (auto& client : clients) {
        result.totalDelivered +=
            client->receivedMessages.load();

        result.totalAcks +=
            client->acknowledgements.load();

        result.errors += client->errors.load();
    }

    int expectedMessages = clientCount * kMessagesPerClient;

    result.success =
        complete &&
        !sendFailed.load() &&
        result.totalSent == expectedMessages &&
        result.totalDelivered == expectedMessages &&
        result.totalAcks == expectedMessages &&
        result.errors == 0;

    if (result.durationMs > 0.0) {
        result.throughput =
            result.totalDelivered /
            (result.durationMs / 1000.0);
    }

    bool logoutSuccessful = result.success;

    if (logoutSuccessful) {
        for (auto& client : clients) {
            if (!chat::SendPacket(client->socket, "LOGOUT")) {
                logoutSuccessful = false;
                break;
            }
        }
    }

    if (!logoutSuccessful) {
        ShutdownClients(clients);
    }

    for (auto& client : clients) {
        if (client->receiverThread.joinable()) {
            client->receiverThread.join();
        }
    }

    CloseClients(clients);

    return result;
}

void SaveResult(const ScenarioResult& result) {
    std::ifstream existing(
        "benchmark_results.csv",
        std::ios::binary
    );

    bool writeHeader =
        !existing.good() ||
        existing.peek() == std::ifstream::traits_type::eof();

    existing.close();

    std::ofstream file(
        "benchmark_results.csv",
        std::ios::app
    );

    if (!file.is_open()) {
        std::cerr << "Cannot open benchmark_results.csv"
            << std::endl;
        return;
    }

    if (writeHeader) {
        file << "run,clients,messages_per_client,total_sent,"
            << "total_delivered,total_acks,errors,"
            << "duration_ms,throughput_msg_per_sec,success\n";
    }

    file << result.run << ","
        << result.clients << ","
        << kMessagesPerClient << ","
        << result.totalSent << ","
        << result.totalDelivered << ","
        << result.totalAcks << ","
        << result.errors << ","
        << std::fixed << std::setprecision(3)
        << result.durationMs << ","
        << result.throughput << ","
        << (result.success ? 1 : 0)
        << "\n";
}

void PrintResult(const ScenarioResult& result) {
    std::cout << "\nRun " << result.run
        << " | Clients: " << result.clients
        << " | Sent: " << result.totalSent
        << " | Delivered: " << result.totalDelivered
        << " | ACK: " << result.totalAcks
        << " | Errors: " << result.errors
        << " | Time: " << std::fixed
        << std::setprecision(2)
        << result.durationMs << " ms"
        << " | Throughput: " << result.throughput
        << " msg/s"
        << " | " << (result.success ? "PASS" : "FAIL")
        << std::endl;
}

int main() {
    std::string error;

    if (!chat::InitializeWinsock(error)) {
        std::cerr << error << std::endl;
        return 1;
    }

    bool allPassed = true;

    for (int run = 1; run <= 3; ++run) {
        ScenarioResult result = RunScenario(3, run);

        PrintResult(result);
        SaveResult(result);

        allPassed = allPassed && result.success;

        Sleep(300);
    }

    for (int run = 1; run <= 3; ++run) {
        ScenarioResult result = RunScenario(5, run);

        PrintResult(result);
        SaveResult(result);

        allPassed = allPassed && result.success;

        Sleep(300);
    }

    WSACleanup();

    std::cout << "\nResults saved to benchmark_results.csv"
        << std::endl;

    return allPassed ? 0 : 1;
}