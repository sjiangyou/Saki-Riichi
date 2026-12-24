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
    void check(bool value, std::source_location location = std::source_location::current()) {
        if (!value) {
            throw std::runtime_error("Win choice card test failed at line " +
                                     std::to_string(location.line()));
        }
    }

    template <class Function> void rejects(Function action) {
        bool rejected = false;
        try {
            action();
        } catch (const std::exception&) {
            rejected = true;
        }
        check(rejected);
    }

    GameState dealt(const std::array<int, 13>& winner, int firstDraw) {
        std::array<int, 13> first{};
        std::array<int, 13> second{};
        std::iota(first.begin(), first.end(), 0);
        std::iota(second.begin(), second.end(), 13);
        std::array<std::array<int, 13>, 4> hands = {winner, first, second, first};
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
        for (int type : {31, 32}) {
            for (int copy = 0; copy < 2 && copies[type] < 4; ++copy) {
                order.push_back(static_cast<TileId>(4 * type + copies[type]++));
            }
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

    size_t liveIndex(const GameState& state, int type) {
        const std::vector<TileId>& live = state.wall.live();
        std::vector<TileId>::const_iterator found =
            std::find_if(live.begin(), live.end(), [&](TileId tile) {
                return tileType(tile) == type;
            });
        check(found != live.end());
        return static_cast<size_t>(found - live.begin());
    }

    void giveType(GameState& state, int player, int type) {
        swapTiles(state, {TileZone::ConcealedHand, 0, player},
                  {TileZone::LiveWall, liveIndex(state, type)});
    }

    void addPondTile(GameState& state, int player, int type) {
        TileId tile = state.wall.takeLive(liveIndex(state, type));
        state.players[player].pond.push_back({tile, false, true});
        state.players[player].discardHistory.push_back({tile, false, true});
        state.players[player].discardedTypes.push_back(type);
    }

    void passReactions(Game& game) {
        for (int player = 0; player < 4 && game.state().phase == Phase::Reaction; ++player) {
            if (player != game.state().reaction->discarder &&
                !game.state().reaction->responses[player]) {
                game.apply({Action::Pass, player, {}});
            }
        }
    }

    constexpr std::array<int, 13> waitOnWhite =
        {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
    constexpr std::array<int, 13> waitOnOneMan =
        {1, 2, 3, 9, 10, 11, 18, 19, 20, 27, 27, 27, 0};
    constexpr std::array<int, 13> noManzu =
        {9, 10, 11, 18, 19, 20, 22, 23, 24, 27, 27, 27, 31};

    void testTomoeWhiteDragon() {
        GameState state = dealt(waitOnWhite, 31);
        state.activeCards[0] = karijukuTomoeCard;
        Game win(state);
        win.apply({Action::Draw, 0, {}});
        win.apply({Action::Win, 0, win.state().players[0].hand.drawn});
        check(win.state().wins[0].score.abilityHan == 2);

        Game turn(state);
        turn.apply({Action::Draw, 0, {}});
        turn.apply({Action::Discard, 0, turn.state().players[0].hand.drawn});
        passReactions(turn);
        check(turn.state().currentPlayer == 0 && turn.state().turnIsExtra);
    }

    void testTomoeDragonRonAndFuriten() {
        GameState state = dealt(waitOnOneMan, 0);
        state.activeCards[0] = karijukuTomoeCard;
        state.players[0].riichi = true;
        state.currentPlayer = 1;
        giveType(state, 1, 32);
        GameState beforeDiscard = state;
        addPondTile(state, 0, 32);
        Game game(state);
        check(!game.isFuriten(0));
        game.apply({Action::Draw, 1, {}});
        TileId dragon = *std::find_if(game.state().players[1].hand.concealed.begin(),
                                      game.state().players[1].hand.concealed.end(),
                                      [](TileId tile) { return tileType(tile) == 32; });
        game.apply({Action::Discard, 1, dragon});
        game.apply({Action::Win, 0, dragon});
        passReactions(game);
        check(game.state().wins.size() == 1 && game.state().wins[0].winner == 0);

        state.players[0].riichiFuriten = true;
        Game riichiFuriten(state);
        check(riichiFuriten.isFuriten(0));
        addPondTile(beforeDiscard, 0, 0);
        Game ordinaryWaitFuriten(beforeDiscard);
        check(ordinaryWaitFuriten.isFuriten(0));
    }

    void testMiharuChoiceAndBonus() {
        GameState state = dealt(noManzu, 31);
        state.activeCards[0] = yoshitomeMiharuCard;
        Game early(state);
        early.apply({Action::Draw, 0, {}});
        check(early.state().choice && early.state().choice->options.size() == 3);
        early.apply({Action::Choose, 0, {}, {}, "miharu:manzu"});
        early.apply({Action::Win, 0, early.state().players[0].hand.drawn});
        check(early.state().wins[0].score.abilityHan == 2);

        addPondTile(state, 0, 0);
        Game later(state);
        later.apply({Action::Draw, 0, {}});
        later.apply({Action::Choose, 0, {}, {}, "miharu:manzu"});
        later.apply({Action::Win, 0, later.state().players[0].hand.drawn});
        check(later.state().wins[0].score.abilityHan == 1);

        GameState containingSuit = dealt(waitOnWhite, 31);
        containingSuit.activeCards[0] = yoshitomeMiharuCard;
        Game noBonus(containingSuit);
        noBonus.apply({Action::Draw, 0, {}});
        noBonus.apply({Action::Choose, 0, {}, {}, "miharu:manzu"});
        noBonus.apply({Action::Win, 0, noBonus.state().players[0].hand.drawn});
        check(noBonus.state().wins[0].score.abilityHan == 0);

        for (int index = 1; index < 6; ++index) {
            TileId tile = state.wall.draw();
            state.players[0].pond.push_back({tile, false, true});
            state.players[0].discardHistory.push_back({tile, false, true});
            state.players[0].discardedTypes.push_back(tileType(tile));
        }
        Game seventh(state);
        seventh.apply({Action::Draw, 0, {}});
        check(seventh.state().choice && seventh.state().choice->options.size() == 3);
        rejects([&] { seventh.apply({Action::Pass, 0, {}}); });
        seventh.apply({Action::Choose, 0, {}, {}, "miharu:pinzu"});
        check(seventh.state().miharuSuit[0] == 1);
    }

    Game ronAgainstMiharu(bool miharu) {
        GameState state = dealt(waitOnOneMan, 0);
        state.activeCards[0] = tsurutaHimekoCard;
        state.himekoMinimumHan[0] = 5;
        state.currentPlayer = 1;
        state.honbaCount = 1;
        state.riichiPot = 1000;
        giveType(state, 1, 0);
        if (miharu) {
            state.activeCards[1] = yoshitomeMiharuCard;
            state.miharuSuit[1] = 0;
        }
        Game game(state);
        game.apply({Action::Draw, 1, {}});
        TileId winningTile = *std::find_if(game.state().players[1].hand.concealed.begin(),
                                           game.state().players[1].hand.concealed.end(),
                                           [](TileId tile) { return tileType(tile) == 0; });
        game.apply({Action::Discard, 1, winningTile});
        game.apply({Action::Win, 0, winningTile});
        passReactions(game);
        return game;
    }

    void testMiharuPayment() {
        Game normal = ronAgainstMiharu(false);
        Game reduced = ronAgainstMiharu(true);
        const WinOutcome& normalWin = normal.state().wins[0];
        const WinOutcome& reducedWin = reduced.state().wins[0];
        check(normalWin.score.limit == Limit::Mangan);
        check(normalWin.payments[0].points == 12300);
        check(reducedWin.payments[0].points == 6200);
        check(reducedWin.riichiPotAward == normalWin.riichiPotAward);
    }
}

int main() {
    try {
        testTomoeWhiteDragon();
        testTomoeDragonRonAndFuriten();
        testMiharuChoiceAndBonus();
        testMiharuPayment();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
