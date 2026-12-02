#include <iostream>
#include <string>

#include "../Common/Config.h"
#include "../Common/SocketUtils.h"

int main() {
    std::string error;

    if (!chat::InitializeWinsock(error)) {
        std::cerr << error << std::endl;
        return 1;
    }

    std::cout << "TCP Chat Server" << std::endl;
    std::cout << "Winsock initialized" << std::endl;

    std::cout << "Address: "
        << chat::kDefaultHost << ":"
        << chat::kDefaultPort << std::endl;

    WSACleanup();

    return 0;
}