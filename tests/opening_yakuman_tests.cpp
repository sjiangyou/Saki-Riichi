#include "Game.h"
#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>

using namespace riichi;

namespace {
    void check(bool value) {
        if (!value) {
            throw std::runtime_error("Opening yakuman test failed");
        }
    }

    constexpr std::array<int, 13> waitOnWhite =
        {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};

    GameState dealt(GameMode mode, int winner, bool suehara = false) {
        std::array<bool, 136> used{};
        std::array<TileId, 13> winnerTiles{};
        auto reserve = [&](int type) -> TileId {
            for (int copy = 0; copy < 4; ++copy) {
                TileId tile = static_cast<TileId>(4 * type + copy);
                if (!used[tile]) {
                    used[tile] = true;
                    return tile;
                }
            }
            throw std::logic_error("No physical tile for fixture");
        };
        for (int index = 0; index < 13; ++index) {
            winnerTiles[index] = reserve(waitOnWhite[index]);
        }
        TileId north = suehara ? reserve(30) : 0;
        TileId firstDraw = reserve(winner == 0 ? 31 : 26);
        TileId secondDraw = winner == 0 ? 0 : reserve(31);
        std::vector<TileId> order;
        for (int index = 0; index < 13; ++index) {
            for (int player = 0; player < 4; ++player) {
                if (player == winner) {
                    order.push_back(winnerTiles[index]);
                } else if (suehara && player == 0 && index == 0) {
                    order.push_back(north);
                } else {
                    for (int tile = 0; tile < 136; ++tile) {
                        if (!used[tile]) {
                            used[tile] = true;
                            order.push_back(static_cast<TileId>(tile));
                            break;
                        }
                    }
                }
            }
        }
        order.push_back(firstDraw);
        if (winner != 0) {
            order.push_back(secondDraw);
        }
        for (int tile = 0; tile < 136; ++tile) {
            if (!used[tile]) {
                order.push_back(static_cast<TileId>(tile));
            }
        }
        GameState state{Wall(order)};
        state.mode = mode;
        if (suehara) {
            state.activeCards[0] = sueharaKyoukoCard;
        }
        for (int index = 0; index < 13; ++index) {
            for (Player& player : state.players) {
                player.hand.concealed.push_back(state.wall.draw());
            }
        }
        return state;
    }

    bool hasYaku(const ScoreResult& score, const std::string& name) {
        return std::any_of(score.yaku.begin(), score.yaku.end(), [&](const Yaku& yaku) {
            return yaku.name == name;
        });
    }

    void firstDecisionTenhou(GameMode mode) {
        Game game(dealt(mode, 0));
        game.apply({Action::Draw, 0, {}});
        TileId tile = *game.state().players[0].hand.drawn;
        game.apply({Action::Win, 0, tile});
        check(hasYaku(game.state().wins.front().score, "tenhou"));
        check(!hasYaku(game.state().wins.front().score, "chiihou"));
    }

    void firstDrawnTurnChiihou(GameMode mode) {
        Game game(dealt(mode, 1));
        game.apply({Action::Draw, 0, {}});
        TileId discard = *game.state().players[0].hand.drawn;
        game.apply({Action::Discard, 0, discard});
        for (int player = 1; player < 4; ++player) {
            game.apply({Action::Pass, player, {}});
        }
        game.apply({Action::Draw, 1, {}});
        TileId tile = *game.state().players[1].hand.drawn;
        game.apply({Action::Win, 1, tile});
        check(hasYaku(game.state().wins.front().score, "chiihou"));
        check(!hasYaku(game.state().wins.front().score, "tenhou"));
    }

    void southMayHaveTenhouInSaki() {
        GameState state = dealt(GameMode::Saki, 1);
        // Model Hiroko's future hand transfer: South holds the first winning draw.
        TileId winningTile = state.wall.takeLive(1);
        state.players[1].hand.concealed.push_back(winningTile);
        state.players[1].hand.drawn = winningTile;
        state.currentPlayer = 1;
        state.phase = Phase::Discard;
        state.hirokoHaipaiPassed = true;
        Game game(state);
        game.apply({Action::Win, 1, winningTile});
        check(hasYaku(game.state().wins.front().score, "tenhou"));
    }

    void kitaBreaksChiihou() {
        GameState state = dealt(GameMode::Saki, 1, true);
        state.extraTurnCooldown[0] = true;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId north = game.legalKita(0).front();
        game.apply({Action::Kita, 0, north});
        for (int player = 1; player < 4; ++player) {
            game.apply({Action::Pass, player, {}});
        }
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Discard, 0, game.state().players[0].hand.drawn});
        for (int player = 1; player < 4; ++player) {
            game.apply({Action::Pass, player, {}});
        }
        game.apply({Action::Draw, 1, {}});
        game.apply({Action::Win, 1, game.state().players[1].hand.drawn});
        check(!hasYaku(game.state().wins.front().score, "chiihou"));
    }

    void noncallAbilityKeepsChiihou() {
        GameState state = dealt(GameMode::Saki, 1);
        state.activeCards[1] = mayaYukikoCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Discard, 0, game.state().players[0].hand.drawn});
        for (int player = 1; player < 4; ++player) {
            game.apply({Action::Pass, player, {}});
        }
        game.apply({Action::Draw, 1, {}});
        game.apply({Action::DeclareLeftHand, 1, {}});
        game.apply({Action::Win, 1, game.state().players[1].hand.drawn});
        check(hasYaku(game.state().wins.front().score, "chiihou"));
    }

    void declarationBreaksTenhou() {
        GameState state = dealt(GameMode::Saki, 0);
        state.activeCards[0] = mayaYukikoCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::DeclareLeftHand, 0, {}});
        game.apply({Action::Win, 0, game.state().players[0].hand.drawn});
        check(!hasYaku(game.state().wins.front().score, "tenhou"));
    }
}

int main() {
    firstDecisionTenhou(GameMode::Ordinary);
    firstDecisionTenhou(GameMode::Saki);
    firstDrawnTurnChiihou(GameMode::Ordinary);
    firstDrawnTurnChiihou(GameMode::Saki);
    southMayHaveTenhouInSaki();
    kitaBreaksChiihou();
    noncallAbilityKeepsChiihou();
    declarationBreaksTenhou();
    std::cout << "Opening yakuman tests passed\n";
}
