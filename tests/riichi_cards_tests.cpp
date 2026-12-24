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
            throw std::runtime_error("Riichi card test failed at line " +
                                     std::to_string(location.line()));
        }
    }

    std::array<int, 13> range(int first) {
        std::array<int, 13> result{};
        std::iota(result.begin(), result.end(), first);
        return result;
    }

    GameState dealt(const std::array<std::array<int, 13>, 4>& hands, int drawType) {
        std::array<int, 34> copies{};
        std::vector<TileId> order;
        for (int index = 0; index < 13; ++index) {
            for (int player = 0; player < 4; ++player) {
                int type = hands[player][index];
                check(copies[type] < 4);
                order.push_back(static_cast<TileId>(4 * type + copies[type]++));
            }
        }
        check(copies[drawType] < 4);
        order.push_back(static_cast<TileId>(4 * drawType + copies[drawType]++));
        for (int type = 33; type >= 0; --type) {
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

    void acceptRiichi(Game& game) {
        for (int player = 1; player < 4; ++player) {
            game.apply({Action::Pass, player, {}});
        }
        check(game.state().players[0].riichi);
    }

    void hanadaBetAndRank() {
        std::array<int, 13> waiting =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 3};
        GameState state = dealt({waiting, range(13), range(13), range(13)}, 3);
        state.activeCards[0] = hanadaKirameCard;
        state.players[0].score = 0;
        state.players[1].score = 27000;
        state.players[2].score = 26000;
        state.players[3].score = 25000;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId tile = *game.state().players[0].hand.drawn;
        check(!game.legalRiichiDiscards(0, "hanada:half").empty());
        game.apply({Action::Riichi, 0, tile, {}, "hanada:half"});
        check(game.state().reaction->riichiBet == 0);
        check(game.state().reaction->hanadaExtraUra == 9);
        acceptRiichi(game);
        check(game.state().players[0].score == 0);
        check(game.state().riichiPot == 0);
        check(game.state().hanadaExtraUra[0] == 9);

        state.players[0].score = 25000;
        state.players[1].score = 30000;
        state.players[2].score = 28000;
        state.players[3].score = 25000;
        Game tied(state);
        tied.apply({Action::Draw, 0, {}});
        tile = *tied.state().players[0].hand.drawn;
        tied.apply({Action::Riichi, 0, tile, {}, "hanada:half"});
        check(tied.state().reaction->riichiBet == 12500);
        check(tied.state().reaction->hanadaExtraUra == 0);
        acceptRiichi(tied);
        check(tied.state().riichiPot == 12500);
    }

    void ikedaRiichi() {
        std::array<int, 13> waiting =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 3};
        GameState state = dealt({waiting, range(13), range(13), range(13)}, 3);
        state.activeCards[0] = ikedaKanaCard;
        state.players[0].score = 5000;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId tile = *game.state().players[0].hand.drawn;
        check(!game.legalRiichiDiscards(0, "ikeda:inazuma").empty());
        game.apply({Action::Riichi, 0, tile, {}, "ikeda:inazuma"});
        check(game.state().riichiPot == 0);
        check(!game.state().ikedaInazumaUsed[0]);
        acceptRiichi(game);
        check(game.state().riichiPot == 5000);
        check(game.state().players[0].score == 0);
        check(game.state().ikedaInazumaUsed[0]);
        check(game.state().ikedaInazumaActive[0]);
        WinContext context;
        context.winner = 0;
        context.source = 1;
        context.dealer = 0;
        context.seatWind = 27;
        context.roundWind = 27;
        context.riichi = true;
        context.winningTile = static_cast<TileId>(4 * 3 + 2);
        ScoringPolicy policy;
        ScoreResult score = policy.score(game.state(), context);
        auto inazuma = std::find_if(score.yaku.begin(), score.yaku.end(),
                                    [](const Yaku& yaku) {
                                        return yaku.name == "inazuma riichi";
                                    });
        check(inazuma != score.yaku.end() && inazuma->han == 5);

        state.players[0].score = 4999;
        Game underfunded(state);
        underfunded.apply({Action::Draw, 0, {}});
        check(underfunded.legalRiichiDiscards(0, "ikeda:inazuma").empty());
        state.players[0].score = 5000;
        state.players[1].score = 5000;
        Game tied(state);
        tied.apply({Action::Draw, 0, {}});
        check(tied.legalRiichiDiscards(0, "ikeda:inazuma").empty());
    }

    Hand completedHand() {
        Hand hand;
        std::array<int, 34> copies{};
        for (int type : {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 3, 3}) {
            hand.concealed.push_back(static_cast<TileId>(4 * type + copies[type]++));
        }
        hand.drawn = hand.concealed.back();
        return hand;
    }

    void ikedaOneHanYaku() {
        GameState state{1};
        state.mode = GameMode::Saki;
        state.activeCards[0] = ikedaKanaCard;
        state.players[0].hand = completedHand();
        state.players[0].score = 1000;
        WinContext context;
        context.winner = 0;
        context.source = 0;
        context.tsumo = true;
        context.dealer = 0;
        context.seatWind = 27;
        context.roundWind = 27;
        context.winningTile = state.players[0].hand.drawn;
        ScoringPolicy policy;
        ScoreResult last = policy.score(state, context);
        check(last.eligible);
        check(std::all_of(last.yaku.begin(), last.yaku.end(),
                          [](const Yaku& yaku) { return yaku.han != 1; }));
        state.players[1].score = 1000;
        ScoreResult tied = policy.score(state, context);
        check(std::any_of(tied.yaku.begin(), tied.yaku.end(),
                          [](const Yaku& yaku) { return yaku.han == 1; }));
    }

    void inazumaCanceledByRon() {
        std::array<int, 13> eastWait =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 3};
        std::array<int, 13> dragonWait =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 31, 31, 31, 3};
        GameState state = dealt({eastWait, dragonWait, range(13), range(13)}, 3);
        state.activeCards[0] = ikedaKanaCard;
        state.players[0].score = 5000;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Riichi, 0, *game.state().players[0].hand.drawn,
                    {}, "ikeda:inazuma"});
        std::vector<Command> options = game.legalReactions(1);
        auto ron = std::find_if(options.begin(), options.end(),
                                [](const Command& command) {
                                    return command.action == Action::Win;
                                });
        check(ron != options.end());
        game.apply(*ron);
        game.apply({Action::Pass, 2, {}});
        game.apply({Action::Pass, 3, {}});
        check(game.state().endReason == EndReason::Win);
        check(!game.state().ikedaInazumaUsed[0]);
        check(game.state().riichiPot == 0);
    }

    void hanadaUraBeyondFixedSlots() {
        std::array<int, 13> waiting =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 3};
        GameState state = dealt({waiting, range(13), range(13), range(13)}, 3);
        state.activeCards[0] = hanadaKirameCard;
        Game drawn(state);
        drawn.apply({Action::Draw, 0, {}});
        state = drawn.state();
        state.players[0].riichi = true;
        state.openingInterrupted = true;
        size_t target = state.wall.live().size() - 2;
        const std::vector<TileId>& live = state.wall.live();
        auto found = std::find_if(live.begin(), live.end(),
                                  [](TileId tile) { return tileType(tile) == 26; });
        check(found != live.end());
        size_t source = static_cast<size_t>(found - live.begin());
        std::swap(state.wall.slot(WallZone::Live, source),
                  state.wall.slot(WallZone::Live, target));
        state.hanadaExtraUra[0] = 4;
        Game four(state);
        four.apply({Action::Win, 0, state.players[0].hand.drawn});
        state.hanadaExtraUra[0] = 5;
        Game five(state);
        five.apply({Action::Win, 0, state.players[0].hand.drawn});
        check(five.state().wins[0].score.uraHan ==
              four.state().wins[0].score.uraHan + 1);
    }

    void hanadaZeroFloor() {
        std::array<int, 13> terminals =
            {0, 8, 9, 17, 18, 26, 27, 28, 29, 30, 31, 32, 33};
        GameState state = dealt({range(13), range(13), terminals, range(13)}, 0);
        state.currentPlayer = 2;
        state.activeCards[0] = hanadaKirameCard;
        state.activeCards[1] = nellyVirsaladzeCard;
        state.players[0].score = 500;
        Game protectedHand(state);
        protectedHand.apply({Action::Draw, 2, {}});
        protectedHand.apply({Action::NineTerminals, 2, {}});
        check(protectedHand.state().players[0].score == 0);
        check(protectedHand.state().hanadaZeroUsed[0]);
        state.hanadaZeroUsed[0] = true;
        Game laterHand(state);
        laterHand.apply({Action::Draw, 2, {}});
        laterHand.apply({Action::NineTerminals, 2, {}});
        check(laterHand.state().players[0].score == -500);
    }

    void mahoBorrowedCardIsSoleAbility() {
        GameState state{1};
        state.mode = GameMode::Saki;
        state.activeCards[0] = yumenoMahoCard;
        state.borrowedCards[0] = ikedaKanaCard;
        check(effectiveCard(state, 0) == ikedaKanaCard);
        Game::validateIntegrity(state);
        state.activeCards[0] = nanpoKazueCard;
        bool rejected = false;
        try {
            Game::validateIntegrity(state);
        } catch (const std::logic_error&) {
            rejected = true;
        }
        check(rejected);
    }
}

int main() {
    try {
        hanadaBetAndRank();
        ikedaRiichi();
        ikedaOneHanYaku();
        inazumaCanceledByRon();
        hanadaUraBeyondFixedSlots();
        hanadaZeroFloor();
        mahoBorrowedCardIsSoleAbility();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
