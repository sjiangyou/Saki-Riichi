#include "Game.h"
#include "utils/Scoring.h"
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
            throw std::runtime_error("Moko/Yae test failed at line " +
                                     std::to_string(at.line()));
        }
    }

    template <typename Function>
    void rejects(Function action) {
        bool rejected = false;
        try {
            action();
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        check(rejected);
    }

    std::array<int, 13> range() {
        std::array<int, 13> result{};
        std::iota(result.begin(), result.end(), 0);
        return result;
    }

    GameState dealt(const std::array<std::array<int, 13>, 4>& hands, int nextType) {
        std::array<int, 34> copies{};
        std::vector<TileId> order;
        for (int index = 0; index < 13; ++index) {
            for (int player = 0; player < 4; ++player) {
                int type = hands[player][index];
                check(type >= 0 && type < 34 && copies[type] < 4);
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

    void mokoShapeAndScore() {
        const std::array<int, 13> shape =
            {0, 3, 6, 9, 12, 15, 18, 21, 24, 27, 28, 29, 30};
        GameState state = dealt({shape, range(), range(), range()}, 31);
        state.activeCards[0] = tsuikiMokoCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        check(game.canTsumo(0));
        TileId winning = *game.state().players[0].hand.drawn;
        WinContext context;
        context.winner = 0;
        context.source = 0;
        context.tsumo = true;
        context.winningTile = winning;
        context.mokoShiisuupuutaa = true;
        ScoreResult score = ScoringPolicy().score(game.state().players[0].hand, context);
        check(score.eligible && score.fu == 25 && score.yakuHan >= 2);
        check(std::any_of(score.yaku.begin(), score.yaku.end(), [](const Yaku& yaku) {
            return yaku.name == "shiisuupuutaa" && yaku.han == 2;
        }));
        context.doraIndicators.push_back(static_cast<TileId>(4 * 25));
        context.uraIndicators.push_back(static_cast<TileId>(4 * 26));
        score = ScoringPolicy().score(game.state().players[0].hand, context);
        check(score.uraHan > 0);
        context.mokoShiisuupuutaa = false;
        rejects([&] { ScoringPolicy().score(game.state().players[0].hand, context); });

        Counts invalid{};
        for (int type : shape) {
            ++invalid[type];
        }
        ++invalid[31];
        check(isShiisuupuutaa(invalid));
        --invalid[3];
        ++invalid[1];
        check(!isShiisuupuutaa(invalid));
    }

    const std::array<int, 13> yaeShape =
        {0, 1, 2, 9, 10, 11, 18, 19, 3, 4, 15, 15, 26};

    void yaeDeclarationAndLock() {
        GameState state = dealt({yaeShape, range(), range(), range()}, 33);
        state.activeCards[0] = yaeKobashiriCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId drawn = *game.state().players[0].hand.drawn;
        game.apply({Action::DeclareIishanten, 0, drawn});
        check(game.state().yaeIishantenDeclared[0]);

        GameState locked = dealt({yaeShape, range(), range(), range()}, 33);
        locked.activeCards[0] = yaeKobashiriCard;
        locked.yaeIishantenDeclared[0] = true;
        Game lockedGame(locked);
        lockedGame.apply({Action::Draw, 0, {}});
        TileId other = lockedGame.state().players[0].hand.concealed.front();
        rejects([&] { lockedGame.apply({Action::Discard, 0, other}); });
        lockedGame.apply({Action::Discard, 0,
                          *lockedGame.state().players[0].hand.drawn});
    }

    void yaeClaimRequiresRiichi() {
        GameState state = dealt({range(), yaeShape, range(), range()}, 20);
        state.activeCards[1] = yaeKobashiriCard;
        state.yaeIishantenDeclared[1] = true;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId offered = *game.state().players[0].hand.drawn;
        game.apply({Action::Discard, 0, offered});
        check(game.state().choice.has_value());
        check(game.state().choice->player == 1);
        check(game.state().choice->options == std::vector<std::string>{"yae:claim"});
        game.apply({Action::Choose, 1, {}, {}, "yae:claim"});
        for (int player = 1; player < 4 && game.state().phase == Phase::Reaction;
             ++player) {
            game.apply({Action::Pass, player, {}});
        }
        check(game.state().phase == Phase::Discard);
        check(game.state().currentPlayer == 1);
        check(game.state().yaeMustRiichi[1]);
        check(game.state().yaeMarkedPlayer[1] == 0);
        rejects([&] { game.apply({Action::Discard, 1, offered}); });
        std::vector<TileId> riichi = game.legalRiichiDiscards(1);
        check(!riichi.empty());
        game.apply({Action::Riichi, 1, riichi.front()});
        check(!game.state().yaeMustRiichi[1]);
        check(!game.state().yaeDrawRiichi[1]);
    }

    void yaeClaimPriorityAndEligibility() {
        std::array<int, 13> ponHand =
            {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 20, 20};
        GameState state = dealt({range(), yaeShape, ponHand, range()}, 20);
        state.activeCards[1] = yaeKobashiriCard;
        state.yaeIishantenDeclared[1] = true;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId offered = *game.state().players[0].hand.drawn;
        game.apply({Action::Discard, 0, offered});
        check(game.state().choice && game.state().choice->player == 1);
        game.apply({Action::Choose, 1, {}, {}, "yae:claim"});
        game.apply({Action::Pass, 1, {}});
        std::vector<Command> reactions = game.legalReactions(2);
        std::vector<Command>::iterator pon = std::find_if(
            reactions.begin(), reactions.end(), [](const Command& command) {
                return command.action == Action::Pon;
            });
        check(pon != reactions.end());
        game.apply(*pon);
        game.apply({Action::Pass, 3, {}});
        check(game.state().currentPlayer == 2);
        check(game.state().phase == Phase::Discard);
        check(!game.state().yaeMustRiichi[1]);

        state.players[1].score = 900;
        Game ineligible(state);
        ineligible.apply({Action::Draw, 0, {}});
        ineligible.apply({Action::Discard, 0,
                          *ineligible.state().players[0].hand.drawn});
        check(!ineligible.state().choice.has_value());
    }

    void yaeDrawRiichiAndMarkedRon() {
        const std::array<int, 13> tenpai =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 3, 4, 15, 15};
        GameState state = dealt({range(), tenpai, range(), range()}, 5);
        state.activeCards[1] = yaeKobashiriCard;
        state.players[1].riichi = true;
        state.yaeIishantenDeclared[1] = true;
        state.yaeDrawRiichi[1] = true;
        state.yaeMarkedPlayer[1] = 0;

        auto win = [&](GameState setup) {
            Game game(setup);
            game.apply({Action::Draw, 0, {}});
            TileId offered = *game.state().players[0].hand.drawn;
            game.apply({Action::Discard, 0, offered});
            std::vector<Command> reactions = game.legalReactions(1);
            check(std::any_of(reactions.begin(), reactions.end(),
                              [](const Command& command) {
                                  return command.action == Action::Win;
                              }));
            game.apply({Action::Win, 1, offered});
            for (int player = 2; player < 4 && game.state().phase == Phase::Reaction;
                 ++player) {
                game.apply({Action::Pass, player, {}});
            }
            check(game.state().wins.size() == 1);
            return game.state().wins.front();
        };

        GameState unmarked = state;
        unmarked.yaeMarkedPlayer[1].reset();
        WinOutcome base = win(unmarked);
        WinOutcome marked = win(state);
        check(std::any_of(marked.score.yaku.begin(), marked.score.yaku.end(),
                          [](const Yaku& yaku) {
                              return yaku.name == "riichi" && yaku.han == 2;
                          }));
        int basePaid = 0;
        int markedPaid = 0;
        for (const Payment& payment : base.payments) {
            if (payment.from == 0 && payment.to == 1) {
                basePaid += payment.points;
            }
        }
        for (const Payment& payment : marked.payments) {
            if (payment.from == 0 && payment.to == 1) {
                markedPaid += payment.points;
            }
        }
        check(basePaid > 0 && markedPaid == 2 * basePaid);

        GameState tsumoState = dealt({tenpai, range(), range(), range()}, 5);
        tsumoState.activeCards[0] = yaeKobashiriCard;
        tsumoState.players[0].riichi = true;
        tsumoState.yaeIishantenDeclared[0] = true;
        tsumoState.yaeDrawRiichi[0] = true;
        tsumoState.yaeMarkedPlayer[0] = 1;
        auto tsumo = [&](GameState setup) {
            Game game(setup);
            game.apply({Action::Draw, 0, {}});
            check(game.canTsumo(0));
            game.apply({Action::Win, 0,
                        *game.state().players[0].hand.drawn});
            return game.state().wins.front();
        };
        GameState ordinaryTsumo = tsumoState;
        ordinaryTsumo.yaeMarkedPlayer[0].reset();
        WinOutcome regular = tsumo(ordinaryTsumo);
        WinOutcome doubled = tsumo(tsumoState);
        for (int payer = 1; payer < 4; ++payer) {
            int normalPoints = 0;
            int doubledPoints = 0;
            for (const Payment& payment : regular.payments) {
                if (payment.from == payer && payment.to == 0) {
                    normalPoints += payment.points;
                }
            }
            for (const Payment& payment : doubled.payments) {
                if (payment.from == payer && payment.to == 0) {
                    doubledPoints += payment.points;
                }
            }
            check(normalPoints > 0);
            check(doubledPoints == (payer == 1 ? 2 : 1) * normalPoints);
        }
    }
}

int main() {
    try {
        mokoShapeAndScore();
        yaeDeclarationAndLock();
        yaeClaimRequiresRiichi();
        yaeClaimPriorityAndEligibility();
        yaeDrawRiichiAndMarkedRon();
        std::cout << "Moko/Yae tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
