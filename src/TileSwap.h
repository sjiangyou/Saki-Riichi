#pragma once
#include "Tile.h"
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace riichi {
    struct GameState;
    class HandRules;

    enum class TileZone {
        ConcealedHand,
        Pond,
        LiveWall,
        Replacement,
        Indicator,
        UraIndicator,
        Filler,
        SetAside
    };

    struct TileLocation {
        TileZone zone;
        // Index within the current location; live-wall index zero is the next draw.
        size_t index;
        // Seat for hand or pond locations; -1 for wall locations.
        int player = -1;
    };

    struct TileSwapResult {
        TileId first;
        TileId second;
    };
    struct TileExchange {
        TileLocation first;
        TileLocation second;
    };

    // Rebuilds each player's physical furiten tile list from ponds and call provenance.
    void rebuildFuritenTiles(GameState& state);
    void recordClaim(GameState& state, TileId tile, int sourcePlayer);

    // Exchanges two occupied physical slots atomically. Ability rules choose permitted swaps.
    TileSwapResult swapTiles(GameState& state, TileLocation first, TileLocation second);
    // Applies disjoint slot exchanges as one validated state transition.
    std::vector<TileSwapResult> swapTilesBatch(GameState& state,
                                               const std::vector<TileExchange>& exchanges);
    // Returns selected non-meld tiles to the live-wall end in the supplied order.
    void returnTilesToLiveEnd(GameState& state, const std::vector<TileLocation>& sources);
    // Moves an ordered batch of non-meld tiles into an owned set-aside pile.
    void setAsideTiles(GameState& state, const std::vector<TileLocation>& sources,
                       int owner, bool faceUp = false);
    // Draws from explicit non-meld sources. Dead-wall replacement draws require
    // an explicit ability opt-in; drawnIndex optionally marks the current draw.
    std::vector<TileId> drawTilesFromSources(
        GameState& state, int player, const std::vector<TileLocation>& sources,
        std::optional<size_t> drawnIndex = std::nullopt, bool allowDeadWall = false);
    // Selects one tile from a revealed live-wall prefix, returns the others to the end,
    // and configures the pending ordinary draw to take the selected tile.
    void selectLiveTileFromRun(GameState& state, int player, size_t count,
                               size_t selectedIndex, bool countsAsRinshan = false);
    // Exchanges complete fixed meld records, preserving their call provenance.
    void swapMelds(GameState& state, int firstPlayer, size_t firstIndex,
                   int secondPlayer, size_t secondIndex, const HandRules& rules);
    // Move an existing wall or unclaimed pond tile into a separately owned pile.
    void setAsideTile(GameState& state, TileLocation source, int owner, bool faceUp = false);
    // Called by a timing policy while the owner has a pending draw choice.
    void selectDrawSource(GameState& state, int player, TileLocation source,
                          bool countsAsRinshan = false);
    TileId takeDrawSource(GameState& state, TileLocation source, int player);
} // namespace riichi
