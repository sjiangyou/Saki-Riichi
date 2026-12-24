#include "Game.h"
#include "TileSwap.h"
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
            throw std::runtime_error("Teru/Hatsumi test failed at line " +
                                     std::to_string(location.line()));
        }
    }

    std::array<int, 13> range(int first) {
        std::array<int, 13> result{};
        std::iota(result.begin(), result.end(), first);
        return result;
    }

    GameState dealt(const std::array<std::array<int, 13>, 4>& hands, int firstDraw) {
        std::array<int, 34> copies{};
        std::vector<TileId> order;
        for (int index = 0; index < 13; ++index) {
            for (int player = 0; player < 4; ++player) {
                int type = hands[player][index];
                check(type >= 0 && type < 34 && copies[type] < 4);
                order.push_back(static_cast<TileId>(4 * type + copies[type]++));
            }
        }
        check(copies[firstDraw] < 4);
        order.push_back(static_cast<TileId>(4 * firstDraw + copies[firstDraw]++));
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

    Hand handFromTypes(const std::array<int, 14>& types) {
        Hand hand;
        std::array<int, 34> copies{};
        for (int type : types) {
            hand.concealed.push_back(static_cast<TileId>(4 * type + copies[type]++));
        }
        return hand;
    }

    void hatsumiScoring() {
        GameState state{Wall(123)};
        state.mode = GameMode::Saki;
        state.activeCards[1] = usuzumiHatsumiCard;
        state.players[1].hand = handFromTypes(
            {0, 1, 2, 12, 13, 14, 24, 25, 26, 1, 1, 1, 31, 31});
        // This hand has no ordinary yaku; an opponent's wind meld supplies one.
        WinContext context;
        context.winner = 1;
        context.source = 0;
        context.dealer = 0;
        context.seatWind = 28;
        context.roundWind = 27;
        context.winningTile = state.players[1].hand.concealed.back();
        ScoringPolicy scorer;
        ScoreResult plain = scorer.score(state, context);
        check(!plain.eligible);
        state.players[0].hand.melds.push_back(
            {MeldKind::Triplet, {108, 109, 110}, false, 2, 108});
        ScoreResult bonus = scorer.score(state, context);
        check(bonus.eligible && bonus.yakuHan == 1);
        state.duel = DuelState{2, 1};
        check(!scorer.score(state, context).eligible);
        state.duel.reset();

        state.players[1].hand = handFromTypes(
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 28, 28, 28, 31, 31});
        context.winningTile = state.players[1].hand.concealed.back();
        state.players[0].hand.melds.clear();
        ScoreResult seatWind = scorer.score(state, context);
        check(seatWind.eligible);
        auto seatYaku = std::find_if(seatWind.yaku.begin(), seatWind.yaku.end(),
                                    [](const Yaku& yaku) {
                                        return yaku.name == "yakuhai seat wind";
                                    });
        check(seatYaku != seatWind.yaku.end() && seatYaku->han == 1);
        check(std::any_of(seatWind.yaku.begin(), seatWind.yaku.end(),
                          [](const Yaku& yaku) {
                              return yaku.name == "hatsumi wind melds" && yaku.han == 1;
                          }));
    }

    void teruHonbaOnSwapAndWin() {
        Game game(123, GameMode::Saki);
        GameState state = game.state();
        state.activeCards[2] = miyanagaTeruCard;
        swapTiles(state, {TileZone::ConcealedHand, 0, 0},
                  {TileZone::ConcealedHand, 0, 1});
        check(state.honbaCount == 1);
        swapTilesBatch(state, {
            {{TileZone::ConcealedHand, 0, 0}, {TileZone::ConcealedHand, 1, 1}},
            {{TileZone::ConcealedHand, 2, 0}, {TileZone::ConcealedHand, 3, 1}}
        });
        check(state.honbaCount == 2);
        state.activeCards[0] = meganDavinCard;
        state.duelDecided[0] = true;
        state.duel = DuelState{0, 2};
        swapTiles(state, {TileZone::ConcealedHand, 0, 0},
                  {TileZone::ConcealedHand, 0, 1});
        check(state.honbaCount == 2);

        const std::array<int, 13> winner =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
        GameState ready = dealt({winner, range(13), range(13), range(13)}, 31);
        ready.activeCards[0] = miyanagaTeruCard;
        ready.honbaCount = 2;
        Game win(ready);
        win.apply({Action::Draw, 0, {}});
        win.apply({Action::Win, 0, win.state().players[0].hand.drawn});
        const WinOutcome& outcome = win.state().wins.front();
        check(outcome.score.eligible && outcome.score.han > 1);
        GameState withoutHonba = ready;
        withoutHonba.honbaCount = 0;
        Game ordinary(withoutHonba);
        ordinary.apply({Action::Draw, 0, {}});
        ordinary.apply({Action::Win, 0, ordinary.state().players[0].hand.drawn});
        check(outcome.payments.size() == 3);
        for (size_t index = 0; index < outcome.payments.size(); ++index) {
            check(outcome.payments[index].points ==
                  ordinary.state().wins[0].payments[index].points + 200 * outcome.score.han);
        }
    }

    void teruHonbaOnCallAndRiichiDeclaration() {
        std::array<int, 13> first = range(0);
        std::array<int, 13> second =
            {0, 0, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23};
        GameState state = dealt({first, second, range(13), range(13)}, 24);
        state.activeCards[2] = miyanagaTeruCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId zero = *std::find_if(game.state().players[0].hand.concealed.begin(),
                                    game.state().players[0].hand.concealed.end(),
                                    [](TileId tile) { return tileType(tile) == 0; });
        game.apply({Action::Discard, 0, zero});
        check(game.state().honbaCount == 0);
        std::vector<Command> reactions = game.legalReactions(1);
        std::vector<Command>::const_iterator pon =
            std::find_if(reactions.begin(), reactions.end(), [](const Command& command) {
                return command.action == Action::Pon;
            });
        check(pon != reactions.end());
        game.apply(*pon);
        game.apply({Action::Pass, 2, {}});
        game.apply({Action::Pass, 3, {}});
        check(game.state().honbaCount == 1);

        const std::array<int, 13> waiting =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 3};
        GameState riichiState = dealt({waiting, range(13), range(13), range(13)}, 3);
        riichiState.activeCards[1] = miyanagaTeruCard;
        Game riichi(riichiState);
        riichi.apply({Action::Draw, 0, {}});
        riichi.apply({Action::Riichi, 0, riichi.state().players[0].hand.drawn});
        check(riichi.state().honbaCount == 1);
        for (int player = 1; player < 4; ++player) {
            riichi.apply({Action::Pass, player, {}});
        }
        check(riichi.state().honbaCount == 1);
    }
}

int main() {
    try {
        hatsumiScoring();
        teruHonbaOnSwapAndWin();
        teruHonbaOnCallAndRiichiDeclaration();
        std::cout << "Teru and Hatsumi tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
