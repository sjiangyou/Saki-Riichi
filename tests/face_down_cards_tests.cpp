#include "Game.h"
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace riichi;

namespace {
    void check(bool condition, const std::string& message) {
        if (!condition) {
            throw std::runtime_error(message);
        }
    }

    template <class Function> void rejects(Function action) {
        bool rejected = false;
        try {
            action();
        } catch (const std::exception&) {
            rejected = true;
        }
        check(rejected, "Expected command to be rejected");
    }

    void passReactions(Game& game) {
        for (int player = 0; player < 4 && game.state().phase == Phase::Reaction; ++player) {
            if (player != game.state().reaction->discarder &&
                !game.state().reaction->responses[player]) {
                game.apply({Action::Pass, player, {}});
            }
        }
    }

    void advanceToNextTurn(Game& game) {
        passReactions(game);
        check(game.state().phase == Phase::Draw, "Expected next turn");
        int player = game.state().currentPlayer;
        game.apply({Action::Draw, player, {}});
        game.apply({Action::Discard, player, game.state().players[player].hand.drawn});
        passReactions(game);
    }

    Game withCards(CardId first, std::optional<CardId> second = std::nullopt) {
        Game base(42, GameMode::Saki);
        GameState state = base.state();
        state.activeCards[0] = first;
        state.activeCards[1] = second;
        return base.withState(std::move(state));
    }

    void testTomokiCostAndVisibility() {
        Game game = withCards(sawamuraTomokiCard);
        game.apply({Action::Draw, 0, {}});
        TileId first = *game.state().players[0].hand.drawn;
        std::vector<TileId> legal = game.legalFaceDownDiscards(0);
        check(std::find(legal.begin(), legal.end(), first) != legal.end(),
              "Tomoki may discard face down");
        game.apply({Action::DiscardFaceDown, 0, first});
        check(!game.state().players[0].pond.back().faceUp,
              "Tomoki's discard is face down");
        check(game.state().players[0].score == 25000 && game.state().cardBetPot == 0,
              "First face-down discard is free");
        passReactions(game);
        for (int turn = 0; turn < 3; ++turn) {
            advanceToNextTurn(game);
        }
        game.apply({Action::Draw, 0, {}});
        TileId second = *game.state().players[0].hand.drawn;
        game.apply({Action::DiscardFaceDown, 0, second});
        check(game.state().players[0].score == 24900 && game.state().cardBetPot == 100,
              "Second face-down discard pays 100 into card pot");
        Game::validateIntegrity(game.state());
    }

    void testNodokaLockAndSuppression() {
        Game game = withCards(sawamuraTomokiCard, haramuraNodokaCard);
        game.apply({Action::Draw, 0, {}});
        check(game.legalFaceDownDiscards(0).empty(),
              "Nodoka prevents another player's face-down discard");
        rejects([&] {
            game.apply({Action::DiscardFaceDown, 0,
                        game.state().players[0].hand.drawn});
        });
        GameState suppressed = game.state();
        suppressed.activeCards[2] = meganDavinCard;
        suppressed.duelDecided[2] = true;
        suppressed.duel = DuelState{2, 1};
        Game unsuppressedByDuel = game.withState(std::move(suppressed));
        check(!unsuppressedByDuel.legalFaceDownDiscards(0).empty(),
              "Megan's duel suppresses Nodoka's prohibition");
    }

    void testNodokaOnceAndPrevention() {
        Game game = withCards(haramuraNodokaCard, motouchiNarukaCard);
        game.apply({Action::Draw, 0, {}});
        TileId first = *game.state().players[0].hand.drawn;
        game.apply({Action::DiscardFaceDown, 0, first});
        check(game.state().phase == Phase::Prevention &&
                  game.state().cardBetPot == 0,
              "Proposed face-down discard has no cost");
        game.apply({Action::Prevent, 1, {}});
        check(game.state().players[0].pond.back().faceUp &&
                  game.state().cardBetPot == 1000,
              "Naruka prevents without using Nodoka's allowance");
        passReactions(game);
        for (int turn = 0; turn < 3; ++turn) {
            advanceToNextTurn(game);
        }
        game.apply({Action::Draw, 0, {}});
        check(!game.legalFaceDownDiscards(0).empty(),
              "Nodoka retains her allowance after prevention");
        game.apply({Action::DiscardFaceDown, 0,
                    game.state().players[0].hand.drawn});
        game.apply({Action::Pass, 1, {}});
        passReactions(game);
        check(!game.state().players[0].pond.back().faceUp,
              "Nodoka's face-down discard commits");
        for (int turn = 0; turn < 3; ++turn) {
            advanceToNextTurn(game);
        }
        game.apply({Action::Draw, 0, {}});
        check(game.legalFaceDownDiscards(0).empty(),
              "Nodoka's once-per-hand allowance is spent");
    }

    void testTomokiCostAfterPrevention() {
        Game game = withCards(sawamuraTomokiCard);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::DiscardFaceDown, 0,
                    game.state().players[0].hand.drawn});
        passReactions(game);
        for (int turn = 0; turn < 3; ++turn) {
            advanceToNextTurn(game);
        }
        GameState state = game.state();
        state.activeCards[1] = motouchiNarukaCard;
        game = game.withState(std::move(state));
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::DiscardFaceDown, 0,
                    game.state().players[0].hand.drawn});
        check(game.state().phase == Phase::Prevention &&
                  game.state().players[0].score == 25000 &&
                  game.state().cardBetPot == 0,
              "Tomoki pays only after a face-down discard commits");
        game.apply({Action::Prevent, 1, {}});
        check(game.state().players[0].score == 25000 &&
                  game.state().cardBetPot == 1000 &&
                  game.state().players[0].pond.back().faceUp,
              "Prevention charges Naruka but not Tomoki");
    }
}

int main() {
    try {
        testTomokiCostAndVisibility();
        testNodokaLockAndSuppression();
        testNodokaOnceAndPrevention();
        testTomokiCostAfterPrevention();
        std::cout << "Face-down card tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
