#include "Match.h"
#include <algorithm>
#include <array>
#include <iostream>
#include <numeric>
#include <set>
#include <source_location>
#include <stdexcept>

using namespace riichi;

void check(bool condition, std::source_location location = std::source_location::current()) {
    if (!condition) {
        throw std::runtime_error("Card lifecycle check failed at line " +
                                 std::to_string(location.line()));
    }
}

template <class Function> void rejects(Function function) {
    bool rejected = false;
    try {
        function();
    } catch (const std::exception&) {
        rejected = true;
    }
    check(rejected);
}

void selectFirstCards(Match& match) {
    check(match.cardPhase() == CardPhase::Select);
    for (int player = 0; player < 4; ++player) {
        std::vector<CardId> hand = match.viewFor(player).yourCards;
        std::vector<CardId>::const_iterator choice =
            std::find_if(hand.begin(), hand.end(), [](CardId card) {
                return card != yumenoMahoCard &&
                       card != oohoshiAwaiCard &&
                       card != shimizudaniRyuukaCard &&
                       card != iwatoKasumiCard &&
                       card != hiroseSumireCard &&
                       (!murohashiHirokoEnabled || card != murohashiHirokoCard);
            });
        check(choice != hand.end());
        match.chooseCard(player, *choice);
    }
    check(match.cardPhase() == CardPhase::None);
}

void discardOnlyStep(Match& match) {
    const GameState& state = match.game().state();
    if (state.phase == Phase::DrawReveal) {
        for (int player = 0; player < 4; ++player) {
            if (!state.drawReveal->responded[player]) {
                match.apply({Action::Pass, player, {}});
                return;
            }
        }
    } else if (state.phase == Phase::Choice) {
        if (!state.choice->options.empty() &&
            (state.choice->options.front() == "miharu:manzu" ||
             state.choice->options.front() == "hao:manzu")) {
            match.apply({Action::Choose, state.choice->player, {}, {},
                         state.choice->options.front()});
        } else if (!state.choice->options.empty() &&
                   state.choice->options.front().rfind("nanpo:", 0) == 0) {
            match.apply({Action::Choose, state.choice->player, {}, {},
                         state.choice->options.front()});
        } else {
            match.apply({Action::Pass, state.choice->player, {}});
        }
    } else if (state.phase == Phase::Draw) {
        match.apply({Action::Draw, state.currentPlayer, {}});
    } else if (state.phase == Phase::Discard) {
        match.apply({Action::Discard, state.currentPlayer,
                     state.players[state.currentPlayer].hand.concealed.front()});
    } else if (state.phase == Phase::Reaction) {
        for (int player = 0; player < 4; ++player) {
            if (player != state.reaction->discarder && !state.reaction->responses[player]) {
                match.apply({Action::Pass, player, {}});
                return;
            }
        }
    } else {
        throw std::logic_error("Unexpected phase in discard-only card test");
    }
}

void finishOneHand(Match& match) {
    int commands = 0;
    while (match.cardPhase() == CardPhase::None && !match.finished()) {
        check(++commands < 1000);
        discardOnlyStep(match);
    }
    check(match.cardPhase() == CardPhase::Mulligan);
}

GameState readyTsumo() {
    const std::array<int, 13> winner =
        {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
    std::array<int, 13> fillerA{};
    std::array<int, 13> fillerB{};
    std::iota(fillerA.begin(), fillerA.end(), 0);
    std::iota(fillerB.begin(), fillerB.end(), 13);
    std::array<std::array<int, 13>, 4> hands = {winner, fillerA, fillerB, fillerA};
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
    for (int index = 0; index < 13; ++index) {
        for (Player& player : state.players) {
            player.hand.concealed.push_back(state.wall.draw());
        }
    }
    return state;
}

int main() {
    try {
        check(cardNames.size() == 69);
        check(std::set<std::string_view>(cardNames.begin(), cardNames.end()).size() == 69);
        check(std::find(cardNames.begin(), cardNames.end(), "Tsuruta Himeko") ==
              cardNames.end());
        size_t dealtCardCount = cardNames.size() - (murohashiHirokoEnabled ? 0 : 1)
                                - (fujishiroNanamiEnabled ? 0 : 1);

        Match ordinary(23);
        check(ordinary.cardPhase() == CardPhase::None);
        check(ordinary.cardDeckSize() == 0);
        check(ordinary.viewFor(0).yourCards.empty());
        for (std::optional<CardId> card : ordinary.game().state().activeCards) {
            check(!card);
        }
        ordinary.apply({Action::Draw, 0, {}});
        check(ordinary.game().state().phase == Phase::Discard);

        MatchRules sakiRules;
        sakiRules.mode = GameMode::Saki;
        Match cards(23, sakiRules);
        Match sameSeed(23, sakiRules);
        check(cards.cardPhase() == CardPhase::Select);
        check(cards.cardDeckSize() == dealtCardCount - 24);
        for (int player = 0; player < 4; ++player) {
            MatchView view = cards.viewFor(player);
            check(view.yourCards.size() == 6);
            check(view.yourCards == sameSeed.viewFor(player).yourCards);
            if (!murohashiHirokoEnabled) {
                check(std::find(view.yourCards.begin(), view.yourCards.end(),
                                murohashiHirokoCard) == view.yourCards.end());
            }
            check(std::find(view.yourCards.begin(), view.yourCards.end(),
                            fujishiroNanamiCard) == view.yourCards.end());
            check(view.awaitingYourCardResponse);
            for (size_t count : view.cardCounts) {
                check(count == 6);
            }
            for (std::optional<CardId> played : view.playedCards) {
                check(!played);
            }
        }
        rejects([&] { cards.apply({Action::Draw, 0, {}}); });
        CardId first = cards.viewFor(0).yourCards.front();
        rejects([&] { cards.chooseCard(0, cards.viewFor(1).yourCards.front()); });
        cards.chooseCard(0, first);
        check(cards.viewFor(0).yourSelection == first);
        check(!cards.viewFor(1).yourSelection);
        check(!cards.viewFor(1).playedCards[0]);
        rejects([&] { cards.chooseCard(0, first); });
        for (int player = 1; player < 4; ++player) {
            const std::vector<CardId>& hand = cards.viewFor(player).yourCards;
            std::vector<CardId>::const_iterator choice = std::find_if(
                hand.begin(), hand.end(), [](CardId card) {
                    return card != oohoshiAwaiCard &&
                           card != shimizudaniRyuukaCard &&
                           card != iwatoKasumiCard &&
                           card != hiroseSumireCard;
                });
            check(choice != hand.end());
            cards.chooseCard(player, *choice);
        }
        check(cards.cardPhase() == CardPhase::None);
        for (int player = 0; player < 4; ++player) {
            check(cards.viewFor(0).playedCards[player] ==
                  cards.viewFor(player).yourSelection);
            check(cards.game().state().activeCards[player] ==
                  cards.viewFor(player).yourSelection);
        }
        finishOneHand(cards);
        rejects([&] { cards.apply({Action::Draw, 0, {}}); });
        check(cards.viewFor(0).awaitingYourCardResponse);
        cards.decideMulligan(0, false);
        cards.decideMulligan(1, true);
        cards.decideMulligan(2, false);
        cards.decideMulligan(3, false);
        check(cards.cardPhase() == CardPhase::Select);
        check(cards.cardDeckSize() == dealtCardCount - 25);
        check(cards.cardDiscardSize() == 1);
        MatchView keptView = cards.viewFor(0);
        MatchView mulliganView = cards.viewFor(1);
        check(std::find(keptView.yourCards.begin(), keptView.yourCards.end(), first) !=
              keptView.yourCards.end());
        check(std::find(mulliganView.yourCards.begin(), mulliganView.yourCards.end(),
                        *cards.lastCompletedHand()->activeCards[1]) ==
              mulliganView.yourCards.end());
        check(!cards.viewFor(0).playedCards[0]);

        GameState ready = readyTsumo();
        ready.mode = GameMode::Saki;
        Match won(Game(ready), 41, sakiRules);
        selectFirstCards(won);
        CardId winnerCard = *won.game().state().activeCards[0];
        won.apply({Action::Draw, 0, {}});
        won.apply({Action::Win, 0, won.game().state().players[0].hand.drawn});
        check(won.cardPhase() == CardPhase::Mulligan);
        check(!won.viewFor(0).awaitingYourCardResponse);
        rejects([&] { won.decideMulligan(0, false); });
        for (int player = 1; player < 4; ++player) {
            won.decideMulligan(player, false);
        }
        check(won.cardPhase() == CardPhase::Select);
        check(won.cardDiscardSize() == 1);
        MatchView replacedWinner = won.viewFor(0);
        check(std::find(replacedWinner.yourCards.begin(), replacedWinner.yourCards.end(),
                        winnerCard) == replacedWinner.yourCards.end());

        GameState finalHand = readyTsumo();
        finalHand.mode = GameMode::Saki;
        finalHand.dealer = 3;
        finalHand.roundWind = 30;
        Match finalMatch(Game(finalHand), 41, sakiRules);
        selectFirstCards(finalMatch);
        finalMatch.apply({Action::Draw, 0, {}});
        finalMatch.apply({Action::Win, 0, finalMatch.game().state().players[0].hand.drawn});
        check(!finalMatch.finished());
        check(finalMatch.cardPhase() == CardPhase::Mulligan);
        for (int player = 1; player < 4; ++player) {
            finalMatch.decideMulligan(player, false);
        }
        check(finalMatch.finished());
        check(finalMatch.cardDiscardSize() == 1);
        check(finalMatch.viewFor(0).yourCards.size() == 6);

        MatchRules longRules = sakiRules;
        longRules.bankruptcy = false;
        longRules.agariyame = false;
        longRules.extensionTarget = 1000000000;
        Match recycled(99, longRules);
        for (int hand = 0; hand < 12; ++hand) {
            selectFirstCards(recycled);
            finishOneHand(recycled);
            for (int player = 0; player < 4; ++player) {
                recycled.decideMulligan(player, true);
            }
        }
        check(recycled.cardPhase() == CardPhase::Select);
        check(recycled.cardDeckSize() + recycled.cardDiscardSize() + 24 ==
              dealtCardCount);
        for (int player = 0; player < 4; ++player) {
            check(recycled.viewFor(player).yourCards.size() == 6);
        }

        std::cout << "Card lifecycle tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
