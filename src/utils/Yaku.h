#pragma once
#include <string>
namespace riichi {
    struct Yaku {
        std::string name;
        // Yakuman yaku expose 13 han for Saki card effects. Ordinary payments
        // use yakuman classification instead of treating these as counted han.
        int han = 0;
        int yakuman = 0;
    };
} // namespace riichi
