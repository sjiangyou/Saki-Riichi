#include "TileSwap.h"
#include "Game.h"
#include <algorithm>
#include <set>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace riichi {
    namespace {
        bool isHand(TileLocation location) {
            return location.zone == TileZone::ConcealedHand;
        }

        auto locationKey(TileLocation location) {
            int player = location.zone == TileZone::SetAside ? -1 : location.player;
            return std::tuple<int, int, size_t>{static_cast<int>(location.zone),
                                                player, location.index};
        }

        TileId& tileAt(GameState& state, TileLocation location) {
            if (location.zone == TileZone::SetAside) {
                if (location.player < -1 || location.index >= state.setAside.size() ||
                    (location.player >= 0 &&
                     state.setAside[location.index].owner != location.player)) {
                    throw std::out_of_range("Unknown set-aside tile");
                }
                return state.setAside[location.index].tile;
            }
            if (location.zone == TileZone::ConcealedHand || location.zone == TileZone::Pond) {
                if (location.player < 0 || location.player >= 4) {
                    throw std::out_of_range("Unknown tile owner");
                }
                Player& player = state.players[location.player];
                if (location.zone == TileZone::ConcealedHand) {
                    if (location.index >= player.hand.concealed.size()) {
                        throw std::out_of_range("Unknown hand slot");
                    }
                    return player.hand.concealed[location.index];
                }
                if (location.index >= player.pond.size() || player.pond[location.index].claimed) {
                    throw std::out_of_range("Unknown unclaimed pond slot");
                }
                return player.pond[location.index].tile;
            }
            if (location.player != -1) {
                throw std::invalid_argument("Wall slots have no player");
            }
            switch (location.zone) {
                case TileZone::LiveWall:
                    return state.wall.slot(WallZone::Live, location.index);
                case TileZone::Replacement:
                    return state.wall.slot(WallZone::Replacement, location.index);
                case TileZone::Indicator:
                    return state.wall.slot(WallZone::Indicator, location.index);
                case TileZone::UraIndicator:
                    return state.wall.slot(WallZone::UraIndicator, location.index);
                case TileZone::Filler:
                    return state.wall.slot(WallZone::Filler, location.index);
                default:
                    throw std::invalid_argument("Unknown tile zone");
            }
        }

        std::vector<TileId> removeNonMeldTiles(
            GameState& state, const std::vector<TileLocation>& sources) {
            std::set<std::tuple<int, int, size_t>> locations;
            std::vector<std::pair<TileLocation, TileId>> selected;
            selected.reserve(sources.size());
            for (TileLocation source : sources) {
                if (source.zone != TileZone::ConcealedHand &&
                    source.zone != TileZone::Pond && source.zone != TileZone::LiveWall &&
                    source.zone != TileZone::SetAside) {
                    throw std::invalid_argument("Unsupported non-meld tile source");
                }
                if (!locations.insert(locationKey(source)).second) {
                    throw std::invalid_argument("Tile movement sources must be unique");
                }
                if (state.reaction && source.zone == TileZone::Pond &&
                    source.player == state.reaction->discarder &&
                    source.index + 1 == state.players[source.player].pond.size()) {
                    throw std::invalid_argument("Cannot move an unresolved reaction tile");
                }
                TileId tile = tileAt(state, source);
                if (tile == flowerTileId) {
                    throw std::invalid_argument("Flower cannot leave its hand");
                }
                selected.push_back({source, tile});
            }
            std::vector<std::pair<TileLocation, TileId>> removalOrder = selected;
            std::sort(removalOrder.begin(), removalOrder.end(),
                      [](const auto& left, const auto& right) {
                          if (left.first.zone != right.first.zone) {
                              return left.first.zone < right.first.zone;
                          }
                          if (left.first.player != right.first.player) {
                              return left.first.player < right.first.player;
                          }
                          return left.first.index > right.first.index;
                      });
            for (const auto& [source, tile] : removalOrder) {
                if (source.zone == TileZone::ConcealedHand) {
                    Hand& hand = state.players[source.player].hand;
                    if (hand.drawn == tile) {
                        hand.drawn.reset();
                    }
                    hand.concealed.erase(hand.concealed.begin() + source.index);
                } else if (source.zone == TileZone::LiveWall) {
                    state.wall.takeLive(source.index);
                } else if (source.zone == TileZone::Pond) {
                    state.players[source.player].pond.erase(
                        state.players[source.player].pond.begin() + source.index);
                } else {
                    state.setAside.erase(state.setAside.begin() + source.index);
                }
            }
            std::vector<TileId> tiles;
            tiles.reserve(selected.size());
            for (const auto& [source, tile] : selected) {
                (void)source;
                tiles.push_back(tile);
            }
            rebuildFuritenTiles(state);
            return tiles;
        }
    } // namespace

    void rebuildFuritenTiles(GameState& state) {
        std::array<std::set<TileId>, 4> relevant;
        for (const ClaimRecord& claim : state.claims) {
            if (claim.sourcePlayer < 0 || claim.sourcePlayer >= 4) {
                throw std::logic_error("Invalid claim source");
            }
            tileType(claim.tile);
            relevant[claim.sourcePlayer].insert(claim.tile);
        }
        for (int owner = 0; owner < 4; ++owner) {
            for (const Discard& discard : state.players[owner].pond) {
                if (discard.faceUp) {
                    relevant[owner].insert(discard.tile);
                }
            }
            for (const Meld& meld : state.players[owner].hand.melds) {
                if (meld.sourcePlayer && meld.calledTile && !meld.furitenExempt) {
                    int source = *meld.sourcePlayer;
                    if (source < 0 || source >= 4) {
                        throw std::logic_error("Invalid meld source");
                    }
                    relevant[source].insert(*meld.calledTile);
                }
            }
        }
        for (int player = 0; player < 4; ++player) {
            state.players[player].furitenTiles.assign(relevant[player].begin(),
                                                      relevant[player].end());
        }
    }

    void recordClaim(GameState& state, TileId tile, int sourcePlayer) {
        tileType(tile);
        if (sourcePlayer < 0 || sourcePlayer >= 4) {
            throw std::invalid_argument("Invalid claim source");
        }
        state.claims.push_back({tile, sourcePlayer});
        rebuildFuritenTiles(state);
    }

    TileSwapResult swapTiles(GameState& state, TileLocation first, TileLocation second) {
        if (state.mode != GameMode::Saki) {
            throw std::invalid_argument("Tile swaps require Saki mode");
        }
        GameState candidate = state;
        TileId& firstTile = tileAt(candidate, first);
        TileId& secondTile = tileAt(candidate, second);
        if (firstTile == flowerTileId || secondTile == flowerTileId) {
            throw std::invalid_argument("Flower cannot be exchanged");
        }
        if ((isHand(first) && candidate.kinueBetPlaced[first.player]) ||
            (isHand(second) && candidate.kinueBetPlaced[second.player])) {
            throw std::invalid_argument("Kinue's locked hand cannot be exchanged");
        }
        if ((first.zone == TileZone::Pond &&
             !candidate.players[first.player].pond[first.index].faceUp) ||
            (second.zone == TileZone::Pond &&
             !candidate.players[second.player].pond[second.index].faceUp)) {
            throw std::invalid_argument("Face-down pond tiles cannot be swapped");
        }
        if (&firstTile == &secondTile) {
            throw std::invalid_argument("Cannot swap a tile with itself");
        }
        TileSwapResult result{firstTile, secondTile};
        bool offeredSwap = false;
        if (candidate.reaction &&
            (result.first == candidate.reaction->tile ||
             result.second == candidate.reaction->tile)) {
            int discarder = candidate.reaction->discarder;
            offeredSwap = candidate.choice &&
                          (candidate.choice->point == TimingPoint::AfterDiscard ||
                           (candidate.choice->point == TimingPoint::OffTurnEvent &&
                            candidate.offTurnEvent &&
                            (candidate.offTurnEvent->kind == OffTurnEventKind::Discard ||
                             candidate.offTurnEvent->kind ==
                                 OffTurnEventKind::RiichiDeclared))) &&
                          candidate.reaction->kind == ReactionKind::Discard &&
                          ((first.zone == TileZone::Pond && first.player == discarder &&
                            first.index + 1 == candidate.players[discarder].pond.size()) ||
                           (second.zone == TileZone::Pond && second.player == discarder &&
                            second.index + 1 == candidate.players[discarder].pond.size()));
            if (!offeredSwap) {
                throw std::invalid_argument("Cannot swap an unresolved reaction tile");
            }
        }
        bool firstDrawn = isHand(first) &&
                          candidate.players[first.player].hand.drawn == result.first;
        bool secondDrawn = isHand(second) &&
                           candidate.players[second.player].hand.drawn == result.second;
        bool firstProtected = first.zone == TileZone::Pond &&
                              candidate.players[first.player].pond[first.index].uncallable;
        bool secondProtected = second.zone == TileZone::Pond &&
                               candidate.players[second.player].pond[second.index].uncallable;
        std::swap(firstTile, secondTile);
        if (first.zone == TileZone::Pond) {
            candidate.players[first.player].pond[first.index].uncallable = secondProtected;
        }
        if (second.zone == TileZone::Pond) {
            candidate.players[second.player].pond[second.index].uncallable = firstProtected;
        }
        if (offeredSwap) {
            int discarder = candidate.reaction->discarder;
            candidate.reaction->tile = candidate.players[discarder].pond.back().tile;
            for (OffTurnEvent& event : candidate.pendingOffTurnEvents) {
                if (event.actor == discarder &&
                    event.kind == OffTurnEventKind::RiichiDeclared) {
                    event.tile = candidate.reaction->tile;
                }
            }
        }
        if (firstDrawn) {
            candidate.players[first.player].hand.drawn = result.second;
        }
        if (secondDrawn) {
            candidate.players[second.player].hand.drawn = result.first;
        }
        rebuildFuritenTiles(candidate);
        for (int player = 0; player < 4; ++player) {
            if (effectiveCard(candidate, player) == miyanagaTeruCard &&
                !cardSuppressed(candidate, player)) {
                ++candidate.honbaCount;
                break;
            }
        }
        Game::validateIntegrity(candidate);
        state = std::move(candidate);
        return result;
    }
    std::vector<TileSwapResult> swapTilesBatch(
        GameState& state, const std::vector<TileExchange>& exchanges) {
        if (state.mode != GameMode::Saki || exchanges.empty()) {
            throw std::invalid_argument("Invalid tile exchange batch");
        }
        std::set<std::tuple<int, int, size_t>> locations;
        for (const TileExchange& exchange : exchanges) {
            if (exchange.first.zone == exchange.second.zone &&
                exchange.first.player == exchange.second.player &&
                exchange.first.index == exchange.second.index) {
                throw std::invalid_argument("Cannot swap a tile with itself");
            }
            if (!locations.insert(locationKey(exchange.first)).second ||
                !locations.insert(locationKey(exchange.second)).second) {
                throw std::invalid_argument("Tile exchange locations must be disjoint");
            }
        }
        GameState candidate = state;
        int startingHonba = candidate.honbaCount;
        std::vector<TileSwapResult> results;
        results.reserve(exchanges.size());
        for (const TileExchange& exchange : exchanges) {
            results.push_back(swapTiles(candidate, exchange.first, exchange.second));
        }
        if (candidate.honbaCount > startingHonba) {
            candidate.honbaCount = startingHonba + 1;
        }
        state = std::move(candidate);
        return results;
    }
    void returnTilesToLiveEnd(GameState& state, const std::vector<TileLocation>& sources) {
        if (state.mode != GameMode::Saki || sources.empty()) {
            throw std::invalid_argument("Invalid live-wall return batch");
        }
        GameState candidate = state;
        std::vector<TileId> tiles = removeNonMeldTiles(candidate, sources);
        candidate.wall.appendLiveEnd(tiles);
        Game::validateIntegrity(candidate);
        state = std::move(candidate);
    }
    void setAsideTiles(GameState& state, const std::vector<TileLocation>& sources,
                       int owner, bool faceUp) {
        if (state.mode != GameMode::Saki || sources.empty() || owner < 0 || owner >= 4) {
            throw std::invalid_argument("Invalid set-aside movement batch");
        }
        GameState candidate = state;
        std::vector<TileId> tiles = removeNonMeldTiles(candidate, sources);
        for (TileId tile : tiles) {
            candidate.setAside.push_back({tile, owner, faceUp});
        }
        Game::validateIntegrity(candidate);
        state = std::move(candidate);
    }
    std::vector<TileId> drawTilesFromSources(
        GameState& state, int player, const std::vector<TileLocation>& sources,
        std::optional<size_t> drawnIndex, bool allowDeadWall) {
        if (state.mode != GameMode::Saki || player < 0 || player >= 4 ||
            sources.empty() || !state.choice || state.choice->player != player ||
            (drawnIndex && *drawnIndex >= sources.size())) {
            throw std::invalid_argument("Invalid multi-tile draw");
        }
        GameState candidate = state;
        size_t replacementDrawCount = 0;
        size_t initialLiveSize = candidate.wall.live().size();
        size_t selectedLiveCount = 0;
        std::set<std::tuple<int, int, size_t>> locations;
        std::vector<TileId> tiles;
        tiles.reserve(sources.size());
        for (TileLocation source : sources) {
            if (source.zone == TileZone::Replacement) {
                if (!allowDeadWall || source.player != -1 || source.index != 0) {
                    throw std::invalid_argument("Dead-wall draw requires explicit permission");
                }
                if (replacementDrawCount >= candidate.wall.zoneSize(WallZone::Replacement) ||
                    replacementDrawCount >= initialLiveSize) {
                    throw std::invalid_argument("Replacement draw unavailable");
                }
                tiles.push_back(candidate.wall.dead()[replacementDrawCount]);
                ++replacementDrawCount;
                continue;
            }
            if (!locations.insert(locationKey(source)).second) {
                throw std::invalid_argument("Multi-draw sources must be unique");
            }
            if (source.zone == TileZone::LiveWall) {
                if (source.player != -1) {
                    throw std::invalid_argument("Live-wall source has no player");
                }
                ++selectedLiveCount;
            } else if (source.zone == TileZone::Pond) {
                if (source.player != player) {
                    throw std::invalid_argument("A player may draw only from their own pond");
                }
            } else if (source.zone == TileZone::SetAside) {
                if (source.player >= 0 && source.player != player) {
                    throw std::invalid_argument("A player may draw only their set-aside tiles");
                }
                if (source.index >= candidate.setAside.size() ||
                    candidate.setAside[source.index].owner != player) {
                    throw std::invalid_argument("Unavailable set-aside draw source");
                }
            } else {
                throw std::invalid_argument("Unsupported multi-draw source");
            }
            tiles.push_back(tileAt(candidate, source));
        }
        if (selectedLiveCount > initialLiveSize) {
            throw std::invalid_argument("Not enough live-wall tiles");
        }

        std::vector<std::pair<TileLocation, TileId>> ordinarySources;
        std::optional<std::uint8_t> lastLiveSide;
        size_t tileIndex = 0;
        for (TileLocation source : sources) {
            TileId tile = tiles[tileIndex++];
            if (source.zone == TileZone::LiveWall) {
                lastLiveSide = candidate.wall.liveSide(source.index);
            }
            if (source.zone != TileZone::Replacement) {
                ordinarySources.push_back({source, tile});
            }
        }
        if (replacementDrawCount > initialLiveSize - selectedLiveCount) {
            throw std::invalid_argument("Replacement draw unavailable");
        }
        std::vector<std::pair<TileLocation, TileId>> removalOrder = ordinarySources;
        std::sort(removalOrder.begin(), removalOrder.end(),
                  [](const auto& left, const auto& right) {
                      if (left.first.zone != right.first.zone) {
                          return left.first.zone < right.first.zone;
                      }
                      if (left.first.player != right.first.player) {
                          return left.first.player < right.first.player;
                      }
                      return left.first.index > right.first.index;
                  });
        for (const auto& [source, tile] : removalOrder) {
            (void)tile;
            if (source.zone == TileZone::LiveWall) {
                candidate.wall.takeLive(source.index);
            } else if (source.zone == TileZone::Pond) {
                candidate.players[player].pond.erase(
                    candidate.players[player].pond.begin() + source.index);
            } else {
                candidate.setAside.erase(candidate.setAside.begin() + source.index);
            }
        }
        if (lastLiveSide) {
            candidate.wall.noteLiveDrawSide(*lastLiveSide);
        }
        if (!ordinarySources.empty() && std::any_of(
                ordinarySources.begin(), ordinarySources.end(), [](const auto& source) {
                    return source.first.zone == TileZone::Pond;
                })) {
            rebuildFuritenTiles(candidate);
        }
        for (TileLocation source : sources) {
            if (source.zone == TileZone::Replacement) {
                candidate.wall.drawReplacement();
            }
        }
        Hand& hand = candidate.players[player].hand;
        hand.concealed.insert(hand.concealed.end(), tiles.begin(), tiles.end());
        if (drawnIndex) {
            hand.drawn = tiles[*drawnIndex];
        }
        size_t liveDrawsSeen = 0;
        for (size_t index = 0; index < sources.size(); ++index) {
            TileLocation source = sources[index];
            bool lastLive = false;
            if (source.zone == TileZone::LiveWall) {
                ++liveDrawsSeen;
                lastLive = initialLiveSize - liveDrawsSeen == 0;
            }
            candidate.history.push_back({Command{Action::Draw, player, {}}, tiles[index],
                                         source, source.zone == TileZone::Replacement,
                                         lastLive});
        }
        if (drawnIndex) {
            TileLocation drawnSource = sources[*drawnIndex];
            candidate.replacementDraw = drawnSource.zone == TileZone::Replacement;
            size_t liveDrawsThroughCurrent = 0;
            for (size_t index = 0; index <= *drawnIndex; ++index) {
                liveDrawsThroughCurrent += sources[index].zone == TileZone::LiveWall;
            }
            candidate.lastLiveDraw = drawnSource.zone == TileZone::LiveWall &&
                                     initialLiveSize - liveDrawsThroughCurrent == 0;
        }
        rebuildFuritenTiles(candidate);
        Game::validateIntegrity(candidate);
        state = std::move(candidate);
        return tiles;
    }
    void selectLiveTileFromRun(GameState& state, int player, size_t count,
                               size_t selectedIndex, bool countsAsRinshan) {
        if (state.mode != GameMode::Saki || player < 0 || player >= 4 ||
            !state.choice || state.choice->player != player ||
            (state.choice->point != TimingPoint::BeforeDraw &&
             state.choice->point != TimingPoint::BeforeReplacementDraw) ||
            state.choice->resumePhase != Phase::Draw || state.pendingDrawSource ||
            count == 0 || selectedIndex >= count || count > state.wall.live().size() ||
            (countsAsRinshan && !state.pendingReplacement)) {
            throw std::invalid_argument("Invalid live-wall selection");
        }
        GameState candidate = state;
        std::vector<TileId> run = candidate.wall.takeLiveStart(count);
        TileId selected = run[selectedIndex];
        std::vector<TileId> returned;
        returned.reserve(count - 1);
        for (size_t index = 0; index < run.size(); ++index) {
            if (index != selectedIndex) {
                returned.push_back(run[index]);
            }
        }
        candidate.wall.appendLiveEnd(returned);
        candidate.wall.prependLiveStart({selected});
        candidate.pendingDrawSource =
            PendingDrawSource{TileLocation{TileZone::LiveWall, 0}, countsAsRinshan};
        Game::validateIntegrity(candidate);
        state = std::move(candidate);
    }
    void swapMelds(GameState& state, int firstPlayer, size_t firstIndex,
                   int secondPlayer, size_t secondIndex, const HandRules& rules) {
        if (state.mode != GameMode::Saki) {
            throw std::invalid_argument("Meld swaps require Saki mode");
        }
        if (firstPlayer < 0 || firstPlayer >= 4 || secondPlayer < 0 || secondPlayer >= 4 ||
            (firstPlayer == secondPlayer && firstIndex == secondIndex) || state.reaction ||
            firstIndex >= state.players[firstPlayer].hand.melds.size() ||
            secondIndex >= state.players[secondPlayer].hand.melds.size()) {
            throw std::invalid_argument("Invalid meld exchange");
        }
        GameState candidate = state;
        std::swap(candidate.players[firstPlayer].hand.melds[firstIndex],
                  candidate.players[secondPlayer].hand.melds[secondIndex]);
        for (int owner : {firstPlayer, secondPlayer}) {
            candidate.meldLegal[owner] = std::all_of(
                candidate.players[owner].hand.melds.begin(),
                candidate.players[owner].hand.melds.end(),
                [&](const Meld& meld) { return rules.canOwnMeld(candidate, owner, meld); });
        }
        rebuildFuritenTiles(candidate);
        Game::validateIntegrity(candidate);
        state = std::move(candidate);
    }
    TileId takeDrawSource(GameState& state, TileLocation source, int player) {
        if (state.mode != GameMode::Saki) {
            throw std::invalid_argument("Alternative draws require Saki mode");
        }
        if (player < 0 || player >= 4) {
            throw std::invalid_argument("Invalid draw player");
        }
        if (source.zone == TileZone::LiveWall && source.player == -1) {
            return state.wall.drawAt(source.index);
        }
        if (source.zone == TileZone::SetAside && source.player == -1 &&
            source.index < state.setAside.size() && state.setAside[source.index].owner == player) {
            TileId tile = state.setAside[source.index].tile;
            state.setAside.erase(state.setAside.begin() + source.index);
            return tile;
        }
        if (source.zone == TileZone::Pond && source.player == player &&
            source.index < state.players[player].pond.size() &&
            !state.players[player].pond[source.index].claimed) {
            TileId tile = state.players[player].pond[source.index].tile;
            state.players[player].pond.erase(state.players[player].pond.begin() + source.index);
            rebuildFuritenTiles(state);
            return tile;
        }
        throw std::invalid_argument("Unavailable draw source");
    }
    void setAsideTile(GameState& state, TileLocation source, int owner, bool faceUp) {
        if (state.mode != GameMode::Saki) {
            throw std::invalid_argument("Set-aside tiles require Saki mode");
        }
        GameState candidate = state;
        if (owner < 0 || owner >= 4) {
            throw std::invalid_argument("Invalid set-aside owner");
        }
        if (candidate.reaction && source.zone == TileZone::Pond &&
            source.player >= 0 && source.player < 4 &&
            source.player == candidate.reaction->discarder &&
            source.index + 1 == candidate.players[source.player].pond.size()) {
            throw std::invalid_argument("Cannot set aside an unresolved reaction tile");
        }
        TileId tile;
        if (source.zone == TileZone::LiveWall && source.player == -1) {
            tile = candidate.wall.takeLive(source.index);
        } else if (source.zone == TileZone::Pond && source.player >= 0 &&
                   source.player < 4 && source.index < candidate.players[source.player].pond.size() &&
                   !candidate.players[source.player].pond[source.index].claimed) {
            tile = candidate.players[source.player].pond[source.index].tile;
            candidate.players[source.player].pond.erase(
                candidate.players[source.player].pond.begin() + source.index);
            rebuildFuritenTiles(candidate);
        } else {
            throw std::invalid_argument("Unsupported set-aside source");
        }
        candidate.setAside.push_back({tile, owner, faceUp});
        Game::validateIntegrity(candidate);
        state = std::move(candidate);
    }
    void selectDrawSource(GameState& state, int player, TileLocation source,
                          bool countsAsRinshan) {
        if (state.mode != GameMode::Saki) {
            throw std::invalid_argument("Alternative draws require Saki mode");
        }
        if (!state.choice || state.choice->player != player ||
            (state.choice->point != TimingPoint::BeforeDraw &&
             state.choice->point != TimingPoint::BeforeReplacementDraw) ||
            state.choice->resumePhase != Phase::Draw || state.pendingDrawSource) {
            throw std::invalid_argument("No selectable draw for player");
        }
        if (countsAsRinshan && !state.pendingReplacement) {
            throw std::invalid_argument("Rinshan scoring requires a replacement draw");
        }
        GameState probe = state;
        takeDrawSource(probe, source, player);
        state.pendingDrawSource = PendingDrawSource{source, countsAsRinshan};
    }
} // namespace riichi
