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
            throw std::runtime_error("Koromo/Yoshiko test failed at line " +
                                     std::to_string(location.line()));
        }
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
        while (copies[33] < 4) {
            order.push_back(static_cast<TileId>(4 * 33 + copies[33]++));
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

    void leaveOneLive(GameState& state) {
        while (state.wall.live().size() > 1) {
            state.wall.appendLiveEndToDeadEnd();
        }
    }

    void koromoGuaranteedLastTile() {
        constexpr std::array<int, 13> waiting =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
        GameState state = dealt(waiting, 5);
        state.activeCards[0] = amaeKoromoCard;
        leaveOneLive(state);
        Game tsumo(state);
        tsumo.apply({Action::Draw, 0, {}});
        check(tsumo.canTsumo(0));
        tsumo.apply({Action::Win, 0, tsumo.state().players[0].hand.drawn});
        check(tsumo.state().wins[0].score.eligible);

        state.currentPlayer = 1;
        Game ron(state);
        ron.apply({Action::Draw, 1, {}});
        ron.apply({Action::Discard, 1, ron.state().players[1].hand.drawn});
        ron.apply({Action::Win, 0, ron.state().reaction->tile});
        for (int player = 2; player < 4 && ron.state().phase == Phase::Reaction; ++player) {
            ron.apply({Action::Pass, player, {}});
        }
        check(ron.state().phase == Phase::Ended);

        state.players[0].temporaryFuriten = true;
        Game furiten(state);
        furiten.apply({Action::Draw, 1, {}});
        furiten.apply({Action::Discard, 1, furiten.state().players[1].hand.drawn});
        check(furiten.isFuriten(0));
        bool denied = true;
        for (const Command& option : furiten.legalReactions(0)) {
            denied &= option.action != Action::Win;
        }
        check(denied);

        GameState permanent = dealt(waiting, 5);
        permanent.activeCards[0] = amaeKoromoCard;
        permanent.currentPlayer = 1;
        TileId prior = permanent.wall.draw();
        permanent.players[0].pond.push_back({prior, false, true});
        permanent.players[0].discardHistory.push_back({prior, false, true});
        permanent.players[0].discardedTypes.push_back(tileType(prior));
        leaveOneLive(permanent);
        Game ownDiscard(permanent);
        check(!ownDiscard.isFuriten(0));
        ownDiscard.apply({Action::Draw, 1, {}});
        ownDiscard.apply({Action::Discard, 1,
                          ownDiscard.state().players[1].hand.drawn});
        check(ownDiscard.isFuriten(0));
    }

    void koromoWallMovement() {
        Game initial(140, GameMode::Saki);
        GameState state = initial.state();
        state.activeCards[0] = amaeKoromoCard;
        state.players[0].riichi = true;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        size_t live = game.state().wall.live().size();
        game.apply({Action::Discard, 0, game.state().players[0].hand.drawn});
        check(game.state().phase == Phase::Choice);
        check(std::find(game.state().choice->options.begin(),
                        game.state().choice->options.end(), "koromo:2") !=
              game.state().choice->options.end());
        game.apply({Action::Choose, 0, {}, {}, "koromo:2"});
        check(game.state().wall.live().size() == live - 2);

        while (state.wall.live().size() > 2) {
            state.wall.appendLiveEndToDeadEnd();
        }
        Game oneRemaining(state);
        oneRemaining.apply({Action::Draw, 0, {}});
        oneRemaining.apply({Action::Discard, 0,
                            oneRemaining.state().players[0].hand.drawn});
        check(oneRemaining.state().phase == Phase::Choice);
        check(oneRemaining.state().choice->options.size() == 1 &&
              oneRemaining.state().choice->options.front() == "koromo:1");
        oneRemaining.apply({Action::Choose, 0, {}, {}, "koromo:1"});
        check(oneRemaining.state().wall.empty());
    }

    void yoshikoPairAndYaku() {
        constexpr std::array<int, 13> waiting =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
        GameState state = dealt(waiting, 31);
        state.activeCards[0] = kainouYoshikoCard;
        const std::vector<TileId>& live = state.wall.live();
        std::vector<TileId>::const_iterator nineMan =
            std::find_if(live.begin(), live.end(), [](TileId tile) {
                return tileType(tile) == 8;
            });
        check(nineMan != live.end());
        swapTiles(state, {TileZone::UraIndicator, 0},
                  {TileZone::LiveWall,
                   static_cast<size_t>(nineMan - live.begin())});
        state.openingInterrupted = true;
        Game scoring(state);
        scoring.apply({Action::Draw, 0, {}});
        scoring.apply({Action::Win, 0, scoring.state().players[0].hand.drawn});
        check(std::any_of(scoring.state().wins[0].score.yaku.begin(),
                          scoring.state().wins[0].score.yaku.end(),
                          [](const Yaku& yaku) { return yaku.name == "uumensai" &&
                                                        yaku.han == 3; }));
        check(scoring.state().wins[0].score.uraHan >= 1);

        bool tested = false;
        for (std::uint32_t seed = 0; seed < 100 && !tested; ++seed) {
            Game random(seed, GameMode::Saki);
            GameState candidate = random.state();
            candidate.activeCards[0] = kainouYoshikoCard;
            const std::vector<TileId>& hand = candidate.players[0].hand.concealed;
            for (size_t first = 0; first < hand.size() && !tested; ++first) {
                for (size_t second = first + 1; second < hand.size(); ++second) {
                    if (tileType(hand[first]) != tileType(hand[second])) {
                        continue;
                    }
                    Game game(candidate);
                    size_t live = game.state().wall.live().size();
                    game.apply({Action::YoshikoPairDraw, 0, {},
                                {hand[first], hand[second]}});
                    check(game.state().players[0].pond.size() == 2);
                    check(game.state().players[0].pond[0].uncallable &&
                          game.state().players[0].pond[1].uncallable);
                    check(game.state().players[0].discardHistory.size() == 2);
                    check(game.state().players[0].hand.concealed.size() == 14);
                    check(game.state().wall.live().size() == live - 3);

                    GameState south = candidate;
                    south.roundWind = 28;
                    south.activeCards[1] = nanpoKazueCard;
                    for (int discard = 0; discard < 11; ++discard) {
                        TileId tile = south.wall.draw();
                        south.players[0].pond.push_back({tile, false, true});
                        south.players[0].discardHistory.push_back({tile, false, true});
                        south.players[0].discardedTypes.push_back(tileType(tile));
                    }
                    Game row(south);
                    row.apply({Action::YoshikoPairDraw, 0, {},
                               {hand[first], hand[second]}});
                    check(row.state().players[0].pond.size() == 13);
                    check(row.state().firstSecondRowTile == hand[first]);
                    check(row.state().choice &&
                          std::find(row.state().choice->options.begin(),
                                    row.state().choice->options.end(), "nanpo:draw") !=
                              row.state().choice->options.end());
                    tested = true;
                    break;
                }
            }
        }
        check(tested);
    }

    void yuuLaterDiscardBoundary() {
        constexpr std::array<int, 13> chunPair =
            {33, 33, 0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27};
        GameState protectedPair = dealt(chunPair, 5);
        protectedPair.activeCards[0] = kainouYoshikoCard;
        protectedPair.activeCards[1] = matsumiYuuCard;
        for (size_t index = 0; index < 2; ++index) {
            const std::vector<TileId>& live = protectedPair.wall.live();
            std::vector<TileId>::const_iterator chun =
                std::find_if(live.begin(), live.end(), [](TileId tile) {
                    return tileType(tile) == 33;
                });
            check(chun != live.end());
            swapTiles(protectedPair, {TileZone::ConcealedHand, index, 1},
                      {TileZone::LiveWall,
                       static_cast<size_t>(chun - live.begin())});
        }
        std::vector<TileId> pair;
        for (TileId tile : protectedPair.players[0].hand.concealed) {
            if (tileType(tile) == 33) {
                pair.push_back(tile);
            }
        }
        check(pair.size() == 2);
        Game blocked(protectedPair);
        blocked.apply({Action::YoshikoPairDraw, 0, {}, pair});
        check(blocked.state().phase == Phase::Discard);
        blocked.apply({Action::Discard, 0, blocked.state().players[0].hand.drawn});
        std::vector<Command> blockedReactions = blocked.legalReactions(1);
        check(std::none_of(blockedReactions.begin(), blockedReactions.end(),
                           [](const Command& option) {
                               return option.action == Action::PastPon;
                           }));
        GameState swapped = blocked.state();
        swapTiles(swapped, {TileZone::Pond, 0, 0},
                  {TileZone::ConcealedHand, 0, 2});
        check(!swapped.players[0].pond[0].uncallable);

        GameState ordinary = dealt(
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31}, 31);
        ordinary.activeCards[0] = kainouYoshikoCard;
        ordinary.activeCards[1] = matsumiYuuCard;
        const std::vector<TileId>& live = ordinary.wall.live();
        std::vector<TileId>::const_iterator chun =
            std::find_if(live.begin(), live.end(), [](TileId tile) {
                return tileType(tile) == 33;
            });
        check(chun != live.end());
        TileId older = *chun;
        ordinary.wall.takeLive(static_cast<size_t>(chun - live.begin()));
        ordinary.players[0].pond.push_back({older, false, true});
        ordinary.players[0].discardHistory.push_back({older, false, true});
        ordinary.players[0].discardedTypes.push_back(33);
        for (size_t index = 0; index < 2; ++index) {
            const std::vector<TileId>& remaining = ordinary.wall.live();
            std::vector<TileId>::const_iterator copy =
                std::find_if(remaining.begin(), remaining.end(),
                             [](TileId tile) { return tileType(tile) == 33; });
            check(copy != remaining.end());
            swapTiles(ordinary, {TileZone::ConcealedHand, index, 1},
                      {TileZone::LiveWall,
                       static_cast<size_t>(copy - remaining.begin())});
        }
        Game allowed(ordinary);
        allowed.apply({Action::YoshikoPairDraw, 0, {},
                       {ordinary.players[0].hand.concealed[9],
                        ordinary.players[0].hand.concealed[10]}});
        check(allowed.state().phase == Phase::Discard);
        allowed.apply({Action::Discard, 0, allowed.state().players[0].hand.drawn});
        std::vector<Command> reactions = allowed.legalReactions(1);
        check(std::any_of(reactions.begin(), reactions.end(),
                          [&](const Command& option) {
                              return option.action == Action::PastPon &&
                                     option.tile == older;
                          }));
    }
}

int main() {
    try {
        koromoGuaranteedLastTile();
        koromoWallMovement();
        yoshikoPairAndYaku();
        yuuLaterDiscardBoundary();
        std::cout << "Koromo and Yoshiko tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
