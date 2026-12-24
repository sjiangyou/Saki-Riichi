#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <stdexcept>
namespace riichi {
    using TileId = std::uint16_t;
    inline constexpr TileId flowerTileId = 136;
    inline constexpr TileId assignedFlowerStart = 137;
    inline constexpr int scoringTileIdCount = assignedFlowerStart + 34;
    inline constexpr int ordinaryTileCount = 136;
    using Counts = std::array<int, 34>;
    struct Tile {
        TileId id;
        int type;
        bool red = false;
    };
    inline int tileType(TileId id) {
        if (id == flowerTileId) {
            return 34;
        }
        if (id >= assignedFlowerStart && id < assignedFlowerStart + 34) {
            return id - assignedFlowerStart;
        }
        if (id >= ordinaryTileCount) {
            throw std::out_of_range("Unknown tile");
        }
        return id / 4;
    }
    inline std::string tileName(TileId id) {
        if (id == flowerTileId) {
            return "Flower";
        }
        int t = tileType(id);
        if (t < 27) {
            return std::to_string(t % 9 + 1) + "mps"[t / 9];
        }
        static const char* honors[] = {"E", "S", "W", "N", "Wh", "G", "R"};
        return honors[t - 27];
    }
} // namespace riichi
