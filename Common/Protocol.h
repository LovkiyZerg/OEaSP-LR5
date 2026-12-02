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
        std::uint64_t id = 0;
        std::string sender;
        std::string recipient;
        std::string text;
    };

    inline std::string SerializeMessage(const Message& message) {
        return "MESSAGE|"
            + std::to_string(message.id) + "|"
            + message.sender + "|"
            + message.recipient + "|"
            + message.text;
    }

}