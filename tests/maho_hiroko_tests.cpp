#include "Match.h"
#include <algorithm>
#include <iostream>
#include <numeric>
#include <source_location>
#include <stdexcept>

using namespace riichi;

namespace {
    void check(bool condition, std::source_location location =
                   std::source_location::current()) {
        if (!condition) {
            throw std::runtime_error("Maho/Hiroko check failed at line " +
                                     std::to_string(location.line()));
        }
    }

    void choose(Game& game, const std::string& option) {
        check(game.state().phase == Phase::Choice);
        check(std::find(game.state().choice->options.begin(),
                        game.state().choice->options.end(), option) !=
              game.state().choice->options.end());
        game.apply({Action::Choose, game.state().choice->player, {}, {}, option});
    }

    void disabledHiroko() {
        Game initial(900, GameMode::Saki);
        GameState state = initial.state();
        state.activeCards[0] = murohashiHirokoCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        check(game.state().currentPlayer == 0);
        check(!game.state().hirokoHaipaiPassed);

        state.currentPlayer = 1;
        state.hirokoHaipaiPassed = true;
        for (int index = 0; index < 11; ++index) {
            TileId tile = state.wall.takeLive(1);
            state.players[1].pond.push_back({tile, false, true});
            state.players[1].discardHistory.push_back({tile, false, true});
            state.players[1].discardedTypes.push_back(tileType(tile));
        }
        Game secondRow(state);
        secondRow.apply({Action::Draw, 1, {}});
        secondRow.apply({Action::Discard, 1,
                         secondRow.state().players[1].hand.drawn});
        check(!secondRow.state().hirokoCardsPassed);
        check(secondRow.state().activeCards == state.activeCards);
    }

    void haipaiPass() {
        Game original(900, GameMode::Saki);
        GameState state = original.state();
        state.activeCards[0] = murohashiHirokoCard;
        Game game(state);
        std::array<std::vector<TileId>, 4> oldHands;
        for (int player = 0; player < 4; ++player) {
            oldHands[player] = game.state().players[player].hand.concealed;
        }
        game.apply({Action::Draw, 0, {}});
        oldHands[0].push_back(*game.state().players[1].hand.drawn);
        check(game.state().currentPlayer == 1);
        check(game.state().phase == Phase::Discard);
        check(game.state().players[1].hand.concealed == oldHands[0]);
        check(game.state().players[1].hand.drawn == oldHands[0].back());
        for (int player = 1; player < 4; ++player) {
            check(game.state().players[(player + 1) % 4].hand.concealed == oldHands[player]);
        }
    }

    void cardPassAndDeadHand() {
        Game original(901, GameMode::Saki);
        GameState state = original.state();
        state.currentPlayer = 1;
        state.hirokoHaipaiPassed = true;
        state.activeCards[0] = murohashiHirokoCard;
        state.activeCards[1] = iwatoKasumiCard;
        state.kasumiSuit[1] = 2;
        state.activeCards[2] = ikedaKanaCard;
        state.players[2].riichi = true;
        state.ikedaInazumaUsed[2] = true;
        state.ikedaInazumaActive[2] = true;
        state.activeCards[3] = tsurutaHimekoCard;
        state.himekoMinimumHan[3] = 5;
        for (int index = 0; index < 11; ++index) {
            TileId tile = state.wall.takeLive(1);
            state.players[1].pond.push_back({tile, false, true});
            state.players[1].discardHistory.push_back({tile, false, true});
            state.players[1].discardedTypes.push_back(tileType(tile));
        }
        Game game(state);
        game.apply({Action::Draw, 1, {}});
        TileId discard = *game.state().players[1].hand.drawn;
        game.apply({Action::Discard, 1, discard});
        choose(game, "hiroko:cards");
        check(game.state().hirokoCardsPassed);
        check(game.state().activeCards[0] == iwatoKasumiCard);
        check(game.state().kasumiSuit[0] == 2);
        check(game.state().activeCards[1] == ikedaKanaCard);
        check(game.state().activeCards[2] == tsurutaHimekoCard);
        check(game.state().himekoMinimumHan[2] == 5);
        check(game.state().activeCards[3] == murohashiHirokoCard);
        check(!game.state().meldLegal[2]);
        check(game.legalReactions(2).size() == 1);
    }

    void bundleAndDuelPass() {
        Game original(902, GameMode::Saki);
        GameState state = original.state();
        state.currentPlayer = 1;
        state.hirokoHaipaiPassed = true;
        state.activeCards[0] = yumenoMahoCard;
        state.borrowedCards[0] = meganDavinCard;
        state.duelDecided[0] = true;
        state.duel = DuelState{0, 2};
        state.activeCards[1] = murohashiHirokoCard;
        state.activeCards[2] = shirouzuMairuCard;
        state.mairuExtraTurns[2] = 2;
        for (int index = 0; index < 11; ++index) {
            TileId tile = state.wall.takeLive(1);
            state.players[1].pond.push_back({tile, false, true});
            state.players[1].discardHistory.push_back({tile, false, true});
            state.players[1].discardedTypes.push_back(tileType(tile));
        }
        Game game(state);
        game.apply({Action::Draw, 1, {}});
        game.apply({Action::Discard, 1, game.state().players[1].hand.drawn});
        choose(game, "hiroko:cards");
        check(game.state().activeCards[3] == yumenoMahoCard);
        check(game.state().borrowedCards[3] == meganDavinCard);
        check(game.state().duel.has_value());
        check(game.state().duel->initiator == 3);
        check(game.state().duel->rival == 2);
        check(game.state().activeCards[1] == shirouzuMairuCard);
        check(game.state().mairuExtraTurns[1] == 2);

        state.duel->rival = 3;
        Game selfDuel(state);
        selfDuel.apply({Action::Draw, 1, {}});
        selfDuel.apply({Action::Discard, 1,
                        selfDuel.state().players[1].hand.drawn});
        choose(selfDuel, "hiroko:cards");
        check(!selfDuel.state().duel);
    }

    std::uint32_t seedWithMaho() {
        MatchRules rules;
        rules.mode = GameMode::Saki;
        for (std::uint32_t seed = 0; seed < 10000; ++seed) {
            Match candidate(seed, rules);
            std::vector<CardId> hand = candidate.viewFor(0).yourCards;
            if (std::find(hand.begin(), hand.end(), yumenoMahoCard) != hand.end()) {
                return seed;
            }
        }
        throw std::runtime_error("No test seed dealt Maho to player 0");
    }

    CardId ordinaryTestCard(const std::vector<CardId>& cards) {
        std::vector<CardId>::const_iterator choice = std::find_if(
            cards.begin(), cards.end(), [](CardId card) {
                return card != yumenoMahoCard && card != iwatoKasumiCard &&
                       card != oohoshiAwaiCard && card != shimizudaniRyuukaCard &&
                       card != hiroseSumireCard && card != yoshitomeMiharuCard &&
                       card != nanpoKazueCard;
            });
        check(choice != cards.end());
        return *choice;
    }

    void mahoBorrow() {
        MatchRules rules;
        rules.mode = GameMode::Saki;
        Match match(seedWithMaho(), rules);
        match.chooseCard(0, yumenoMahoCard);
        for (int player = 1; player < 4; ++player) {
            match.chooseCard(player, ordinaryTestCard(match.viewFor(player).yourCards));
        }
        std::array<std::vector<CardId>, 4> originalHands;
        for (int player = 0; player < 4; ++player) {
            originalHands[player] = match.viewFor(player).yourCards;
        }
        match.apply({Action::Draw, 0, {}});
        check(match.cardPhase() == CardPhase::Borrow);
        MatchView maho = match.viewFor(0);
        check(maho.borrowedCandidates.size() == 3);
        for (int player = 1; player < 4; ++player) {
            check(match.viewFor(player).borrowedCandidates.empty());
            check(match.viewFor(player).cardCounts[player] == 5);
            check(std::find(maho.borrowedCandidates.begin(), maho.borrowedCandidates.end(),
                            *match.viewFor(player).yourSelection) ==
                  maho.borrowedCandidates.end());
        }
        CardId chosen = ordinaryTestCard(maho.borrowedCandidates);
        int originalOwner = -1;
        for (int player = 1; player < 4; ++player) {
            if (std::find(originalHands[player].begin(), originalHands[player].end(),
                          chosen) != originalHands[player].end()) {
                originalOwner = player;
            }
        }
        check(originalOwner >= 0);
        match.chooseBorrowedCard(0, chosen);
        check(match.cardPhase() == CardPhase::None);
        check(match.game().state().borrowedCards[0] == chosen);
        check(effectiveCard(match.game().state(), 0) == chosen);
        check(match.viewFor(1).effectivePlayedCards[0] == chosen);
        check(match.viewFor(0).yourCards.size() == 6);
        int holdersWithFive = 0;
        for (int player = 1; player < 4; ++player) {
            holdersWithFive += match.viewFor(player).yourCards.size() == 5;
        }
        check(holdersWithFive == 1);
        int steps = 0;
        while (match.cardPhase() == CardPhase::None) {
            check(++steps < 1000);
            const GameState& state = match.game().state();
            if (state.phase == Phase::Choice) {
                if (!state.choice->options.empty() &&
                    state.choice->options.front() == "hao:manzu") {
                    match.apply({Action::Choose, state.choice->player, {}, {},
                                 "hao:manzu"});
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
                    if (player != state.reaction->discarder &&
                        !state.reaction->responses[player]) {
                        match.apply({Action::Pass, player, {}});
                        break;
                    }
                }
            } else if (state.phase == Phase::DrawReveal) {
                for (int player = 0; player < 4; ++player) {
                    if (!state.drawReveal->responded[player]) {
                        match.apply({Action::Pass, player, {}});
                        break;
                    }
                }
            } else {
                throw std::logic_error("Unexpected phase during Maho test");
            }
        }
        check(match.cardPhase() == CardPhase::Mulligan);
        check(match.viewFor(0).yourMulliganCard == chosen);
        match.decideMulligan(0, false);
        check(match.viewFor(0).yourMulliganCard == yumenoMahoCard);
        match.decideMulligan(0, true);
        for (int player = 1; player < 4; ++player) {
            match.decideMulligan(player, false);
        }
        check(match.cardPhase() == CardPhase::Select);
        std::vector<CardId> restored = match.viewFor(originalOwner).yourCards;
        check(std::find(restored.begin(), restored.end(), chosen) != restored.end());
        std::vector<CardId> replaced = match.viewFor(0).yourCards;
        check(std::find(replaced.begin(), replaced.end(), yumenoMahoCard) ==
              replaced.end());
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

    void winningMahoBundle() {
        MatchRules rules;
        rules.mode = GameMode::Saki;
        Match match(Game(readyTsumo()), seedWithMaho(), rules);
        match.chooseCard(0, yumenoMahoCard);
        for (int player = 1; player < 4; ++player) {
            match.chooseCard(player, ordinaryTestCard(match.viewFor(player).yourCards));
        }
        match.apply({Action::Draw, 0, {}});
        check(match.cardPhase() == CardPhase::Borrow);
        std::vector<CardId> candidates = match.viewFor(0).borrowedCandidates;
        std::vector<CardId>::const_iterator available = std::find_if(
            candidates.begin(), candidates.end(), [](CardId card) {
                return card != haoHuiyuCard && card != shimizudaniRyuukaCard &&
                       card != iwatoKasumiCard && card != oohoshiAwaiCard;
            });
        check(available != candidates.end());
        CardId borrowed = *available;
        match.chooseBorrowedCard(0, borrowed);
        check(match.game().state().phase == Phase::Discard);
        match.apply({Action::Win, 0, match.game().state().players[0].hand.drawn});
        check(match.cardPhase() == CardPhase::Mulligan);
        check(!match.viewFor(0).awaitingYourCardResponse);
        for (int player = 1; player < 4; ++player) {
            match.decideMulligan(player, false);
        }
        check(match.cardPhase() == CardPhase::Select);
        check(match.cardDiscardSize() == 2);
        for (int player = 0; player < 4; ++player) {
            std::vector<CardId> hand = match.viewFor(player).yourCards;
            check(std::find(hand.begin(), hand.end(), borrowed) == hand.end());
            check(std::find(hand.begin(), hand.end(), yumenoMahoCard) == hand.end());
        }
    }
}

int main() {
    try {
        if (murohashiHirokoEnabled) {
            haipaiPass();
            cardPassAndDeadHand();
            bundleAndDuelPass();
        } else {
            disabledHiroko();
        }
        mahoBorrow();
        winningMahoBundle();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
