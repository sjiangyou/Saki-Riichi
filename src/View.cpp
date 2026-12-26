#include "View.h"
#include <algorithm>
#include <stdexcept>

namespace riichi {
    namespace {
        std::uint8_t bit(int viewer) {
            if (viewer < 0 || viewer >= 4) {
                throw std::invalid_argument("Invalid viewer");
            }
            return static_cast<std::uint8_t>(1u << viewer);
        }

        TileFace faceOf(TileId tile, const ScoringRules& rules) {
            return {tileType(tile),
                    std::find(rules.redFives.begin(), rules.redFives.end(), tile) !=
                        rules.redFives.end()};
        }

        bool visible(const GameState& state, TileId tile, int viewer, bool baseline,
                     int handOwner = -1) {
            tileType(tile);
            if (handOwner >= 0 && state.retired[handOwner] &&
                state.phase != Phase::Ended && viewer != handOwner) {
                return false;
            }
            std::uint8_t viewerBit = bit(viewer);
            bool result = baseline;
            if (handOwner >= 0) {
                result |= (state.visibility.handRevealTo[handOwner] & viewerBit) != 0;
                if (state.visibility.handHideFrom[handOwner] & viewerBit) {
                    result = false;
                }
            }
            if (state.visibility.tileRevealTo[tile] & viewerBit) {
                result = true;
            }
            if (state.visibility.tileHideFrom[tile] & viewerBit) {
                result = false;
            }
            return result;
        }

        bool originalDiscardKnown(const Player& player, TileId tile) {
            return std::any_of(player.discardHistory.begin(), player.discardHistory.end(),
                               [&](const Discard& record) { return record.tile == tile; });
        }
        bool hasActiveCard(const GameState& state, int player, CardId card) {
            return state.mode == GameMode::Saki &&
                   effectiveCard(state, player) == card &&
                   !cardSuppressed(state, player);
        }
    } // namespace

    void refreshCardVisibility(GameState& state) {
        if (state.mode != GameMode::Saki) {
            return;
        }
        for (int kasumi = 0; kasumi < 4; ++kasumi) {
            if (!hasActiveCard(state, kasumi, iwatoKasumiCard) ||
                !state.kasumiSuit[kasumi]) {
                continue;
            }
            for (int owner = 0; owner < 4; ++owner) {
                if (owner == kasumi) {
                    continue;
                }
                for (TileId tile : state.players[owner].hand.concealed) {
                    int type = tileType(tile);
                    int category = type < 27 ? type / 9 : 3;
                    if (category == *state.kasumiSuit[kasumi]) {
                        state.visibility.tileRevealTo[tile] = 0x0f;
                        state.visibility.tileHideFrom[tile] = 0;
                    }
                }
            }
        }
        bool kokajiActive = false;
        for (int player = 0; player < 4; ++player) {
            kokajiActive |= hasActiveCard(state, player, kokajiSukoyaCard);
        }
        if (!kokajiActive) {
            return;
        }
        for (int owner = 0; owner < 4; ++owner) {
            bool affected = false;
            for (int kokaji = 0; kokaji < 4; ++kokaji) {
                affected |= kokaji != owner &&
                            hasActiveCard(state, kokaji, kokajiSukoyaCard);
            }
            if (!affected) {
                continue;
            }
            const Hand& hand = state.players[owner].hand;
            for (int type = 0; type < 34; ++type) {
                std::vector<TileId> concealed;
                for (TileId tile : hand.concealed) {
                    if (tileType(tile) == type) {
                        concealed.push_back(tile);
                    }
                }
                size_t needed = concealed.size() > 1 ? concealed.size() - 1 : 0;
                for (TileId tile : concealed) {
                    if (state.visibility.tileRevealTo[tile] == 0x0f &&
                        state.visibility.tileHideFrom[tile] == 0 && needed > 0) {
                        --needed;
                    }
                }
                std::sort(concealed.begin(), concealed.end(), std::greater<TileId>());
                for (TileId tile : concealed) {
                    if (needed == 0) {
                        break;
                    }
                    if (state.visibility.tileRevealTo[tile] != 0x0f) {
                        state.visibility.tileRevealTo[tile] = 0x0f;
                        state.visibility.tileHideFrom[tile] = 0;
                        --needed;
                    }
                }
            }
        }
    }

    GameView viewFor(const GameState& state, int viewer, const ScoringRules& rules) {
        bit(viewer);
        GameView view{viewer, state.phase, state.endReason, state.currentPlayer,
                      state.turnIsExtra, state.extraTurnsTaken,
                      state.dealer, state.roundWind, state.honbaCount,
                      state.riichiPot, state.cardBetPot, {}, state.wall.live().size(),
                      0, {}, {}, {}, {}, {}, {}, false, {}, {}, {}, {}, {}};
        view.duel = state.duel;
        view.tokiArrangingPlayer = state.tokiPendingPlayer;
        if (state.wall.activeSide()) {
            view.activeWallOwner = (state.dealer + *state.wall.activeSide()) % 4;
        }
        view.replacementCount = state.wall.zoneSize(WallZone::Replacement);
        std::array<bool, 4> winner{};
        if (state.phase == Phase::Ended) {
            for (const WinOutcome& outcome : state.wins) {
                winner[outcome.winner] = true;
            }
        }
        for (int owner = 0; owner < 4; ++owner) {
            const Player& player = state.players[owner];
            SeatView& seat = view.seats[owner];
            seat.score = player.score;
            seat.riichi = player.riichi;
            seat.tenpaiDeclared = state.makoTenpaiDeclared[owner];
            seat.retired = state.retired[owner];
            seat.saeTarget = state.saeTarget[owner];
            seat.deadHand = !state.meldLegal[owner];
            seat.leftHandPlay = state.mayaLeftHandActive[owner];
            seat.ryuukaDeclaredYaku = state.ryuukaDeclaredYaku[owner];
            auto closedChiiOffset = [&](TileId tile) -> std::optional<int> {
                std::vector<ClosedChiiRecord>::const_reverse_iterator record =
                    std::find_if(state.closedChiiTiles[owner].rbegin(),
                                 state.closedChiiTiles[owner].rend(),
                                 [&](const ClosedChiiRecord& item) {
                                     return item.tile == tile;
                                 });
                if (record == state.closedChiiTiles[owner].rend()) {
                    return std::nullopt;
                }
                return (record->sourcePlayer - owner + 4) % 4;
            };
            std::vector<TileId> left, middle, privateTiles, right;
            for (TileId tile : player.hand.concealed) {
                std::optional<int> offset = closedChiiOffset(tile);
                if (!offset) {
                    privateTiles.push_back(tile);
                    continue;
                }
                if (*offset == 3) {
                    left.push_back(tile);
                } else if (*offset == 1) {
                    right.push_back(tile);
                } else {
                    middle.push_back(tile);
                }
            }
            std::vector<TileId> display = left;
            size_t midpoint = privateTiles.size() / 2;
            display.insert(display.end(), privateTiles.begin(),
                           privateTiles.begin() + midpoint);
            display.insert(display.end(), middle.begin(), middle.end());
            display.insert(display.end(), privateTiles.begin() + midpoint,
                           privateTiles.end());
            display.insert(display.end(), right.begin(), right.end());
            for (size_t index = 0; index < display.size(); ++index) {
                TileId tile = display[index];
                if (viewer == owner) {
                    seat.displayToConcealedIndex.push_back(
                        static_cast<size_t>(std::find(player.hand.concealed.begin(),
                                                      player.hand.concealed.end(), tile) -
                                            player.hand.concealed.begin()));
                }
                bool canSee = visible(state, tile, viewer, viewer == owner || winner[owner], owner);
                if (viewer == owner &&
                    std::find(state.mairuHiddenTiles[owner].begin(),
                              state.mairuHiddenTiles[owner].end(), tile) !=
                        state.mairuHiddenTiles[owner].end() &&
                    state.mairuPeekedTile[owner] != tile) {
                    canSee = false;
                }
                std::optional<int> sourceOffset = closedChiiOffset(tile);
                seat.hand.push_back({canSee ? std::optional<TileFace>(faceOf(tile, rules))
                                            : std::nullopt,
                                     !canSee, sourceOffset});
                if (viewer == owner && player.hand.drawn == tile) {
                    seat.drawnIndex = index;
                }
            }
            for (const Discard& discard : player.pond) {
                bool baseline = discard.faceUp ||
                                (viewer == owner && originalDiscardKnown(player, discard.tile));
                bool canSee = visible(state, discard.tile, viewer, baseline);
                seat.pond.push_back({canSee ? std::optional<TileFace>(faceOf(discard.tile, rules))
                                           : std::nullopt,
                                     !discard.faceUp, std::nullopt,
                                     discard.riichiDeclaration, discard.tsumogiri});
            }
            for (const Meld& meld : player.hand.melds) {
                MeldView shown{meld.kind, meld.concealed, {},
                               meld.concealed ? std::nullopt : meld.sourcePlayer,
                               meld.sourcePlayer && !meld.concealed
                                   ? std::optional<int>((*meld.sourcePlayer - owner + 4) % 4)
                                   : std::nullopt,
                                   {}, meld.addedKan};
                for (size_t index = 0; index < meld.tiles.size(); ++index) {
                    TileFace face = faceOf(meld.tiles[index], rules);
                    if (meld.concealed) {
                        face.red.reset();
                    }
                    shown.tiles.push_back(face);
                    if (!meld.concealed && meld.calledTile == meld.tiles[index]) {
                        shown.calledIndex = index;
                    }
                }
                seat.melds.push_back(std::move(shown));
            }
            for (TileId tile : state.kitaTiles[owner]) {
                seat.kita.push_back(faceOf(tile, rules));
            }
        }
        for (int index = 0; index < state.activeIndicators; ++index) {
            view.doraIndicators.push_back(faceOf(state.wall.indicator(index), rules));
        }
        for (TileId tile : state.kanbaraRevealedDora) {
            view.doraIndicators.push_back(faceOf(tile, rules));
        }
        bool shizunoActive = false;
        for (int player = 0; player < 4; ++player) {
            shizunoActive |= hasActiveCard(state, player, takakamoShizunoCard);
        }
        bool revealUra = state.phase == Phase::Ended &&
                         std::any_of(state.wins.begin(), state.wins.end(),
                                     [&](const WinOutcome& outcome) {
                                         bool momoko = hasActiveCard(state, outcome.winner,
                                                                    toyoukoMomokoCard) &&
                                             std::all_of(
                                                 state.players[outcome.winner].hand.melds.begin(),
                                                 state.players[outcome.winner].hand.melds.end(),
                                                 [](const Meld& meld) { return meld.concealed; });
                                         bool specialUra = std::any_of(
                                             outcome.score.yaku.begin(),
                                             outcome.score.yaku.end(),
                                             [](const Yaku& yaku) {
                                                 return yaku.name == "shiiaru raotai" ||
                                                        yaku.name == "shiisuupuutaa";
                                             });
                                         return (state.players[outcome.winner].riichi ||
                                                 momoko || specialUra) &&
                                                (!shizunoActive ||
                                                 hasActiveCard(state, outcome.winner,
                                                               takakamoShizunoCard));
                                     });
        if (revealUra) {
            for (int index = 0; index < state.activeIndicators; ++index) {
                view.uraIndicators.push_back(faceOf(state.wall.uraIndicator(index), rules));
            }
            for (TileId tile : state.kanbaraRevealedUra) {
                view.uraIndicators.push_back(faceOf(tile, rules));
            }
            bool shizunoWinner = std::any_of(state.wins.begin(), state.wins.end(),
                [&](const WinOutcome& outcome) {
                    return state.players[outcome.winner].riichi &&
                           hasActiveCard(state, outcome.winner, takakamoShizunoCard);
                });
            if (shizunoWinner) {
                for (int extra = 0; extra < 2; ++extra) {
                    size_t index = static_cast<size_t>(state.activeIndicators + extra);
                    if (index < 5) {
                        view.uraIndicators.push_back(faceOf(state.wall.uraIndicator(index), rules));
                    } else if (index - 5 < state.wall.live().size()) {
                        view.uraIndicators.push_back(faceOf(state.wall.live()[index - 5], rules));
                    }
                }
            }
        }
        for (WallZone zone : {WallZone::Live, WallZone::Replacement,
                              WallZone::Indicator, WallZone::UraIndicator,
                              WallZone::Filler}) {
            for (size_t index = 0; index < state.wall.zoneSize(zone); ++index) {
                TileId tile = state.wall.slot(zone, index);
                bool normallyPublic = zone == WallZone::Indicator &&
                                      index < static_cast<size_t>(state.activeIndicators);
                if (!normallyPublic && visible(state, tile, viewer, false)) {
                    view.knownWallTiles.push_back({zone, index, faceOf(tile, rules)});
                }
            }
        }
        for (const SetAsideTile& reserved : state.setAside) {
            bool canSee = visible(state, reserved.tile, viewer,
                                  reserved.faceUp || reserved.owner == viewer);
            view.setAside.push_back({reserved.owner,
                                     {canSee ? std::optional<TileFace>(faceOf(reserved.tile, rules))
                                             : std::nullopt,
                                      !reserved.faceUp}});
        }
        if (state.reaction) {
            bool offeredVisible = state.reaction->kind != ReactionKind::Discard ||
                                  state.players[state.reaction->discarder].pond.back().faceUp ||
                                  viewer == state.reaction->discarder ||
                                  visible(state, state.reaction->tile, viewer, false);
            view.reaction = ReactionView{state.reaction->discarder,
                                         state.reaction->kind,
                                         offeredVisible
                                             ? std::optional<TileFace>(
                                                   faceOf(state.reaction->tile, rules))
                                             : std::nullopt,
                                         viewer != state.reaction->discarder &&
                                             !state.reaction->responses[viewer],
                                         {},
                                         state.reaction->pendingRiichi};
            if (state.reaction->kind == ReactionKind::Anchan) {
                if (!state.reaction->kanCommand) {
                    throw std::logic_error("Anchan reaction lacks its declared tiles");
                }
                view.reaction->tile->red.reset();
                for (TileId tile : state.reaction->kanCommand->consumed) {
                    TileFace face = faceOf(tile, rules);
                    face.red.reset();
                    view.reaction->offeredTiles.push_back(face);
                }
            } else {
                if (view.reaction->tile) {
                    view.reaction->offeredTiles.push_back(*view.reaction->tile);
                }
            }
        }
        if (state.prevention && viewer == state.prevention->responder) {
            view.prevention = PreventionView{state.prevention->kind,
                                             state.prevention->kind == PreventionKind::Call
                                                 ? -1 : state.prevention->proposed.player};
        }
        if (state.choice && state.choice->player == viewer) {
            view.choice = ChoiceView{state.choice->point, state.choice->options};
        }
        if (state.funakubo) {
            const FunakuboWindow& window = *state.funakubo;
            FunakuboView exchange{window.owner, window.first, window.second,
                                  state.phase == Phase::Funakubo &&
                                      state.players[viewer].score >= 1500,
                                  state.phase == Phase::Funakubo &&
                                      (viewer == window.first || viewer == window.second) &&
                                      !window.selections[viewer], {}};
            for (int player = 0; player < 4; ++player) {
                exchange.confirmed[player] = window.selections[player].has_value();
            }
            view.funakubo = exchange;
        }
        if (state.drawReveal) {
            view.canShowTenpai = state.drawReveal->structuralTenpai[viewer] &&
                                 !state.drawReveal->responded[viewer];
        }
        return view;
    }

    void revealTileTo(GameState& state, TileId tile, int viewer) {
        if (state.mode != GameMode::Saki) {
            throw std::invalid_argument("Ability visibility requires Saki mode");
        }
        tileType(tile);
        state.visibility.tileRevealTo[tile] |= bit(viewer);
        state.visibility.tileHideFrom[tile] &= ~bit(viewer);
    }
    void hideTileFrom(GameState& state, TileId tile, int viewer) {
        if (state.mode != GameMode::Saki) {
            throw std::invalid_argument("Ability visibility requires Saki mode");
        }
        tileType(tile);
        state.visibility.tileHideFrom[tile] |= bit(viewer);
        state.visibility.tileRevealTo[tile] &= ~bit(viewer);
    }
    void clearTileVisibilityFor(GameState& state, TileId tile, int viewer) {
        if (state.mode != GameMode::Saki) {
            throw std::invalid_argument("Ability visibility requires Saki mode");
        }
        tileType(tile);
        state.visibility.tileRevealTo[tile] &= ~bit(viewer);
        state.visibility.tileHideFrom[tile] &= ~bit(viewer);
    }
    void revealHandTo(GameState& state, int owner, int viewer) {
        if (state.mode != GameMode::Saki) {
            throw std::invalid_argument("Ability visibility requires Saki mode");
        }
        bit(owner);
        state.visibility.handRevealTo[owner] |= bit(viewer);
        state.visibility.handHideFrom[owner] &= ~bit(viewer);
    }
    void hideHandFrom(GameState& state, int owner, int viewer) {
        if (state.mode != GameMode::Saki) {
            throw std::invalid_argument("Ability visibility requires Saki mode");
        }
        bit(owner);
        state.visibility.handHideFrom[owner] |= bit(viewer);
        state.visibility.handRevealTo[owner] &= ~bit(viewer);
    }
} // namespace riichi
