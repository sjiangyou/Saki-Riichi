#pragma once
#include "Tile.h"
#include <optional>
#include <vector>
namespace riichi {
    enum class MeldKind { Sequence, Triplet, Quad, Pair, SequenceQuad, Custom };
    struct Meld {
        MeldKind kind = MeldKind::Sequence;
        std::vector<TileId> tiles;
        bool concealed = false;
        std::optional<int> sourcePlayer;
        std::optional<TileId> calledTile;
        bool furitenExempt = false;
        bool addedKan = false;
    };
} // namespace riichi
