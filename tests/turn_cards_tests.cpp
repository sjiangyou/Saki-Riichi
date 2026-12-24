#include "Game.h"
#include <algorithm>
#include <array>
#include <iostream>
#include <numeric>
#include <stdexcept>

using namespace riichi;

namespace {
    void check(bool condition, int line) {
        if (!condition) {
            throw std::runtime_error("Turn card test failed at line " +
                                     std::to_string(line));
        }
    }
#define check(condition) check((condition), __LINE__)

    std::array<int, 13> range(int first) {
        std::array<int, 13> result{};
        std::iota(result.begin(), result.end(), first);
        return result;
    }

    GameState dealt(const std::array<std::array<int, 13>, 4>& hands, int firstDraw) {
        std::array<int, 34> copies{};
        std::vector<TileId> order;
        for (int index = 0; index < 13; ++index) {
            for (int player = 0; player < 4; ++player) {
                int type = hands[player][index];
                check(type >= 0 && type < 34 && copies[type] < 4);
                order.push_back(static_cast<TileId>(type * 4 + copies[type]++));
            }
        }
        check(copies[firstDraw] < 4);
        order.push_back(static_cast<TileId>(firstDraw * 4 + copies[firstDraw]++));
        for (int type = 0; type < 34; ++type) {
            while (copies[type] < 4) {
                order.push_back(static_cast<TileId>(type * 4 + copies[type]++));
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
        int discarder = game.state().reaction->discarder;
        for (int player = 0; player < 4 && game.state().phase == Phase::Reaction; ++player) {
            if (player != discarder && !game.state().reaction->responses[player]) {
                game.apply({Action::Pass, player, {}});
            }
        }
    }

    TileId tileOfType(const Hand& hand, int type) {
        std::vector<TileId>::const_iterator found =
            std::find_if(hand.concealed.begin(), hand.concealed.end(),
                         [&](TileId tile) { return tileType(tile) == type; });
        check(found != hand.concealed.end());
        return *found;
    }

    void testAislinnAutomaticTurn() {
        GameState state = dealt({range(0), range(13), range(13), range(13)}, 26);
        state.activeCards[0] = aislinnWishartCard;
        state.startingScore = 30000;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Discard, 0, game.state().players[0].hand.drawn});
        passReactions(game);
        check(game.state().currentPlayer == 0 && game.state().turnIsExtra);
        check(game.state().extraTurnsTaken[0] == 1);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Discard, 0, tileOfType(game.state().players[0].hand, 1)});
        passReactions(game);
        check(game.state().currentPlayer == 1 && !game.state().turnIsExtra);
        state.startingScore = 25000;
        Game equalScore(state);
        equalScore.apply({Action::Draw, 0, {}});
        equalScore.apply({Action::Discard, 0, equalScore.state().players[0].hand.drawn});
        passReactions(equalScore);
        check(equalScore.state().currentPlayer == 1 && !equalScore.state().turnIsExtra);
    }

    void testTakimiExtraTurn() {
        GameState state = dealt({range(0), range(13), range(13), range(13)}, 26);
        state.activeCards[0] = takimiHaruCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Discard, 0, tileOfType(game.state().players[0].hand, 1)});
        passReactions(game);
        check(game.state().currentPlayer == 0 && game.state().turnIsExtra);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Discard, 0, tileOfType(game.state().players[0].hand, 7)});
        passReactions(game);
        check(game.state().currentPlayer == 1 && game.state().extraTurnsTaken[0] == 1);
    }

    GameState callFixture() {
        std::array<int, 13> caller = {4, 5, 13, 14, 15, 16, 17,
                                      18, 19, 20, 21, 22, 23};
        return dealt({range(0), caller, range(13), range(13)}, 3);
    }

    Command chiiAfterFirstDiscard(Game& game) {
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Discard, 0, game.state().players[0].hand.drawn});
        std::vector<Command> options = game.legalReactions(1);
        std::vector<Command>::iterator found =
            std::find_if(options.begin(), options.end(),
                         [](const Command& command) {
                             return command.action == Action::Chii &&
                                    command.consumed.size() == 2 &&
                                    tileType(command.consumed[0]) == 4 &&
                                    tileType(command.consumed[1]) == 5;
                         });
        check(found != options.end());
        return *found;
    }

    void testCallPaymentAndJunTurn() {
        GameState state = callFixture();
        state.activeCards[1] = inoueJunCard;
        state.activeCards[2] = aislinnWishartCard;
        Game game(state);
        Command chii = chiiAfterFirstDiscard(game);
        game.apply(chii);
        passReactions(game);
        check(game.state().currentPlayer == 1 && game.state().phase == Phase::Discard);
        check(game.state().players[0].score == 24300);
        check(game.state().players[1].score == 24200);
        check(game.state().cardBetPot == 1500);
        check(game.state().pendingExtraTurnPlayer == 1);
        Game interrupted = game;
        interrupted.apply({Action::Discard, 1,
                           tileOfType(interrupted.state().players[1].hand, 13)});
        std::vector<Command> responses = interrupted.legalReactions(2);
        std::vector<Command>::iterator secondCall =
            std::find_if(responses.begin(), responses.end(),
                         [](const Command& command) {
                             return command.action == Action::Chii;
                         });
        check(secondCall != responses.end());
        interrupted.apply(*secondCall);
        passReactions(interrupted);
        check(interrupted.state().currentPlayer == 2 &&
              !interrupted.state().turnIsExtra &&
              interrupted.state().extraTurnsTaken[1] == 0);
        game.apply({Action::Discard, 1, tileOfType(game.state().players[1].hand, 13)});
        passReactions(game);
        check(game.state().currentPlayer == 1 && game.state().turnIsExtra);
        Game::validateIntegrity(game.state());

        state = callFixture();
        state.activeCards[1] = aislinnWishartCard;
        state.startingScore = 30000;
        Game callingAislinn(state);
        chii = chiiAfterFirstDiscard(callingAislinn);
        callingAislinn.apply(chii);
        passReactions(callingAislinn);
        callingAislinn.apply({Action::Discard, 1,
                              tileOfType(callingAislinn.state().players[1].hand, 13)});
        passReactions(callingAislinn);
        check(callingAislinn.state().currentPlayer == 2 &&
              !callingAislinn.state().turnIsExtra);

        state = callFixture();
        state.activeCards[1] = inoueJunCard;
        state.activeCards[2] = aislinnWishartCard;
        state.activeCards[3] = meganDavinCard;
        state.duelDecided[3] = true;
        state.duel = DuelState{3, 2};
        Game suppressedAislinn(state);
        chii = chiiAfterFirstDiscard(suppressedAislinn);
        suppressedAislinn.apply(chii);
        passReactions(suppressedAislinn);
        check(suppressedAislinn.state().players[0].score == 24300 &&
              suppressedAislinn.state().players[1].score == 25700 &&
              suppressedAislinn.state().cardBetPot == 0);

        state = callFixture();
        state.activeCards[0] = motouchiNarukaCard;
        state.activeCards[1] = inoueJunCard;
        state.activeCards[2] = aislinnWishartCard;
        Game preventedCall(state);
        chii = chiiAfterFirstDiscard(preventedCall);
        preventedCall.apply(chii);
        passReactions(preventedCall);
        check(preventedCall.state().phase == Phase::Prevention &&
              preventedCall.state().cardBetPot == 0);
        preventedCall.apply({Action::Prevent, 0, {}});
        check(preventedCall.state().players[0].score == 24000 &&
              preventedCall.state().players[1].score == 25000 &&
              preventedCall.state().cardBetPot == 1000 &&
              !preventedCall.state().pendingExtraTurnPlayer);
    }

    void testJunIppatsuChoiceAndTakimiFaceDown() {
        GameState state = callFixture();
        state.activeCards[1] = inoueJunCard;
        state.players[2].riichi = true;
        state.players[2].ippatsu = true;
        Game jun(state);
        Command chii = chiiAfterFirstDiscard(jun);
        jun.apply(chii);
        passReactions(jun);
        check(jun.state().phase == Phase::Choice);
        check(jun.state().choice->player == 1);
        check(jun.state().choice->options == std::vector<std::string>{"jun:face-down"});
        jun.apply({Action::Choose, 1, {}, {}, "jun:face-down"});
        check(jun.state().pendingExtraTurnPlayer == std::nullopt);
        TileId tile = tileOfType(jun.state().players[1].hand, 13);
        jun.apply({Action::DiscardFaceDown, 1, tile});
        passReactions(jun);
        check(!jun.state().players[1].pond.back().faceUp);
        check(jun.state().currentPlayer == 2 && !jun.state().turnIsExtra);

        Game junKeepsTurn(state);
        chii = chiiAfterFirstDiscard(junKeepsTurn);
        junKeepsTurn.apply(chii);
        passReactions(junKeepsTurn);
        check(junKeepsTurn.state().phase == Phase::Choice);
        junKeepsTurn.apply({Action::Pass, 1, {}});
        junKeepsTurn.apply({Action::Discard, 1,
                            tileOfType(junKeepsTurn.state().players[1].hand, 13)});
        passReactions(junKeepsTurn);
        check(junKeepsTurn.state().currentPlayer == 1 &&
              junKeepsTurn.state().turnIsExtra);

        state.activeCards[0] = haramuraNodokaCard;
        Game blockedJun(state);
        chii = chiiAfterFirstDiscard(blockedJun);
        blockedJun.apply(chii);
        passReactions(blockedJun);
        check(blockedJun.state().phase == Phase::Discard &&
              blockedJun.legalFaceDownDiscards(1).empty());

        state = callFixture();
        state.activeCards[1] = takimiHaruCard;
        Game takimi(state);
        chii = chiiAfterFirstDiscard(takimi);
        takimi.apply(chii);
        passReactions(takimi);
        check(!takimi.legalFaceDownDiscards(1).empty());
        takimi.apply({Action::DiscardFaceDown, 1,
                      tileOfType(takimi.state().players[1].hand, 13)});
        passReactions(takimi);
        check(!takimi.state().players[1].pond.back().faceUp);
    }
}

int main() {
    try {
        testAislinnAutomaticTurn();
        testTakimiExtraTurn();
        testCallPaymentAndJunTurn();
        testJunIppatsuChoiceAndTakimiFaceDown();
        std::cout << "Turn card tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
