#include "Wall.h"
#include <algorithm>
#include <array>
#include <numeric>
#include <random>
#include <stdexcept>
#include <utility>
namespace riichi {
    Wall::Wall(std::uint32_t seed) {
        std::vector<TileId> tiles(136);
        std::iota(tiles.begin(), tiles.end(), 0);
        std::mt19937 rng(seed);
        // Rejection sampling avoids modulo bias and library-specific shuffle behavior.
        for (std::uint32_t n = 136; n > 1; --n) {
            const std::uint32_t threshold = static_cast<std::uint32_t>(-n) % n;
            std::uint32_t r;
            do {
                r = rng();
            } while (r < threshold);
            std::swap(tiles[n - 1], tiles[r % n]);
        }
        auto die = [&]() -> std::uint8_t {
            constexpr std::uint32_t sides = 6;
            const std::uint32_t threshold = static_cast<std::uint32_t>(-sides) % sides;
            std::uint32_t roll;
            do {
                roll = rng();
            } while (roll < threshold);
            return static_cast<std::uint8_t>(1 + roll % sides);
        };
        std::array<std::uint8_t, 2> dice = {die(), die()};
        std::uint8_t sum = static_cast<std::uint8_t>(dice[0] + dice[1]);
        std::uint8_t brokenSide = static_cast<std::uint8_t>((sum - 1) % 4);
        std::vector<TileId> linear;
        std::vector<std::uint8_t> section;
        linear.reserve(136);
        section.reserve(136);
        auto appendStack = [&](std::uint8_t side, int stack) {
            size_t index = static_cast<size_t>(side) * 34 + 2 * stack;
            linear.push_back(tiles[index]);
            linear.push_back(tiles[index + 1]);
            section.push_back(side);
            section.push_back(side);
        };
        for (int stack = sum; stack < 17; ++stack) {
            appendStack(brokenSide, stack);
        }
        for (int distance = 1; distance < 4; ++distance) {
            std::uint8_t side = static_cast<std::uint8_t>((brokenSide + 4 - distance) % 4);
            for (int stack = 0; stack < 17; ++stack) {
                appendStack(side, stack);
            }
        }
        for (int stack = 0; stack < sum; ++stack) {
            appendStack(brokenSide, stack);
        }
        *this = Wall(linear);
        liveSides_.assign(section.begin(), section.begin() + 122);
        deadSides_.assign(section.begin() + 122, section.end());
        dice_ = dice;
        breakSide_ = brokenSide;
        breakStack_ = sum;
    }
    Wall::Wall(const std::vector<TileId>& tiles) {
        if (tiles.size() != 136) {
            throw std::invalid_argument("Wall requires 136 physical tiles");
        }
        std::array<bool, 136> seen{};
        for (TileId id : tiles) {
            if (id >= ordinaryTileCount) {
                throw std::invalid_argument("Wall contains a non-wall tile");
            }
            if (seen[id]) {
                throw std::invalid_argument("Duplicate physical tile in wall");
            }
            seen[id] = true;
        }
        live_ = {tiles.begin(), tiles.begin() + 122};
        dead_ = {tiles.begin() + 122, tiles.end()};
    }
    TileId Wall::draw() {
        if (empty()) {
            throw std::logic_error("Live wall exhausted");
        }
        return drawAt(0);
    }
    TileId Wall::drawAt(size_t index) {
        std::optional<std::uint8_t> side = liveSide(index);
        TileId tile = takeLive(index);
        if (side) {
            activeSide_ = *side;
        }
        return tile;
    }
    std::optional<std::uint8_t> Wall::liveSide(size_t index) const {
        if (index >= live_.size()) {
            throw std::out_of_range("Unknown live-wall tile");
        }
        return dice_ ? std::optional<std::uint8_t>(liveSides_.at(index)) : std::nullopt;
    }
    void Wall::noteLiveDrawSide(std::uint8_t side) {
        if (!dice_ || side >= 4) {
            throw std::invalid_argument("Unknown physical wall side");
        }
        activeSide_ = side;
    }
    TileId Wall::drawReplacement() {
        if (!replacementAvailable()) {
            throw std::logic_error("Replacement draw unavailable");
        }
        TileId t = dead_.front();
        dead_.erase(dead_.begin());
        if (dice_) {
            deadSides_.erase(deadSides_.begin());
        }
        --replacementCount_;
        appendLiveEndToDeadEnd();
        return t;
    }
    void Wall::skipReplacement() {
        if (live_.empty()) {
            if (replacementCount_ == 0) {
                throw std::logic_error("Replacement draw unavailable");
            }
            TileId unused = dead_.front();
            dead_.erase(dead_.begin());
            if (dice_) {
                std::uint8_t side = deadSides_.front();
                deadSides_.erase(deadSides_.begin());
                deadSides_.push_back(side);
            }
            --replacementCount_;
            dead_.push_back(unused);
            fillerCount_ = dead_.size() > replacementCount_ + 10
                               ? dead_.size() - replacementCount_ - 10 : 0;
            return;
        }
        TileId unused = drawReplacement();
        appendLiveEnd({unused});
    }
    void Wall::rotateDeadEndToReplacementFront() {
        if (rotated_ || dead_.size() < 14) {
            throw std::logic_error("Dead wall cannot be rotated twice");
        }
        std::rotate(dead_.begin(), dead_.end() - 4, dead_.end());
        if (dice_) {
            std::rotate(deadSides_.begin(), deadSides_.end() - 4, deadSides_.end());
        }
        replacementCount_ += 4;
        fillerCount_ = dead_.size() > replacementCount_ + 10
                           ? dead_.size() - replacementCount_ - 10 : 0;
        rotated_ = true;
    }
    TileId Wall::takeLiveEnd() {
        if (live_.empty()) {
            throw std::logic_error("Live wall exhausted");
        }
        return takeLive(live_.size() - 1);
    }
    std::vector<TileId> Wall::takeLiveStart(size_t count) {
        if (count > live_.size()) {
            throw std::out_of_range("Not enough live-wall tiles");
        }
        std::vector<TileId> result(live_.begin(), live_.begin() + count);
        live_.erase(live_.begin(), live_.begin() + count);
        if (dice_) {
            liveSides_.erase(liveSides_.begin(), liveSides_.begin() + count);
        }
        return result;
    }
    void Wall::prependLiveStart(const std::vector<TileId>& tiles) {
        std::vector<TileId> combined = tiles;
        combined.insert(combined.end(), live_.begin(), live_.end());
        Wall candidate = *this;
        candidate.live_ = std::move(combined);
        std::vector<TileId> all = candidate.allTiles();
        for (TileId tile : tiles) {
            if (tile >= ordinaryTileCount) {
                throw std::invalid_argument("Non-wall tile cannot enter live wall");
            }
        }
        std::sort(all.begin(), all.end());
        if (std::adjacent_find(all.begin(), all.end()) != all.end()) {
            throw std::invalid_argument("Duplicate physical tile in wall");
        }
        live_ = std::move(candidate.live_);
        if (dice_) {
            std::uint8_t side = liveSides_.empty()
                ? activeSide_.value_or(breakSide_) : liveSides_.front();
            liveSides_.insert(liveSides_.begin(), tiles.size(), side);
        }
    }
    void Wall::appendLiveEnd(const std::vector<TileId>& tiles) {
        std::vector<TileId> combined = live_;
        combined.insert(combined.end(), tiles.begin(), tiles.end());
        Wall candidate = *this;
        candidate.live_ = std::move(combined);
        std::vector<TileId> all = candidate.allTiles();
        for (TileId tile : tiles) {
            if (tile >= ordinaryTileCount) {
                throw std::invalid_argument("Non-wall tile cannot enter live wall");
            }
        }
        std::sort(all.begin(), all.end());
        if (std::adjacent_find(all.begin(), all.end()) != all.end()) {
            throw std::invalid_argument("Duplicate physical tile in wall");
        }
        live_ = std::move(candidate.live_);
        if (dice_) {
            std::uint8_t side = liveSides_.empty()
                ? activeSide_.value_or(breakSide_) : liveSides_.back();
            liveSides_.insert(liveSides_.end(), tiles.size(), side);
        }
    }
    void Wall::appendDeadEnd(const std::vector<TileId>& tiles) {
        Wall candidate = *this;
        candidate.dead_.insert(candidate.dead_.end(), tiles.begin(), tiles.end());
        if (candidate.dice_) {
            std::uint8_t side = candidate.deadSides_.empty()
                ? candidate.activeSide_.value_or(candidate.breakSide_)
                : candidate.deadSides_.back();
            candidate.deadSides_.insert(candidate.deadSides_.end(), tiles.size(), side);
        }
        candidate.fillerCount_ = candidate.dead_.size() > candidate.replacementCount_ + 10
                                     ? candidate.dead_.size() - candidate.replacementCount_ - 10
                                     : 0;
        std::vector<TileId> all = candidate.allTiles();
        for (TileId tile : tiles) {
            if (tile >= ordinaryTileCount) {
                throw std::invalid_argument("Non-wall tile cannot enter dead wall");
            }
        }
        std::sort(all.begin(), all.end());
        if (std::adjacent_find(all.begin(), all.end()) != all.end()) {
            throw std::invalid_argument("Duplicate physical tile in wall");
        }
        *this = std::move(candidate);
    }
    TileId Wall::takeLive(size_t index) {
        if (index >= live_.size()) {
            throw std::out_of_range("Unknown live-wall tile");
        }
        TileId tile = live_[index];
        live_.erase(live_.begin() + index);
        if (dice_) {
            liveSides_.erase(liveSides_.begin() + index);
        }
        return tile;
    }
    void Wall::appendLiveEndToDeadEnd() {
        std::optional<std::uint8_t> side = liveSide(live_.size() - 1);
        dead_.push_back(takeLiveEnd());
        if (side) {
            deadSides_.push_back(*side);
        }
        fillerCount_ = dead_.size() > replacementCount_ + 10
                           ? dead_.size() - replacementCount_ - 10 : 0;
    }
    void Wall::moveLiveStartToDeadEnd() {
        std::optional<std::uint8_t> side = liveSide(0);
        dead_.push_back(takeLive(0));
        if (side) {
            deadSides_.push_back(*side);
        }
        fillerCount_ = dead_.size() > replacementCount_ + 10
                           ? dead_.size() - replacementCount_ - 10 : 0;
    }
    void Wall::moveDeadEndToLiveEnd() {
        if (fillerCount_ == 0) {
            throw std::logic_error("No movable tile at dead-wall end");
        }
        live_.push_back(dead_.back());
        dead_.pop_back();
        if (dice_) {
            std::uint8_t side = liveSides_.empty()
                ? deadSides_.back() : liveSides_.back();
            liveSides_.push_back(side);
            deadSides_.pop_back();
        }
        --fillerCount_;
    }
    void Wall::moveDeadEndToLiveStart() {
        if (fillerCount_ == 0) {
            throw std::logic_error("No movable tile at dead-wall end");
        }
        live_.insert(live_.begin(), dead_.back());
        dead_.pop_back();
        if (dice_) {
            std::uint8_t side = liveSides_.empty()
                ? deadSides_.back() : liveSides_.front();
            liveSides_.insert(liveSides_.begin(), side);
            deadSides_.pop_back();
        }
        --fillerCount_;
    }
    void Wall::moveLiveEndToLiveStart() {
        std::optional<std::uint8_t> front = liveSide(0);
        TileId tile = takeLiveEnd();
        live_.insert(live_.begin(), tile);
        if (front) {
            liveSides_.insert(liveSides_.begin(), *front);
        }
    }
    std::vector<TileId> Wall::inspectLiveStart(size_t count) const {
        if (count > live_.size()) {
            throw std::out_of_range("Not enough live-wall tiles");
        }
        return {live_.begin(), live_.begin() + count};
    }
    void Wall::reorderLiveStart(const std::vector<size_t>& order) {
        size_t count = order.size();
        if (count > live_.size()) {
            throw std::out_of_range("Not enough live-wall tiles");
        }
        std::vector<bool> seen(count);
        for (size_t index : order) {
            if (index >= count || seen[index]) {
                throw std::invalid_argument("Invalid live-wall permutation");
            }
            seen[index] = true;
        }
        std::vector<TileId> original = inspectLiveStart(count);
        for (size_t index = 0; index < count; ++index) {
            live_[index] = original[order[index]];
        }
    }
    TileId Wall::indicator(size_t index) const {
        if (index >= 5) { throw std::out_of_range("Unknown indicator"); }
        return dead_.at(replacementCount_ + 2 * index);
    }
    TileId Wall::uraIndicator(size_t index) const {
        if (index >= 5) { throw std::out_of_range("Unknown ura indicator"); }
        return dead_.at(replacementCount_ + 2 * index + 1);
    }
    TileId& Wall::slot(WallZone zone, size_t index) {
        switch (zone) {
            case WallZone::Live:
                return live_.at(index);
            case WallZone::Replacement:
                if (index >= replacementCount_) { break; }
                return dead_.at(index);
            case WallZone::Indicator:
                if (index >= 5) { break; }
                return dead_.at(replacementCount_ + 2 * index);
            case WallZone::UraIndicator:
                if (index >= 5) { break; }
                return dead_.at(replacementCount_ + 2 * index + 1);
            case WallZone::Filler:
                if (index >= fillerCount_) { break; }
                return dead_.at(replacementCount_ + 10 + index);
        }
        throw std::out_of_range("Unknown wall slot");
    }
    const TileId& Wall::slot(WallZone zone, size_t index) const {
        return const_cast<Wall&>(*this).slot(zone, index);
    }
    size_t Wall::zoneSize(WallZone zone) const {
        switch (zone) {
            case WallZone::Live:
                return live_.size();
            case WallZone::Replacement:
                return replacementCount_;
            case WallZone::Indicator:
                return std::min<size_t>(5, (dead_.size() - replacementCount_ + 1) / 2);
            case WallZone::UraIndicator:
                return std::min<size_t>(5, (dead_.size() - replacementCount_) / 2);
            case WallZone::Filler:
                return fillerCount_;
        }
        throw std::invalid_argument("Unknown wall zone");
    }
    std::vector<TileId> Wall::allTiles() const {
        std::vector<TileId> result = live_;
        result.insert(result.end(), dead_.begin(), dead_.end());
        return result;
    }
} // namespace riichi
