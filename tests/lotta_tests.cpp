#include "Match.h"
#include "View.h"
#include "TileSwap.h"
#include <algorithm>
#include <array>
#include <source_location>
#include <stdexcept>

using namespace riichi;

namespace {
    void check(bool condition,
               std::source_location location = std::source_location::current()) {
        if (!condition) {
            throw std::runtime_error("Lotta test failed at line " +
                                     std::to_string(location.line()));
        }
    }

    GameState prepared(bool secondRon = false) {
        constexpr std::array<int, 13> first =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
        constexpr std::array<int, 13> second =
            {3, 4, 5, 12, 13, 14, 21, 22, 23, 32, 32, 32, 31};
        constexpr std::array<int, 13> third =
            {0, 1, 2, 6, 7, 8, 24, 25, 26, 33, 33, 33, 31};
        std::array<bool, 136> used{};
        std::array<std::array<TileId, 13>, 4> hands{};
        auto choose = [&](int type) {
            for (int copy = 0; copy < 4; ++copy) {
                TileId tile = static_cast<TileId>(4 * type + copy);
                if (!used[tile]) {
                    used[tile] = true;
                    return tile;
                }
            }
            throw std::logic_error("Fixture tile exhausted");
        };
        for (int index = 0; index < 13; ++index) {
            hands[0][index] = choose(first[index]);
            hands[1][index] = choose(second[index]);
            if (secondRon) {
                hands[2][index] = choose(third[index]);
            }
        }
        for (int player = secondRon ? 3 : 2; player < 4; ++player) {
            int slot = 0;
            for (int tile = 0; tile < 136 && slot < 13; ++tile) {
                if (!used[tile] && tileType(static_cast<TileId>(tile)) != 31) {
                    used[tile] = true;
                    hands[player][slot++] = static_cast<TileId>(tile);
                }
            }
        }
        std::vector<TileId> order;
        for (int index = 0; index < 13; ++index) {
            for (int player = 0; player < 4; ++player) {
                order.push_back(hands[player][index]);
            }
        }
        order.push_back(choose(31));
        for (int tile = 0; tile < 136; ++tile) {
            if (!used[tile]) {
                order.push_back(static_cast<TileId>(tile));
            }
        }
        GameState state{Wall(order)};
        state.mode = GameMode::Saki;
        state.activeCards[0] = niemannLottaCard;
        for (int index = 0; index < 13; ++index) {
            for (Player& player : state.players) {
                player.hand.concealed.push_back(state.wall.draw());
            }
        }
        return state;
    }

    void flowerAndContinuation() {
        check(niemannLottaCard == 10);
        GameState seeded = Game(17, GameMode::Saki).state();
        seeded.activeCards[0] = niemannLottaCard;
        Game physical(seeded);
        std::optional<std::uint8_t> activeSide = physical.state().wall.activeSide();
        size_t seededLive = physical.state().wall.live().size();
        physical.apply({Action::Draw, 0, {}});
        check(physical.state().wall.activeSide() == activeSide);
        check(physical.state().wall.live().size() == seededLive);

        Game game(prepared());
        size_t liveBefore = game.state().wall.live().size();
        game.apply({Action::Draw, 0, {}});
        check(game.state().flowerCreated);
        check(game.state().wall.live().size() == liveBefore);
        check(game.state().players[0].hand.drawn == flowerTileId);
        check(game.canTsumo(0));
        bool rejected = false;
        try {
            game.apply({Action::Discard, 0, flowerTileId});
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        check(rejected);
        rejected = false;
        try {
            GameState state = game.state();
            swapTiles(state, {TileZone::ConcealedHand, 13, 0},
                      {TileZone::LiveWall, 0});
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        check(rejected);
        game.apply({Action::Win, 0, flowerTileId});
        check(game.state().phase == Phase::Draw);
        check(game.state().retired[0]);
        check(game.state().currentPlayer == 1);
        check(game.state().wins.size() == 1);
        check(game.state().wins[0].score.flowerIdentity.has_value());
        check(!viewFor(game.state(), 1).seats[0].hand[0].face);
        game.apply({Action::Draw, 1, {}});
        game.apply({Action::Win, 1, *game.state().players[1].hand.drawn});
        check(game.state().phase == Phase::Ended);
        check(game.state().wins.size() == 2);
        check(game.state().wins[1].winningGroup == 1);
        check(viewFor(game.state(), 1).seats[0].hand[0].face.has_value());
    }

    void ronContinuation(bool doubleRon) {
        GameState state = prepared(doubleRon);
        state.currentPlayer = 1;
        state.phase = Phase::Draw;
        Game game(state);
        game.apply({Action::Draw, 1, {}});
        TileId white = *game.state().players[1].hand.drawn;
        check(tileType(white) == 31);
        game.apply({Action::Discard, 1, white});
        game.apply({Action::Win, 0, white});
        if (doubleRon) {
            game.apply({Action::Win, 2, white});
        } else {
            game.apply({Action::Pass, 2, {}});
        }
        game.apply({Action::Pass, 3, {}});
        check(game.state().wins.size() == (doubleRon ? 2u : 1u));
        if (doubleRon) {
            check(game.state().phase == Phase::Ended);
            check(!game.state().retired[0]);
            check(viewFor(game.state(), 1).seats[0].hand[0].face.has_value());
        } else {
            check(game.state().phase == Phase::Draw);
            check(game.state().currentPlayer == 1);
            check(game.state().retired[0]);
        }
    }

    void nullFlowerChombo() {
        Game first(prepared());
        first.apply({Action::Draw, 0, {}});
        GameState state = first.state();
        state.activeCards[1] = meganDavinCard;
        state.duelDecided[1] = true;
        state.duel = DuelState{1, 0};
        Game suppressed(state);
        check(!suppressed.canTsumo(0));

        GameState restored = state;
        restored.duel.reset();
        restored.duelDecided[1] = false;
        restored.activeCards[1].reset();
        Game active(restored);
        check(active.canTsumo(0));

        for (int player = 0; player < 4; ++player) {
            const std::vector<TileId>& live = state.wall.live();
            std::vector<TileId>::const_iterator tile =
                std::find_if(live.begin(), live.end(), [](TileId candidate) {
                    int type = tileType(candidate);
                    return type < 27 && type % 9 > 0 && type % 9 < 8;
                });
            check(tile != live.end());
            TileId discarded = state.wall.takeLive(tile - live.begin());
            state.players[player].pond.push_back({discarded, false});
            state.players[player].discardHistory.push_back({discarded, false});
        }
        state.phase = Phase::DrawReveal;
        state.drawReveal = DrawRevealWindow{};
        state.drawReveal->responded.fill(true);
        state.drawReveal->responded[1] = false;
        Game draw(state);
        draw.apply({Action::Pass, 1, {}});
        check(draw.state().phase == Phase::Ended);
        check(draw.state().drawOutcome->chombo[0]);
        check(draw.state().players[0].score == 17000);
        check(draw.state().cardBetPot == 8000);
    }

    Game afterLottaWin() {
        Game game(prepared());
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Win, 0, flowerTileId});
        return game;
    }

    void retiredPaymentsAndMatchAdvance() {
        Game laterWin = afterLottaWin();
        laterWin.apply({Action::Draw, 1, {}});
        laterWin.apply({Action::Win, 1,
                        *laterWin.state().players[1].hand.drawn});
        check(laterWin.state().phase == Phase::Ended);
        check(laterWin.state().wins[1].payments.size() == 2);
        for (const Payment& payment : laterWin.state().wins[1].payments) {
            check(payment.from != 0);
        }
        MatchRules rules;
        rules.mode = GameMode::Saki;
        MatchAdvance laterAdvance = decideMatchAdvance(rules, laterWin.state());
        check(laterAdvance.nextDealer == 0);
        check(laterAdvance.nextHonba == 1);

        GameState state = afterLottaWin().state();
        for (int player = 0; player < 4; ++player) {
            const std::vector<TileId>& live = state.wall.live();
            std::vector<TileId>::const_iterator tile =
                std::find_if(live.begin(), live.end(), [](TileId candidate) {
                    int type = tileType(candidate);
                    return type < 27 && type % 9 > 0 && type % 9 < 8;
                });
            check(tile != live.end());
            TileId discarded = state.wall.takeLive(tile - live.begin());
            state.players[player].pond.push_back({discarded, false});
            state.players[player].discardHistory.push_back({discarded, false});
        }
        state.phase = Phase::DrawReveal;
        state.choice.reset();
        state.drawReveal = DrawRevealWindow{};
        state.drawReveal->structuralTenpai[1] = true;
        state.drawReveal->responded.fill(true);
        state.drawReveal->responded[1] = false;
        Game draw(state);
        draw.apply({Action::ShowTenpai, 1, {}});
        check(draw.state().phase == Phase::Ended);
        int total = 0;
        for (const Payment& payment : draw.state().drawOutcome->payments) {
            check(payment.from != 0 && payment.to != 0);
            total += payment.points;
        }
        check(total == 2000);
        MatchAdvance drawAdvance = decideMatchAdvance(rules, draw.state());
        check(drawAdvance.nextDealer == 0);
        check(drawAdvance.nextHonba == 1);
    }

    void retiredSeatSkipsReactionsAndTurns() {
        Game game = afterLottaWin();
        game.apply({Action::Draw, 1, {}});
        TileId tile = *game.state().players[1].hand.drawn;
        game.apply({Action::Discard, 1, tile});
        check(game.state().reaction->responses[0].has_value());
        check(game.legalReactions(0).empty());
        game.apply({Action::Pass, 2, {}});
        game.apply({Action::Pass, 3, {}});
        check(game.state().currentPlayer == 2);
        check(game.state().phase == Phase::Draw);
    }

    void flowerCountsAsDora() {
        Game first(prepared());
        first.apply({Action::Draw, 0, {}});
        GameState state = first.state();
        Hand& hand = state.players[0].hand;
        std::vector<TileId>::iterator oneMan =
            std::find_if(hand.concealed.begin(), hand.concealed.end(),
                         [](TileId tile) { return tileType(tile) == 0; });
        check(oneMan != hand.concealed.end());
        TileId discarded = *oneMan;
        hand.concealed.erase(oneMan);
        hand.drawn.reset();
        state.players[0].pond.push_back({discarded, false});
        state.players[0].discardHistory.push_back({discarded, false});
        state.players[0].discardedTypes.push_back(0);
        const std::vector<TileId>& live = state.wall.live();
        std::vector<TileId>::const_iterator indicator =
            std::find_if(live.begin() + 1, live.end(),
                         [](TileId tile) { return tileType(tile) == 8; });
        check(indicator != live.end());
        swapTiles(state, {TileZone::Indicator, 0},
                  {TileZone::LiveWall, static_cast<size_t>(indicator - live.begin())});
        state.phase = Phase::Draw;
        state.choice.reset();
        state.openingInterrupted = true;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        check(game.canTsumo(0));
        game.apply({Action::Win, 0, *game.state().players[0].hand.drawn});
        check(game.state().wins[0].score.flowerIdentity == 0);
        check(game.state().wins[0].score.doraHan >= 1);
        check(game.state().wins[0].score.redHan == 0);
    }

    void flowerCanBeFifthCopy() {
        constexpr std::array<int, 13> target =
            {0, 0, 0, 0, 9, 10, 11, 18, 19, 20, 15, 15, 15};
        std::array<bool, 136> used{};
        std::array<std::array<TileId, 13>, 4> hands{};
        for (int index = 0; index < 13; ++index) {
            for (int copy = 0; copy < 4; ++copy) {
                TileId tile = static_cast<TileId>(4 * target[index] + copy);
                if (!used[tile]) {
                    used[tile] = true;
                    hands[0][index] = tile;
                    break;
                }
            }
        }
        int next = 0;
        for (int player = 1; player < 4; ++player) {
            for (int index = 0; index < 13; ++index) {
                while (used[next]) {
                    ++next;
                }
                hands[player][index] = static_cast<TileId>(next);
                used[next++] = true;
            }
        }
        std::vector<TileId> order;
        for (int index = 0; index < 13; ++index) {
            for (int player = 0; player < 4; ++player) {
                order.push_back(hands[player][index]);
            }
        }
        for (int tile = 0; tile < 136; ++tile) {
            if (!used[tile]) {
                order.push_back(static_cast<TileId>(tile));
            }
        }
        GameState state{Wall(order)};
        state.mode = GameMode::Saki;
        state.activeCards[0] = niemannLottaCard;
        for (int index = 0; index < 13; ++index) {
            for (Player& player : state.players) {
                player.hand.concealed.push_back(state.wall.draw());
            }
        }
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        check(game.canTsumo(0));
        game.apply({Action::Win, 0, flowerTileId});
        check(game.state().wins[0].score.flowerIdentity == 0);
    }

    void retiredSeatCannotBeChosenForExchange() {
        GameState state = afterLottaWin().state();
        state.activeCards[1] = funakuboHirokoCard;
        Game game(state);
        game.apply({Action::Draw, 1, {}});
        check(game.state().phase == Phase::Choice);
        bool offered = false;
        for (const std::string& option : game.state().choice->options) {
            if (option.rfind("funakubo:", 0) == 0) {
                offered = true;
                check(option.find('0', 9) == std::string::npos);
            }
        }
        check(offered);
    }

    int laterRonPayment(int honba) {
        GameState state = prepared(true);
        state.honbaCount = honba;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Win, 0, flowerTileId});
        game.apply({Action::Draw, 1, {}});
        TileId white = *game.state().players[1].hand.drawn;
        game.apply({Action::Discard, 1, white});
        game.apply({Action::Win, 2, white});
        game.apply({Action::Pass, 3, {}});
        check(game.state().phase == Phase::Ended);
        check(game.state().wins[1].winningGroup == 1);
        int payment = 0;
        for (const Payment& item : game.state().wins[1].payments) {
            if (item.from == 1 && item.to == 2) {
                payment += item.points;
            }
        }
        return payment;
    }

    void laterRonGetsHonba() {
        check(laterRonPayment(1) == laterRonPayment(0) + 300);
    }
}

int main() {
    flowerAndContinuation();
    ronContinuation(false);
    ronContinuation(true);
    nullFlowerChombo();
    retiredPaymentsAndMatchAdvance();
    retiredSeatSkipsReactionsAndTurns();
    flowerCountsAsDora();
    flowerCanBeFifthCopy();
    retiredSeatCannotBeChosenForExchange();
    laterRonGetsHonba();
}
