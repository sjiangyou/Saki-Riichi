#pragma once
#include "Tile.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>
namespace riichi {
    enum class WallZone { Live, Replacement, Indicator, UraIndicator, Filler };
    class Wall {
        // Dead-wall order: remaining rinshan tiles, fixed indicator pairs, then
        // tiles moved from the end of the live wall.
        std::vector<TileId> live_, dead_;
        // Wall-section ownership belongs to physical slots, not tile identities.
        // Offsets are East, South, West, North relative to the hand's dealer.
        std::vector<std::uint8_t> liveSides_, deadSides_;
        std::optional<std::uint8_t> activeSide_;
        std::optional<std::array<std::uint8_t, 2>> dice_;
        std::uint8_t breakSide_ = 0;
        std::uint8_t breakStack_ = 0;
        size_t replacementCount_ = 4;
        size_t fillerCount_ = 0;
        bool rotated_ = false;

    public:
        explicit Wall(std::uint32_t seed = 0);
        explicit Wall(const std::vector<TileId>& tiles);
        TileId draw();
        TileId drawAt(size_t index);
        TileId drawReplacement();
        void skipReplacement();
        void rotateDeadEndToReplacementFront();
        TileId takeLive(size_t index);
        std::optional<std::uint8_t> liveSide(size_t index) const;
        std::optional<std::uint8_t> activeSide() const { return activeSide_; }
        std::optional<std::array<std::uint8_t, 2>> dice() const { return dice_; }
        std::optional<std::uint8_t> breakSide() const {
            return dice_ ? std::optional<std::uint8_t>(breakSide_) : std::nullopt;
        }
        std::optional<std::uint8_t> breakStack() const {
            return dice_ ? std::optional<std::uint8_t>(breakStack_) : std::nullopt;
        }
        bool physicalDeal() const { return dice_.has_value(); }
        void noteLiveDrawSide(std::uint8_t side);
        std::vector<TileId> takeLiveStart(size_t count);
        TileId takeLiveEnd();
        void prependLiveStart(const std::vector<TileId>& tiles);
        void appendLiveEnd(const std::vector<TileId>& tiles);
        void appendDeadEnd(const std::vector<TileId>& tiles);
        void appendLiveEndToDeadEnd();
        void moveLiveStartToDeadEnd();
        void moveDeadEndToLiveEnd();
        void moveDeadEndToLiveStart();
        void moveLiveEndToLiveStart();
        void reorderLiveStart(const std::vector<size_t>& order);
        std::vector<TileId> inspectLiveStart(size_t count) const;
        TileId& slot(WallZone zone, size_t index);
        const TileId& slot(WallZone zone, size_t index) const;
        size_t zoneSize(WallZone zone) const;
        bool replacementAvailable() const {
            return replacementCount_ > 0 && !live_.empty();
        }
        bool empty() const {
            return live_.empty();
        }
        const std::vector<TileId>& live() const {
            return live_;
        }
        TileId indicator(size_t index) const;
        TileId uraIndicator(size_t index) const;
        const std::vector<TileId>& dead() const { return dead_; }
        std::vector<TileId> allTiles() const;
    };
} // namespace riichi
