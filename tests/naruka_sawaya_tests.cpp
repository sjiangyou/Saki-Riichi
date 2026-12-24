#include "Game.h"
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
    void check(bool value, std::source_location location = std::source_location::current()) {
        if (!value) {
            throw std::runtime_error("Naruka/Sawaya test failed at line " +
                                     std::to_string(location.line()));
        }
    }

    GameState dealt(const std::array<int, 13>& firstHand, int firstDraw,
                    int nextDraw) {
        std::array<int, 13> other{};
        std::iota(other.begin(), other.end(), 0);
        std::array<std::array<int, 13>, 4> hands =
            {firstHand, other, other, other};
        std::array<int, 34> copies{};
        std::vector<TileId> order;
        for (int index = 0; index < 13; ++index) {
            for (int player = 0; player < 4; ++player) {
                int type = hands[player][index];
                check(copies[type] < 4);
                order.push_back(static_cast<TileId>(4 * type + copies[type]++));
            }
        }
        for (int type : {firstDraw, nextDraw}) {
            check(copies[type] < 4);
            order.push_back(static_cast<TileId>(4 * type + copies[type]++));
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

    void passReactions(Game& game) {
        for (int player = 0; player < 4 && game.state().phase == Phase::Reaction; ++player) {
            if (player != game.state().reaction->discarder &&
                !game.state().reaction->responses[player]) {
                game.apply({Action::Pass, player, {}});
            }
        }
    }

    int paidBy(const WinOutcome& outcome, int payer) {
        int points = 0;
        for (const Payment& payment : outcome.payments) {
            if (payment.from == payer) {
                points += payment.points;
            }
        }
        return points;
    }

    constexpr std::array<int, 13> waitOnWhite =
        {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};

    GameState doraDiscardState() {
        GameState state = dealt(waitOnWhite, 4, 5);
        state.activeCards[0] = shishiharaSawayaCard;
        const std::vector<TileId>& live = state.wall.live();
        std::vector<TileId>::const_iterator found =
            std::find_if(live.begin(), live.end(), [](TileId tile) {
                return tileType(tile) == 3;
            });
        check(found != live.end());
        swapTiles(state, {TileZone::Indicator, 0},
                  {TileZone::LiveWall, static_cast<size_t>(found - live.begin())});
        return state;
    }

    void narukaPayments() {
        GameState state = dealt(waitOnWhite, 31, 4);
        state.riichiPot = 2200;
        state.cardBetPot = 800;
        state.honbaCount = 1;
        Game ordinary(state);
        ordinary.apply({Action::Draw, 0, {}});
        ordinary.apply({Action::Win, 0, ordinary.state().players[0].hand.drawn});

        state.activeCards[0] = motouchiNarukaCard;
        Game naruka(state);
        naruka.apply({Action::Draw, 0, {}});
        naruka.apply({Action::Win, 0, naruka.state().players[0].hand.drawn});
        for (int payer = 1; payer < 4; ++payer) {
            check(paidBy(naruka.state().wins[0], payer) ==
                  paidBy(ordinary.state().wins[0], payer) + 1500);
        }

        state.activeCards[0].reset();
        state.activeCards[1] = motouchiNarukaCard;
        Game opponent(state);
        opponent.apply({Action::Draw, 0, {}});
        opponent.apply({Action::Win, 0, opponent.state().players[0].hand.drawn});
        for (int payer = 1; payer < 4; ++payer) {
            check(paidBy(opponent.state().wins[0], payer) ==
                  std::max(0, paidBy(ordinary.state().wins[0], payer) - 1500));
        }
    }

    void sawayaRevealAndExtraTurn() {
        std::array<int, 13> hand = waitOnWhite;
        hand[0] = 33;
        GameState state = dealt(hand, 0, 4);
        state.activeCards[0] = shishiharaSawayaCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId discard = *game.state().players[0].hand.drawn;
        TileId revealed = game.state().wall.live().front();
        game.apply({Action::Discard, 0, discard});
        check(game.state().wall.live().front() == revealed);
        for (int viewer = 0; viewer < 4; ++viewer) {
            GameView view = viewFor(game.state(), viewer);
            check(std::any_of(view.knownWallTiles.begin(), view.knownWallTiles.end(),
                              [&](const WallPeek& peek) {
                                  return peek.zone == WallZone::Live && peek.index == 0 &&
                                         peek.tile.type == 4;
                              }));
        }
        passReactions(game);
        check(game.state().choice &&
              game.state().choice->options == std::vector<std::string>{"sawaya:extra"});
        game.apply({Action::Choose, 0, {}, {}, "sawaya:extra"});
        check(game.state().turnIsExtra && game.state().currentPlayer == 0);
        game.apply({Action::Draw, 0, {}});
        check(game.state().players[0].hand.drawn == revealed);

        GameState terminalState = dealt(hand, 0, 8);
        terminalState.activeCards[0] = shishiharaSawayaCard;
        Game terminal(terminalState);
        terminal.apply({Action::Draw, 0, {}});
        terminal.apply({Action::Discard, 0, terminal.state().players[0].hand.drawn});
        passReactions(terminal);
        check(terminal.state().currentPlayer == 1 && !terminal.state().turnIsExtra);
    }

    void sawayaTanyaoBetAndRiichiHan() {
        GameState betState = dealt(waitOnWhite, 4, 5);
        betState.activeCards[0] = shishiharaSawayaCard;
        Game bet(betState);
        bet.apply({Action::Draw, 0, {}});
        bet.apply({Action::Discard, 0, bet.state().players[0].hand.drawn});
        check(bet.state().cardBetPot == 1500);
        for (int payer = 1; payer < 4; ++payer) {
            check(bet.state().players[payer].score == 24500);
        }

        GameState scoreState = dealt(waitOnWhite, 31, 4);
        scoreState.activeCards[0] = shishiharaSawayaCard;
        scoreState.players[0].riichi = true;
        scoreState.riichiPot = 3200;
        scoreState.cardBetPot = 800;
        Game score(scoreState);
        score.apply({Action::Draw, 0, {}});
        score.apply({Action::Win, 0, score.state().players[0].hand.drawn});
        check(score.state().wins[0].score.abilityHan == 2);
    }

    void sawayaIndicatorSwapAndPrevention() {
        GameState state = doraDiscardState();
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Discard, 0, game.state().players[0].hand.drawn});
        check(game.state().cardBetPot == 1500);
        check(game.state().choice &&
              game.state().choice->options.front().rfind("sawaya:swap:", 0) == 0);
        TileId incoming = game.state().wall.indicator(0);
        TileId outgoing = game.state().players[0].hand.concealed[0];
        std::string choice = game.state().choice->options.front();
        game.apply({Action::Choose, 0, {}, {}, choice});
        check(game.state().wall.indicator(0) == outgoing);
        check(game.state().players[0].hand.concealed[0] == incoming);
        check(viewFor(game.state(), 1).seats[0].hand[0].face.has_value());
        check(viewFor(game.state(), 1).doraIndicators[0].type == tileType(outgoing));

        state.activeCards[1] = motouchiNarukaCard;
        Game prevented(state);
        prevented.apply({Action::Draw, 0, {}});
        prevented.apply({Action::Discard, 0, prevented.state().players[0].hand.drawn});
        prevented.apply({Action::Choose, 0, {}, {},
                         prevented.state().choice->options.front()});
        check(prevented.state().phase == Phase::Prevention);
        prevented.apply({Action::Prevent, 1, {}});
        check(prevented.state().wall.indicator(0) == incoming);
        check(prevented.state().cardBetPot == 2500);
    }
}

int main() {
    try {
        narukaPayments();
        sawayaRevealAndExtraTurn();
        sawayaTanyaoBetAndRiichiHan();
        sawayaIndicatorSwapAndPrevention();
        std::cout << "Naruka and Sawaya tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
