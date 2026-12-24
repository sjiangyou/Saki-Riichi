#include "Game.h"
#include "Match.h"
#include <algorithm>
#include <array>
#include <iostream>
#include <numeric>
#include <source_location>
#include <stdexcept>

using namespace riichi;

namespace {
    void check(bool value, std::source_location at = std::source_location::current()) {
        if (!value) {
            throw std::runtime_error("Hitomi test failed at line " +
                                     std::to_string(at.line()));
        }
    }

    std::array<int, 13> range(int first) {
        std::array<int, 13> result{};
        std::iota(result.begin(), result.end(), first);
        return result;
    }

    const std::array<int, 13> tenpai =
        {0, 1, 2, 9, 10, 11, 18, 19, 20, 3, 4, 15, 15};

    GameState dealt(const std::array<std::array<int, 13>, 4>& hands,
                    int nextType) {
        std::array<int, 34> copies{};
        std::vector<TileId> order;
        for (int index = 0; index < 13; ++index) {
            for (int player = 0; player < 4; ++player) {
                int type = hands[player][index];
                check(copies[type] < 4);
                order.push_back(static_cast<TileId>(4 * type + copies[type]++));
            }
        }
        check(copies[nextType] < 4);
        order.push_back(static_cast<TileId>(4 * nextType + copies[nextType]++));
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

    void hitomiSwap() {
        GameState state = dealt({range(0), range(13), range(0), range(13)}, 27);
        state.activeCards[1] = ezakiHitomiCard;
        state.hasWonHand[0] = true;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId offered = *game.state().players[0].hand.drawn;
        game.apply({Action::Discard, 0, offered});
        check(game.state().choice && game.state().choice->player == 1);
        check(std::find(game.state().choice->options.begin(),
                        game.state().choice->options.end(), "hitomi:0") !=
              game.state().choice->options.end());
        TileId replacement = game.state().players[1].hand.concealed[0];
        game.apply({Action::Choose, 1, {}, {}, "hitomi:0"});
        check(game.state().hitomiSwappedFrom[1][0]);
        check(game.state().reaction->tile == replacement);
        check(std::find(game.state().players[1].hand.concealed.begin(),
                        game.state().players[1].hand.concealed.end(), offered) !=
              game.state().players[1].hand.concealed.end());

        state.activeCards[2] = motouchiNarukaCard;
        Game prevented(state);
        prevented.apply({Action::Draw, 0, {}});
        TileId original = *prevented.state().players[0].hand.drawn;
        prevented.apply({Action::Discard, 0, original});
        prevented.apply({Action::Choose, 1, {}, {}, "hitomi:0"});
        check(prevented.state().phase == Phase::Prevention);
        prevented.apply({Action::Prevent, 2, {}});
        check(!prevented.state().hitomiSwappedFrom[1][0]);
        check(prevented.state().reaction->tile == original);
    }

    void paymentSubstitution() {
        GameState state = dealt({tenpai, range(21), range(21), range(9)}, 5);
        state.activeCards[0] = ezakiHitomiCard;
        state.hitomiPriorN[0] = 50000;
        state.hitomiPriorPayments[0] =
            {{1, 0, 20000}, {2, 0, 15000}, {3, 0, 15000}};
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Win, 0, *game.state().players[0].hand.drawn});
        const std::vector<Payment>& payments = game.state().wins.front().payments;
        check(payments.size() == state.hitomiPriorPayments[0].size());
        for (size_t index = 0; index < payments.size(); ++index) {
            check(payments[index].from == state.hitomiPriorPayments[0][index].from &&
                  payments[index].to == state.hitomiPriorPayments[0][index].to &&
                  payments[index].points == state.hitomiPriorPayments[0][index].points);
        }

        state = dealt({range(21), tenpai, range(21), range(9)}, 5);
        state.activeCards[1] = ezakiHitomiCard;
        state.hitomiPriorN[1] = 50000;
        state.hitomiPriorPayments[1] =
            {{0, 1, 20000}, {2, 1, 15000}, {3, 1, 15000}};
        Game ron(state);
        ron.apply({Action::Draw, 0, {}});
        TileId offered = *ron.state().players[0].hand.drawn;
        ron.apply({Action::Discard, 0, offered});
        ron.apply({Action::Win, 1, offered});
        ron.apply({Action::Pass, 2, {}});
        ron.apply({Action::Pass, 3, {}});
        check(ron.state().wins.front().payments.size() == 1);
        check(ron.state().wins.front().payments.front().points == 50000);

        GameState normalState = dealt({tenpai, range(21), range(21), range(9)}, 5);
        normalState.activeCards[0] = ezakiHitomiCard;
        normalState.hitomiPriorN[0] = 100;
        normalState.hitomiPriorPayments[0] =
            {{1, 0, 40}, {2, 0, 30}, {3, 0, 30}};
        Game normal(normalState);
        normal.apply({Action::Draw, 0, {}});
        normal.apply({Action::Win, 0, *normal.state().players[0].hand.drawn});
        check(normal.state().wins.front().payments.front().points > 40);
    }

    void mulliganDuringPlay() {
        GameState state = dealt({range(0), range(0), range(13), range(13)}, 27);
        state.hasWonHand[1] = true;
        MatchRules rules;
        rules.mode = GameMode::Saki;
        std::optional<Match> match;
        for (std::uint32_t seed = 0; seed < 500; ++seed) {
            Match candidate(Game(state), seed, rules);
            std::vector<CardId> hand = candidate.viewFor(1).yourCards;
            if (std::find(hand.begin(), hand.end(), ezakiHitomiCard) == hand.end()) {
                continue;
            }
            for (int player = 0; player < 4; ++player) {
                std::vector<CardId> cards = candidate.viewFor(player).yourCards;
                CardId chosen = cards.front();
                if (player == 1 && chosen == ezakiHitomiCard) {
                    chosen = cards[1];
                }
                candidate.chooseCard(player, chosen);
            }
            match = std::move(candidate);
            break;
        }
        check(match && match->cardPhase() == CardPhase::None);
        check(match->viewFor(1).canMulliganHitomi);
        size_t discarded = match->cardDiscardSize();
        match->mulliganHitomi(1);
        check(!match->viewFor(1).canMulliganHitomi);
        check(match->cardDiscardSize() == discarded + 1);
        std::vector<CardId> remaining = match->viewFor(1).yourCards;
        check(std::find(remaining.begin(), remaining.end(), ezakiHitomiCard) ==
              remaining.end());
    }

    void revealAndCarry() {
        GameState state = dealt({tenpai, tenpai, range(21), range(21)}, 5);
        state.activeCards[1] = ezakiHitomiCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Win, 0, *game.state().players[0].hand.drawn});
        std::optional<HitomiValue> value = game.hitomiTenpaiValue(1);
        check(value && value->total > 0 && value->payments.size() == 3);

        MatchRules rules;
        rules.mode = GameMode::Saki;
        std::optional<Match> match;
        const std::array<CardId, 6> quiet = {0, 10, 37, 41, 56, 68};
        for (std::uint32_t seed = 0; seed < 3000; ++seed) {
            Match candidate(Game(dealt({tenpai, tenpai, range(21), range(21)}, 5)),
                            seed, rules);
            std::array<CardId, 4> cards{};
            bool usable = false;
            std::vector<CardId> hitomiHand = candidate.viewFor(1).yourCards;
            if (std::find(hitomiHand.begin(), hitomiHand.end(), ezakiHitomiCard) !=
                hitomiHand.end()) {
                usable = true;
                cards[1] = ezakiHitomiCard;
                for (int player : {0, 2, 3}) {
                    std::vector<CardId> held = candidate.viewFor(player).yourCards;
                    std::vector<CardId>::const_iterator found =
                        std::find_first_of(held.begin(), held.end(),
                                           quiet.begin(), quiet.end());
                    if (found == held.end()) {
                        usable = false;
                        break;
                    }
                    cards[player] = *found;
                }
            }
            if (!usable) {
                continue;
            }
            for (int player = 0; player < 4; ++player) {
                candidate.chooseCard(player, cards[player]);
            }
            match = std::move(candidate);
            break;
        }
        check(match.has_value());
        match->apply({Action::Draw, 0, {}});
        match->apply({Action::Win, 0,
                      *match->game().state().players[0].hand.drawn});
        check(match->cardPhase() == CardPhase::HitomiReveal);
        match->decideHitomiReveal(1, true);
        check(match->cardPhase() == CardPhase::Mulligan);
        while (match->cardPhase() == CardPhase::Mulligan) {
            bool responded = false;
            for (int player = 0; player < 4; ++player) {
                if (match->viewFor(player).awaitingYourCardResponse) {
                    match->decideMulligan(player, false);
                    responded = true;
                    break;
                }
            }
            check(responded || match->cardPhase() != CardPhase::Mulligan);
        }
        check(match->game().state().hitomiPriorN[1] == value->total);
    }
}

int main() {
    try {
        hitomiSwap();
        paymentSubstitution();
        revealAndCarry();
        mulliganDuringPlay();
        std::cout << "Hitomi tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
