#include "Game.h"
#include <algorithm>
#include <array>
#include <iostream>
#include <numeric>
#include <source_location>
#include <stdexcept>

using namespace riichi;

namespace {
    void check(bool condition, std::source_location location =
                   std::source_location::current()) {
        if (!condition) {
            throw std::runtime_error("Choe/Sumire test failed at line " +
                                     std::to_string(location.line()));
        }
    }

    GameState dealt(const std::array<int, 13>& firstHand, int firstDraw) {
        std::array<int, 13> other{};
        std::iota(other.begin(), other.end(), 0);
        std::array<std::array<int, 13>, 4> hands = {firstHand, other, other, other};
        std::array<int, 34> copies{};
        std::vector<TileId> order;
        for (int index = 0; index < 13; ++index) {
            for (int player = 0; player < 4; ++player) {
                int type = hands[player][index];
                check(copies[type] < 4);
                order.push_back(static_cast<TileId>(4 * type + copies[type]++));
            }
        }
        check(copies[firstDraw] < 4);
        order.push_back(static_cast<TileId>(4 * firstDraw + copies[firstDraw]++));
        while (copies[31] < 4) {
            order.push_back(static_cast<TileId>(4 * 31 + copies[31]++));
        }
        for (int type = 0; type < 34; ++type) {
            while (copies[type] < 4) {
                order.push_back(static_cast<TileId>(4 * type + copies[type]++));
            }
        }
        GameState state{Wall(order)};
        state.mode = GameMode::Saki;
        for (int index = 0; index < 13; ++index) {
            for (Player& player : state.players) {
                player.hand.concealed.push_back(state.wall.draw());
            }
        }
        return state;
    }

    constexpr std::array<int, 13> waiting =
        {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};

    bool hasHistoricalRon(const Game& game, int player) {
        const std::vector<Command> options = game.legalReactions(player);
        return std::any_of(options.begin(), options.end(), [](const Command& option) {
            return option.action == Action::Win &&
                   option.choice.rfind("sumire:", 0) == 0;
        });
    }

    void sumireChoice() {
        GameState state = dealt(waiting, 31);
        state.activeCards[0] = hiroseSumireCard;
        Game game(state);
        check(game.state().phase == Phase::Choice);
        check(game.state().choice->options.size() == 3);
        game.apply({Action::Choose, 0, {}, {}, "sumire:1"});
        check(game.state().sumireTarget[0] == 1);
    }

    GameState historicalState(bool faceUp = true, bool claimed = false) {
        GameState state = dealt(waiting, 5);
        state.activeCards[0] = hiroseSumireCard;
        state.sumireTarget[0] = 1;
        state.currentPlayer = 1;
        std::vector<TileId>::const_iterator old =
            std::find_if(state.wall.live().begin(), state.wall.live().end(),
                         [](TileId id) { return tileType(id) == 31; });
        check(old != state.wall.live().end());
        TileId tile = state.wall.takeLive(static_cast<size_t>(old - state.wall.live().begin()));
        state.players[1].discardHistory.push_back({tile, false, faceUp, claimed});
        state.players[1].discardedTypes.push_back(31);
        if (claimed) {
            state.setAside.push_back({tile, 2, true});
        } else {
            state.players[1].pond.push_back({tile, false, faceUp});
        }
        return state;
    }

    void sumireHistoricalRon() {
        for (bool claimed : {false, true}) {
            Game game(historicalState(true, claimed));
            game.apply({Action::Draw, 1, {}});
            game.apply({Action::Discard, 1, game.state().players[1].hand.drawn});
            check(hasHistoricalRon(game, 0));
            std::vector<Command> options = game.legalReactions(0);
            Command ron = *std::find_if(options.begin(), options.end(),
                                        [](const Command& option) {
                                            return option.action == Action::Win &&
                                                   option.choice == "sumire:0";
                                        });
            check(tileType(*ron.tile) == 31);
            game.apply(ron);
            for (int player = 2; player < 4 && game.state().phase == Phase::Reaction;
                 ++player) {
                game.apply({Action::Pass, player, {}});
            }
            check(game.state().phase == Phase::Ended);
            check(game.state().wins[0].score.eligible);
        }
    }

    void sumireExclusions() {
        Game hidden(historicalState(false));
        hidden.apply({Action::Draw, 1, {}});
        hidden.apply({Action::Discard, 1, hidden.state().players[1].hand.drawn});
        check(!hasHistoricalRon(hidden, 0));

        Game passed(historicalState());
        passed.apply({Action::Draw, 1, {}});
        passed.apply({Action::Discard, 1, passed.state().players[1].hand.drawn});
        check(hasHistoricalRon(passed, 0));
        passed.apply({Action::Pass, 0, {}});
        check(passed.state().players[0].temporaryFuriten);

        GameState state = historicalState();
        TileId current = state.wall.takeLive(0);
        state.players[1].pond.push_back({current, false, false});
        state.players[1].discardHistory.push_back({current, false, false});
        state.players[1].discardedTypes.push_back(tileType(current));
        state.reaction = ReactionWindow{1, current};
        state.reaction->lastLiveTile = true;
        state.phase = Phase::Reaction;
        Game facedown(state);
        check(hasHistoricalRon(facedown, 0));
        std::vector<Command> options = facedown.legalReactions(0);
        Command ron = *std::find_if(options.begin(), options.end(),
                                    [](const Command& option) {
                                        return option.action == Action::Win &&
                                               option.choice == "sumire:0";
                                    });
        facedown.apply(ron);
        facedown.apply({Action::Pass, 2, {}});
        facedown.apply({Action::Pass, 3, {}});
        check(std::none_of(facedown.state().wins[0].score.yaku.begin(),
                           facedown.state().wins[0].score.yaku.end(),
                           [](const Yaku& yaku) {
                               return yaku.name.find("houtei") != std::string::npos;
                           }));
    }

    void choeSwap() {
        GameState state = dealt(waiting, 27);
        state.activeCards[0] = choeMyeonghwaCard;
        state.currentPlayer = 1;
        Game game(state);
        game.apply({Action::Draw, 1, {}});
        game.apply({Action::Discard, 1, game.state().players[1].hand.drawn});
        check(game.state().phase == Phase::Choice);
        check(std::find(game.state().choice->options.begin(),
                        game.state().choice->options.end(), "choe:0") !=
              game.state().choice->options.end());
        TileId held = game.state().players[0].hand.concealed[0];
        TileId offered = game.state().reaction->tile;
        game.apply({Action::Choose, 0, {}, {}, "choe:0"});
        check(game.state().players[0].hand.concealed[0] == offered);
        check(game.state().reaction->tile == held);
    }

    void choeBlocksOrdinaryWin() {
        GameState state = dealt(waiting, 31);
        state.activeCards[1] = choeMyeonghwaCard;
        state.dealer = 1;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        check(!game.canTsumo(0));

        GameState natural = dealt({0, 8, 9, 17, 18, 26, 27, 28, 29,
                                    30, 31, 32, 33}, 27);
        natural.activeCards[1] = choeMyeonghwaCard;
        natural.dealer = 1;
        Game yakuman(natural);
        yakuman.apply({Action::Draw, 0, {}});
        check(yakuman.canTsumo(0));
    }
}

int main() {
    try {
        sumireChoice();
        sumireHistoricalRon();
        sumireExclusions();
        choeSwap();
        choeBlocksOrdinaryWin();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
