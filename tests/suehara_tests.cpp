#include "Game.h"
#include "View.h"
#include <algorithm>
#include <iostream>
#include <numeric>
#include <stdexcept>

using namespace riichi;

namespace {
    void check(bool value) {
        if (!value) {
            throw std::runtime_error("Suehara test failed");
        }
    }

    GameState prepared() {
        std::vector<TileId> order(136);
        std::iota(order.begin(), order.end(), 0);
        std::swap(order[0], order[120]);
        std::swap(order[52], order[121]);
        GameState state{Wall(order)};
        state.mode = GameMode::Saki;
        state.activeCards[0] = sueharaKyoukoCard;
        for (int index = 0; index < 13; ++index) {
            for (Player& player : state.players) {
                player.hand.concealed.push_back(state.wall.draw());
            }
        }
        return state;
    }

    void rotatedWallKeepsIndicator() {
        Wall wall(8);
        TileId indicator = wall.indicator(0);
        std::vector<TileId> original = wall.dead();
        wall.rotateDeadEndToReplacementFront();
        check(wall.indicator(0) == indicator);
        check(wall.dead().front() == original[10]);
        check(wall.zoneSize(WallZone::Replacement) == 8);
        for (int draw = 0; draw < 4; ++draw) {
            TileId appended = wall.live().back();
            wall.drawReplacement();
            check(wall.dead().back() == appended);
            check(wall.indicator(0) == indicator);
            check(wall.dead().size() == 14);
        }
        check(wall.indicator(3) == wall.dead()[wall.zoneSize(WallZone::Replacement) + 6]);
        for (int draw = 0; draw < 4; ++draw) {
            wall.drawReplacement();
            check(wall.indicator(0) == indicator);
            check(wall.dead().size() == 14);
        }
        check(!wall.replacementAvailable());
        check(wall.zoneSize(WallZone::Indicator) == 5);

        Wall afterKan(9);
        TileId originalIndicator = afterKan.indicator(0);
        afterKan.drawReplacement();
        afterKan.rotateDeadEndToReplacementFront();
        check(afterKan.indicator(0) == originalIndicator);
        check(afterKan.zoneSize(WallZone::Replacement) == 7);
    }

    void kitaOpensRonWindowAndDrawsReplacement() {
        GameState state = prepared();
        state.players[1].ippatsu = true;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        check(game.state().sueharaWallRotated[0]);
        check(game.state().wall.zoneSize(WallZone::Replacement) == 8);
        std::vector<TileId> options = game.legalKita(0);
        check(options.size() == 2);
        TileId north = options.front();
        TileId expected = game.state().wall.dead().front();
        size_t liveBefore = game.state().wall.live().size();
        game.apply({Action::Kita, 0, north});
        check(game.state().openingInterrupted);
        check(!game.state().players[1].ippatsu);
        check(game.state().reaction->kind == ReactionKind::Kita);
        check(game.state().kitaTiles[0] == std::vector<TileId>{north});
        check(viewFor(game.state(), 1).seats[0].kita.size() == 1);
        for (int player = 1; player < 4; ++player) {
            game.apply({Action::Pass, player, {}});
        }
        check(game.state().phase == Phase::Draw);
        check(game.state().pendingReplacement);
        check(game.state().callThisTurn == Action::Kita);
        game.apply({Action::Draw, 0, {}});
        check(game.state().players[0].hand.drawn == expected);
        check(game.state().replacementDraw);
        check(game.state().wall.live().size() == liveBefore - 1);
        check(game.state().wall.dead().size() == 14);
    }

    void kitaMayBeRonnedWithoutChankan() {
        const std::vector<int> waitTypes =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 30};
        std::vector<TileId> order;
        std::array<bool, 136> used{};
        auto choose = [&](int type) {
            for (int copy = 0; copy < 4; ++copy) {
                TileId tile = static_cast<TileId>(4 * type + copy);
                if (!used[tile]) {
                    used[tile] = true;
                    return tile;
                }
            }
            throw std::logic_error("No physical tile for test");
        };
        auto filler = [&]() {
            for (int tile = 0; tile < 136; ++tile) {
                if (!used[tile] && tileType(static_cast<TileId>(tile)) != 30) {
                    used[tile] = true;
                    return static_cast<TileId>(tile);
                }
            }
            throw std::logic_error("No filler tile for test");
        };
        for (int index = 0; index < 13; ++index) {
            for (int player = 0; player < 4; ++player) {
                order.push_back(player == 1 ? choose(waitTypes[index])
                                : player == 0 && index == 0 ? choose(30) : filler());
            }
        }
        for (int tile = 0; tile < 136; ++tile) {
            if (!used[tile]) {
                order.push_back(static_cast<TileId>(tile));
            }
        }
        GameState state{Wall(order)};
        state.mode = GameMode::Saki;
        state.activeCards[0] = sueharaKyoukoCard;
        for (int index = 0; index < 13; ++index) {
            for (Player& player : state.players) {
                player.hand.concealed.push_back(state.wall.draw());
            }
        }
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId north = game.legalKita(0).front();
        game.apply({Action::Kita, 0, north});
        std::vector<Command> reactions = game.legalReactions(1);
        check(std::any_of(reactions.begin(), reactions.end(), [](const Command& reaction) {
            return reaction.action == Action::Win;
        }));
        game.apply({Action::Win, 1, north});
        game.apply({Action::Pass, 2, {}});
        game.apply({Action::Pass, 3, {}});
        check(game.state().phase == Phase::Ended);
        check(game.state().kitaTiles[0] == std::vector<TileId>{north});
        check(std::none_of(game.state().wins.front().score.yaku.begin(),
                           game.state().wins.front().score.yaku.end(), [](const Yaku& yaku) {
            return yaku.name == "chankan";
        }));
    }

    void discardExtraTurnAndChiiRestriction() {
        Game extra(prepared());
        extra.apply({Action::Draw, 0, {}});
        extra.apply({Action::Discard, 0, static_cast<TileId>(4)});
        for (int player = 1; player < 4; ++player) {
            extra.apply({Action::Pass, player, {}});
        }
        check(extra.state().currentPlayer == 0);
        check(extra.state().turnIsExtra);

        GameState chiiState = prepared();
        chiiState.activeCards[0].reset();
        chiiState.activeCards[1] = sueharaKyoukoCard;
        Game chii(chiiState);
        chii.apply({Action::Draw, 0, {}});
        chii.apply({Action::Discard, 0, static_cast<TileId>(4)});
        std::vector<Command> reactions = chii.legalReactions(1);
        check(std::none_of(reactions.begin(), reactions.end(), [](const Command& reaction) {
            return reaction.action == Action::Chii || reaction.action == Action::ClosedChii;
        }));
    }
}

int main() {
    rotatedWallKeepsIndicator();
    kitaOpensRonWindowAndDrawsReplacement();
    kitaMayBeRonnedWithoutChankan();
    discardExtraTurnAndChiiRestriction();
    std::cout << "Suehara tests passed\n";
}
