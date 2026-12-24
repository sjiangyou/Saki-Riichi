#include "Match.h"
#include "TileSwap.h"
#include "View.h"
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
            throw std::runtime_error("Kei/Arata test failed at line " +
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

    size_t liveIndex(const GameState& state, int type) {
        const std::vector<TileId>& live = state.wall.live();
        std::vector<TileId>::const_iterator found =
            std::find_if(live.begin(), live.end(), [&](TileId tile) {
                return tileType(tile) == type;
            });
        check(found != live.end());
        return static_cast<size_t>(found - live.begin());
    }

    constexpr std::array<int, 13> whitePair =
        {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};

    void keiWinPayments() {
        GameState state = dealt(whitePair, 31);
        state.activeCards[0] = arakawaKeiCard;
        check(tileType(state.wall.indicator(0)) != 31);
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Win, 0, game.state().players[0].hand.drawn});
        const std::vector<Payment>& payments = game.state().wins[0].payments;
        for (int payer = 1; payer < 4; ++payer) {
            check(std::count_if(payments.begin(), payments.end(),
                                [&](const Payment& payment) {
                                    return payment.from == payer &&
                                           payment.to == 0 && payment.points == 200;
                                }) == 1);
        }

        GameState indicator = state;
        const std::vector<TileId>& live = indicator.wall.live();
        std::vector<TileId>::const_iterator white =
            std::find_if(live.begin() + 1, live.end(), [](TileId tile) {
                return tileType(tile) == 31;
            });
        check(white != live.end());
        swapTiles(indicator, {TileZone::Indicator, 0},
                  {TileZone::LiveWall,
                   static_cast<size_t>(white - live.begin())});
        Game oneVisible(indicator);
        oneVisible.apply({Action::Draw, 0, {}});
        oneVisible.apply({Action::Win, 0,
                          oneVisible.state().players[0].hand.drawn});
        const std::vector<Payment>& reduced = oneVisible.state().wins[0].payments;
        for (int payer = 1; payer < 4; ++payer) {
            check(std::count_if(reduced.begin(), reduced.end(),
                                [&](const Payment& payment) {
                                    return payment.from == payer &&
                                           payment.to == 0 && payment.points == 100;
                                }) == 1);
        }

        GameState revealed = state;
        revealTileTo(revealed, revealed.wall.live()[1], 0);
        Game knownWall(revealed);
        knownWall.apply({Action::Draw, 0, {}});
        knownWall.apply({Action::Win, 0,
                         knownWall.state().players[0].hand.drawn});
        const std::vector<Payment>& visibleWall = knownWall.state().wins[0].payments;
        check(std::count_if(visibleWall.begin(), visibleWall.end(),
                            [](const Payment& payment) {
                                return payment.from == 1 && payment.to == 0 &&
                                       payment.points == 100;
                            }) == 1);
    }

    void keiHeldWaitPayments() {
        GameState state = dealt(whitePair, 31);
        state.activeCards[1] = arakawaKeiCard;
        for (size_t index = 0; index < 2; ++index) {
            const std::vector<TileId>& live = state.wall.live();
            std::vector<TileId>::const_iterator copy =
                std::find_if(live.begin() + 1, live.end(), [](TileId tile) {
                    return tileType(tile) == 31;
                });
            check(copy != live.end());
            swapTiles(state, {TileZone::ConcealedHand, index, 1},
                      {TileZone::LiveWall,
                       static_cast<size_t>(copy - live.begin())});
        }
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Win, 0, game.state().players[0].hand.drawn});
        const std::vector<Payment>& payments = game.state().wins[0].payments;
        check(std::any_of(payments.begin(), payments.end(), [](const Payment& payment) {
            return payment.from == 0 && payment.to == 1 && payment.points == 2000;
        }));
    }

    int arataBonus(const std::array<int, 13>& hand, int draw) {
        GameState state = dealt(hand, draw);
        state.activeCards[0] = sagimoriArataCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Win, 0, game.state().players[0].hand.drawn});
        return game.state().wins[0].score.abilityHan;
    }

    void arataScoring() {
        check(arataBonus({0, 1, 2, 9, 10, 11, 12, 13, 14,
                          18, 19, 20, 27}, 27) == 1);
        check(arataBonus({0, 1, 2, 9, 10, 11, 12, 13, 14,
                          15, 16, 17, 27}, 27) == 2);
        check(arataBonus({0, 1, 2, 9, 10, 11, 12, 13, 14,
                          15, 16, 17, 13}, 13) == 3);
        check(arataBonus({9, 10, 11, 18, 19, 20, 27, 27,
                          1, 2, 3, 4, 5}, 0) == 1);
    }

    GameState arataSwapState() {
        GameState state = dealt(whitePair, 31);
        state.roundWind = 28;
        state.activeCards[0] = sagimoriArataCard;
        TileId pond = state.wall.takeLive(liveIndex(state, 9));
        state.players[2].pond.push_back({pond, false, true});
        state.players[2].discardHistory.push_back({pond, false, true});
        state.players[2].discardedTypes.push_back(9);
        return state;
    }

    void arataSwap() {
        GameState state = arataSwapState();
        Game game(state);
        check(game.state().phase == Phase::Choice);
        std::vector<std::string> options = game.state().choice->options;
        check(std::find(options.begin(), options.end(), "arata:0:2:0") != options.end());
        TileId oldHand = game.state().players[0].hand.concealed[0];
        TileId oldPond = game.state().players[2].pond[0].tile;
        game.apply({Action::Choose, 0, {}, {}, "arata:0:2:0"});
        check(game.state().players[0].hand.concealed[0] == oldPond);
        check(game.state().players[2].pond[0].tile == oldHand);
        check(game.state().arataLastSwapDiscardCount[0] == 0);
        game.apply({Action::Draw, 0, {}});
        check(game.state().phase == Phase::Discard);

        state.activeCards[1] = motouchiNarukaCard;
        Game prevented(state);
        prevented.apply({Action::Choose, 0, {}, {}, "arata:0:2:0"});
        check(prevented.state().phase == Phase::Prevention);
        prevented.apply({Action::Prevent, 1, {}});
        check(prevented.state().players[0].hand.concealed[0] == oldHand);
        check(prevented.state().arataLastSwapDiscardCount[0] == -1);

        state.hasWonHand[0] = true;
        Game ineligible(state);
        check(ineligible.state().phase == Phase::Draw);
    }

    void arataWinPersistsAcrossHands() {
        MatchRules rules;
        rules.mode = GameMode::Saki;
        bool tested = false;
        for (std::uint32_t seed = 0; seed < 200 && !tested; ++seed) {
            GameState state = dealt(whitePair, 31);
            Match match(Game(state), seed, rules);
            MatchView first = match.viewFor(0);
            if (std::find(first.yourCards.begin(), first.yourCards.end(),
                          sagimoriArataCard) == first.yourCards.end()) {
                continue;
            }
            match.chooseCard(0, sagimoriArataCard);
            for (int player = 1; player < 4; ++player) {
                MatchView view = match.viewFor(player);
                std::vector<CardId>::const_iterator card =
                    std::find_if(view.yourCards.begin(), view.yourCards.end(),
                                 [](CardId candidate) {
                                     return candidate != yumenoMahoCard;
                                 });
                check(card != view.yourCards.end());
                match.chooseCard(player, *card);
            }
            match.apply({Action::Draw, 0, {}});
            match.apply({Action::Win, 0,
                         match.game().state().players[0].hand.drawn});
            for (int player = 0; player < 4 && match.cardPhase() == CardPhase::Mulligan;
                 ++player) {
                if (match.viewFor(player).awaitingYourCardResponse) {
                    match.decideMulligan(player, false);
                }
            }
            check(match.cardPhase() == CardPhase::Select);
            check(match.game().state().hasWonHand[0]);
            tested = true;
        }
        check(tested);
    }

    void ordinaryModeRejectsNewState() {
        Game ordinary(170, GameMode::Ordinary);
        GameState state = ordinary.state();
        state.hasWonHand[0] = true;
        bool rejected = false;
        try {
            Game invalid(state);
        } catch (const std::exception&) {
            rejected = true;
        }
        check(rejected);
    }
}

int main() {
    try {
        keiWinPayments();
        keiHeldWaitPayments();
        arataScoring();
        arataSwap();
        arataWinPersistsAcrossHands();
        ordinaryModeRejectsNewState();
        std::cout << "Kei and Arata tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
