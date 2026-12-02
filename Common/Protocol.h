#pragma once

#include <cstdint>
#include <string>

namespace chat {

    enum class Command : std::uint8_t {
        Login,
        Send,
        ListUsers,
        Logout,
        Message,
        Ok,
        Error
    };

    struct Message {
        std::uint32_t id = 0;
        Command command = Command::Error;

        std::string sender;
        std::string recipient;
        std::string text;
    };

}