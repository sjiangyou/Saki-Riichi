#include "Match.h"
#include "View.h"
#include "TileSwap.h"
#include <algorithm>
#include <array>
#include <iostream>
#include <numeric>
#include <stdexcept>

using namespace riichi;

namespace {
    void check(bool ok, int line) {
        if (!ok) {
            throw std::runtime_error("Dora card test failed at line " +
                                     std::to_string(line));
        }
    }
#define check(value) check((value), __LINE__)

    GameState readyHand() {
        const std::array<int, 13> winner =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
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
        order.push_back(static_cast<TileId>(4 * 31 + copies[31]++));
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

    void indicatorForOneMan(GameState& state) {
        const std::vector<TileId>& live = state.wall.live();
        std::vector<TileId>::const_iterator found =
            std::find_if(live.begin(), live.end(), [](TileId tile) {
                return tileType(tile) == 8;
            });
        check(found != live.end());
        swapTiles(state, {TileZone::Indicator, 0},
                  {TileZone::LiveWall, static_cast<size_t>(found - live.begin())});
    }

    ScoreResult tsumo(GameState state) {
        state.openingInterrupted = true;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Win, 0, *game.state().players[0].hand.drawn});
        return game.state().wins[0].score;
    }

    void testKuro() {
        GameState state = readyHand();
        indicatorForOneMan(state);
        ScoreResult ordinary = tsumo(state);
        check(ordinary.doraHan > 0);
        state.activeCards[0] = matsumiKuroCard;
        ScoreResult doubled = tsumo(state);
        check(doubled.doraHan == 2 * ordinary.doraHan);
        state.kuroDoraLost[0] = true;
        check(tsumo(state).doraHan == 0);

        state.kuroDoraLost[0] = false;
        Game discarded(state);
        discarded.apply({Action::Draw, 0, {}});
        std::vector<TileId>::const_iterator oneMan =
            std::find_if(discarded.state().players[0].hand.concealed.begin(),
                         discarded.state().players[0].hand.concealed.end(),
                         [](TileId tile) { return tileType(tile) == 0; });
        check(oneMan != discarded.state().players[0].hand.concealed.end());
        discarded.apply({Action::Discard, 0, *oneMan});
        check(discarded.state().kuroDoraLost[0]);
    }

    void testShizuno() {
        check(takakamoShizunoCard == 43);
        check(takakamoShizunoCard != takeiHisaCard);
        check(cardName(takakamoShizunoCard) == "Takakamo Shizuno");
        GameState state = readyHand();
        state.players[0].riichi = true;
        state.activeCards[0] = takakamoShizunoCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Win, 0, *game.state().players[0].hand.drawn});
        check(viewFor(game.state(), 1).uraIndicators.size() == 3);

        state.activeCards[0].reset();
        state.activeCards[1] = takakamoShizunoCard;
        Game blocked(state);
        blocked.apply({Action::Draw, 0, {}});
        blocked.apply({Action::Win, 0, *blocked.state().players[0].hand.drawn});
        check(blocked.state().wins[0].score.uraHan == 0);
        check(viewFor(blocked.state(), 1).uraIndicators.empty());

        state.activeCards[1].reset();
        state.activeCards[0] = takakamoShizunoCard;
        state.activeIndicators = 5;
        state.kansByPlayer[0] = 4;
        Game seven(state);
        seven.apply({Action::Draw, 0, {}});
        seven.apply({Action::Win, 0, *seven.state().players[0].hand.drawn});
        check(viewFor(seven.state(), 2).uraIndicators.size() == 7);
    }

    void testKuroMatchPersistence() {
        GameState state = readyHand();
        state.kuroDoraLost[0] = true;
        MatchRules rules;
        rules.mode = GameMode::Saki;
        Match match(Game(state), 17, rules);
        for (int player = 0; player < 4; ++player) {
            std::vector<CardId> cards = match.viewFor(player).yourCards;
            CardId chosen = cards.front();
            if (player == 0) {
                for (CardId card : cards) {
                    if (card != iwatoKasumiCard && card != shirouzuMairuCard &&
                        card != meganDavinCard) {
                        chosen = card;
                        break;
                    }
                }
            }
            match.chooseCard(player, chosen);
        }
        match.apply({Action::Draw, 0, {}});
        while (match.game().state().phase == Phase::Choice) {
            match.apply({Action::Pass, match.game().state().choice->player, {}});
        }
        match.apply({Action::Win, 0, *match.game().state().players[0].hand.drawn});
        for (int player = 1; player < 4; ++player) {
            match.decideMulligan(player, false);
        }
        check(match.cardPhase() == CardPhase::Select);
        check(match.game().state().kuroDoraLost[0]);
    }
}

int main() {
    try {
        testKuro();
        testShizuno();
        testKuroMatchPersistence();
        std::cout << "Dora card tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
