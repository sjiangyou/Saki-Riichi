#pragma once
#include "Meld.h"
namespace riichi {
    struct Hand {
        std::vector<TileId> concealed;
        std::vector<Meld> melds;
        std::optional<TileId> drawn;
        Counts counts() const;
    };
} // namespace riichi
