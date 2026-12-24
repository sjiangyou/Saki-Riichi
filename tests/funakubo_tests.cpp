#include "Game.h"
#include "View.h"
#include <algorithm>
#include <array>
#include <iostream>
#include <numeric>
#include <source_location>
#include <stdexcept>

using namespace riichi;

namespace {
    void check(bool condition,
               std::source_location at = std::source_location::current()) {
        if (!condition) {
            throw std::runtime_error("Funakubo test failed at line " +
                                     std::to_string(at.line()));
        }
    }

    std::array<int, 13> range(int start) {
        std::array<int, 13> types{};
        std::iota(types.begin(), types.end(), start);
        return types;
    }

    GameState dealt() {
        std::array<std::array<int, 13>, 4> hands =
            {range(0), range(0), range(13), range(13)};
        std::array<int, 34> copies{};
        std::vector<TileId> order;
        for (int index = 0; index < 13; ++index) {
            for (int player = 0; player < 4; ++player) {
                int type = hands[player][index];
                order.push_back(static_cast<TileId>(4 * type + copies[type]++));
            }
        }
        order.push_back(static_cast<TileId>(4 * 27 + copies[27]++));
        for (int type = 0; type < 34; ++type) {
            while (copies[type] < 4) {
                order.push_back(static_cast<TileId>(4 * type + copies[type]++));
            }
        }
        GameState state{Wall(order)};
        state.mode = GameMode::Saki;
        state.activeCards[0] = funakuboHirokoCard;
        for (int index = 0; index < 13; ++index) {
            for (Player& player : state.players) {
                player.hand.concealed.push_back(state.wall.draw());
            }
        }
        return state;
    }

    Game proposed(GameState state = dealt(), const std::string& pair = "funakubo:0:1") {
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        check(game.state().phase == Phase::Choice);
        check(std::find(game.state().choice->options.begin(),
                        game.state().choice->options.end(), pair) !=
              game.state().choice->options.end());
        game.apply({Action::Choose, 0, {}, {}, pair});
        check(game.state().phase == Phase::Funakubo);
        return game;
    }

    void select(Game& game, int player, std::vector<TileId> tiles) {
        game.apply({Action::Choose, player, {}, std::move(tiles), "funakubo:tiles"});
    }

    void refusalAtEitherStage() {
        Game game = proposed();
        check(viewFor(game.state(), 3).funakubo->canDecline);
        int payer = game.state().players[3].score;
        int owner = game.state().players[0].score;
        game.apply({Action::Choose, 3, {}, {}, "funakubo:decline"});
        check(game.state().phase == Phase::Discard);
        check(game.state().players[3].score == payer - 1500);
        check(game.state().players[0].score == owner + 1500);
        check(game.state().funakuboPayments.size() == 1);
        check(game.state().funakuboPayments.front().from == 3);
        check(game.state().funakuboPayments.front().to == 0);
        check(game.state().funakuboPayments.front().points == 1500);

        game = proposed();
        std::vector<TileId> first = game.state().players[0].hand.concealed;
        std::vector<TileId> second = game.state().players[1].hand.concealed;
        select(game, 0, {first[0], first[1], first[2]});
        check(game.state().phase == Phase::Funakubo);
        check(viewFor(game.state(), 0).funakubo->canDecline);
        check(!viewFor(game.state(), 0).funakubo->canSelect);
        game.apply({Action::Choose, 2, {}, {}, "funakubo:decline"});
        check(game.state().phase == Phase::Discard);
        check(game.state().players[0].hand.concealed == first);
        check(game.state().players[1].hand.concealed == second);

        game = proposed();
        int ownScore = game.state().players[0].score;
        game.apply({Action::Choose, 0, {}, {}, "funakubo:decline"});
        check(game.state().players[0].score == ownScore);
        check(game.state().funakuboPayments.empty());
    }

    void simultaneousExchangeAndDrawnSlot() {
        Game game = proposed();
        std::vector<TileId> first = game.state().players[0].hand.concealed;
        std::vector<TileId> second = game.state().players[1].hand.concealed;
        TileId drawn = *game.state().players[0].hand.drawn;
        select(game, 0, {drawn, first[0], first[1]});
        select(game, 1, {second[0], second[1], second[2]});
        check(game.state().phase == Phase::Discard);
        check(!game.state().funakubo);
        check(game.state().players[0].hand.drawn == second[0]);
        for (TileId tile : {drawn, first[0], first[1]}) {
            check(std::find(game.state().players[1].hand.concealed.begin(),
                            game.state().players[1].hand.concealed.end(), tile) !=
                  game.state().players[1].hand.concealed.end());
        }
        for (TileId tile : {second[0], second[1], second[2]}) {
            check(std::find(game.state().players[0].hand.concealed.begin(),
                            game.state().players[0].hand.concealed.end(), tile) !=
                  game.state().players[0].hand.concealed.end());
        }
        Game::validateIntegrity(game.state());
    }

    void narukaPreventionAndSuppression() {
        GameState state = dealt();
        state.activeCards[2] = motouchiNarukaCard;
        Game game = proposed(state);
        std::vector<TileId> first = game.state().players[0].hand.concealed;
        std::vector<TileId> second = game.state().players[1].hand.concealed;
        select(game, 0, {first[0], first[1], first[2]});
        select(game, 1, {second[0], second[1], second[2]});
        check(game.state().phase == Phase::Prevention);
        check(game.state().prevention->responder == 2);
        game.apply({Action::Prevent, 2, {}});
        check(game.state().phase == Phase::Discard);
        check(game.state().players[0].hand.concealed == first);
        check(game.state().players[1].hand.concealed == second);
        check(game.state().cardBetPot == 1000);

        game = proposed(state);
        first = game.state().players[0].hand.concealed;
        second = game.state().players[1].hand.concealed;
        select(game, 0, {first[0], first[1], first[2]});
        select(game, 1, {second[0], second[1], second[2]});
        game.apply({Action::Pass, 2, {}});
        check(game.state().phase == Phase::Discard);
        check(game.state().players[0].hand.concealed != first);

        state = dealt();
        state.activeCards[2] = meganDavinCard;
        state.duel = DuelState{2, 0};
        state.duelDecided[2] = true;
        Game suppressed(state);
        suppressed.apply({Action::Draw, 0, {}});
        check(suppressed.state().phase == Phase::Discard);
    }

    void seventhDiscardAndRiichiEligibility() {
        GameState state = dealt();
        state.funakuboUsed[0][0] = true;
        for (int count = 0; count < 6; ++count) {
            TileId tile = state.wall.takeLive(0);
            state.players[0].pond.push_back({tile, false, true});
            state.players[0].discardHistory.push_back({tile, false, true});
            state.players[0].discardedTypes.push_back(tileType(tile));
        }
        rebuildFuritenTiles(state);
        Game seventh(state);
        seventh.apply({Action::Draw, 0, {}});
        check(seventh.state().phase == Phase::Choice);
        check(std::find(seventh.state().choice->options.begin(),
                        seventh.state().choice->options.end(),
                        "funakubo:0:1") != seventh.state().choice->options.end());

        state.players[1].riichi = true;
        Game blocked(state);
        blocked.apply({Action::Draw, 0, {}});
        check(blocked.state().phase == Phase::Choice);
        check(std::none_of(blocked.state().choice->options.begin(),
                           blocked.state().choice->options.end(),
                           [](const std::string& option) {
                               return option.find(":1") != std::string::npos;
                           }));
    }
}

int main() {
    try {
        refusalAtEitherStage();
        simultaneousExchangeAndDrawnSlot();
        narukaPreventionAndSuppression();
        seventhDiscardAndRiichiEligibility();
        std::cout << "Funakubo tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
