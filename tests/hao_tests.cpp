#include "Game.h"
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
            throw std::runtime_error("Hao test failed at line " +
                                     std::to_string(location.line()));
        }
    }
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
                order.push_back(static_cast<TileId>(4 * type + copies[type]++));
            }
        }
        check(copies[firstDraw] < 4);
        order.push_back(static_cast<TileId>(4 * firstDraw + copies[firstDraw]++));
        for (int type = 0; type < 34; ++type) {
            while (copies[type] < 4) {
                order.push_back(static_cast<TileId>(4 * type + copies[type]++));
            }
        }
        std::rotate(order.begin() + 53, order.end() - 14, order.end());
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
    int paidBy(const std::vector<Payment>& payments, int payer) {
        int total = 0;
        for (const Payment& payment : payments) {
            if (payment.from == payer) {
                total += payment.points;
            }
        }
        return total;
    }
    bool hasWin(const Game& game, int player) {
        std::vector<Command> options = game.legalReactions(player);
        return std::any_of(options.begin(), options.end(), [](const Command& command) {
            return command.action == Action::Win;
        });
    }
    constexpr std::array<int, 13> noYakuWait =
        {0, 1, 2, 12, 13, 14, 6, 7, 8, 11, 12, 13, 30};
    constexpr std::array<int, 13> fourOneWait =
        {0, 0, 0, 1, 2, 12, 13, 14, 15, 16, 17, 27, 27};
    constexpr std::array<int, 13> kanHand =
        {0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 27, 27};
    constexpr std::array<int, 13> kokushiMissingOne =
        {8, 9, 17, 18, 26, 27, 28, 29, 30, 31, 32, 33, 33};

    void suitChoiceAndNormalYaku() {
        GameState state = dealt({fourOneWait, range(13), range(13), range(13)}, 0);
        state.activeCards[0] = haoHuiyuCard;
        Game blocked(state);
        blocked.apply({Action::Draw, 0, {}});
        check(blocked.state().choice &&
              blocked.state().choice->options.size() == 3);
        blocked.apply({Action::Choose, 0, {}, {}, "hao:manzu"});
        check(!blocked.canTsumo(0));
        check(blocked.legalRiichiDiscards(0).empty());

        state.haoSuit[0] = 2;
        state.honbaCount = 1;
        Game allowed(state);
        allowed.apply({Action::Draw, 0, {}});
        check(allowed.canTsumo(0));
        allowed.apply({Action::Win, 0, allowed.state().players[0].hand.drawn});
        const ScoreResult& score = allowed.state().wins[0].score;
        check(score.eligible && !score.yaku.empty());
        check(score.abilityHan == 1);
        check(score.doraHan == 0 && score.uraHan == 0 && score.redHan == 0);
        int ron = (score.basePoints * 6 + 99) / 100 * 100;
        check(paidBy(allowed.state().wins[0].payments, 1) == ron + 1300);
    }
    void yakulessRonAndFuriten() {
        GameState state = dealt({range(17), noYakuWait,
                                 range(17), range(17)}, 30);
        state.activeCards[1] = haoHuiyuCard;
        state.haoSuit[1] = 2;
        state.honbaCount = 1;
        TileId previous = state.wall.takeLive(state.wall.live().size() - 1);
        state.players[1].pond.push_back({previous, false, true});
        state.players[1].discardHistory.push_back({previous, false, true});
        state.players[1].temporaryFuriten = true;
        state.players[1].riichiFuriten = true;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Discard, 0, game.state().players[0].hand.drawn});
        check(hasWin(game, 1));
        game.apply({Action::Win, 1, game.state().reaction->tile});
        passReactions(game);
        check(game.state().wins.size() == 1);
        const WinOutcome& win = game.state().wins[0];
        check(win.score.eligible && win.score.yaku.empty() && win.score.han == 0);
        check(paidBy(win.payments, 0) == 1300);
    }
    void yakulessOpenTsumoHonba() {
        GameState state = dealt({range(17), noYakuWait,
                                 range(17), range(17)}, 30);
        state.activeCards[1] = haoHuiyuCard;
        state.haoSuit[1] = 2;
        state.currentPlayer = 1;
        state.honbaCount = 1;
        Hand& hand = state.players[1].hand;
        std::vector<TileId> sequence(hand.concealed.begin(), hand.concealed.begin() + 3);
        hand.concealed.erase(hand.concealed.begin(), hand.concealed.begin() + 3);
        hand.melds.push_back({MeldKind::Sequence, sequence, false, 0, sequence.front()});
        state.openingInterrupted = true;
        Game game(state);
        game.apply({Action::Draw, 1, {}});
        check(game.canTsumo(1));
        game.apply({Action::Win, 1, game.state().players[1].hand.drawn});
        const WinOutcome& win = game.state().wins[0];
        check(win.score.yaku.empty() && win.score.han == 0);
        for (int payer : {0, 2, 3}) {
            check(paidBy(win.payments, payer) == 2300);
        }
    }
    void declaredSuitBlocksTenpaiClaim() {
        GameState state = dealt({range(17), noYakuWait,
                                 range(17), range(17)}, 30);
        state.activeCards[0] = someyaMakoCard;
        state.activeCards[1] = haoHuiyuCard;
        state.currentPlayer = 1;
        state.haoSuit[1] = 0;
        Game blocked(state);
        blocked.apply({Action::Draw, 1, {}});
        check(blocked.legalTenpaiDeclarationDiscards(1).empty());

        state.haoSuit[1] = 2;
        Game allowed(state);
        allowed.apply({Action::Draw, 1, {}});
        check(!allowed.legalTenpaiDeclarationDiscards(1).empty());
    }
    void kanPaysAtDeclarationEvenWhenRobbed() {
        GameState state = dealt({kanHand, kokushiMissingOne,
                                 range(13), range(13)}, 0);
        state.activeCards[0] = haoHuiyuCard;
        state.haoSuit[0] = 2;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        std::vector<Command> kans = game.legalKans(0);
        std::vector<Command>::iterator ankan = std::find_if(
            kans.begin(), kans.end(), [](const Command& command) {
                return command.action == Action::Ankan;
            });
        check(ankan != kans.end());
        game.apply(*ankan);
        check(game.state().haoKanPayments.size() == 3);
        check(game.state().players[0].score == 31000);
        check(hasWin(game, 1));
        game.apply({Action::Win, 1, game.state().reaction->tile});
        passReactions(game);
        check(game.state().wins.size() == 1);
        check(game.state().haoKanPayments.size() == 3);
        check(game.state().roundSettlement.has_value());
        check(std::count_if(game.state().roundSettlement->payments.begin(),
                            game.state().roundSettlement->payments.end(),
                            [](const Payment& payment) {
                                return payment.to == 0 && payment.points == 2000;
                            }) == 3);
    }
    void daiminkanPaysBeforeOtherResponses() {
        GameState state = dealt({range(13), kanHand,
                                 range(13), range(13)}, 0);
        state.activeCards[1] = haoHuiyuCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Discard, 0, game.state().players[0].hand.drawn});
        std::vector<Command> options = game.legalReactions(1);
        std::vector<Command>::iterator kan = std::find_if(
            options.begin(), options.end(), [](const Command& command) {
                return command.action == Action::Daiminkan;
            });
        check(kan != options.end());
        game.apply(*kan);
        check(game.state().phase == Phase::Reaction);
        check(game.state().haoKanPayments.size() == 1 &&
              game.state().haoKanPayments[0].points == 2000);
        check(game.state().players[0].score == 23000 &&
              game.state().players[1].score == 27000);
    }
    void shouminkanPaysAtDeclaration() {
        GameState state = dealt({kanHand, range(13),
                                 range(13), range(13)}, 0);
        state.activeCards[0] = haoHuiyuCard;
        state.haoSuit[0] = 2;
        Hand& hand = state.players[0].hand;
        std::vector<TileId> triple(hand.concealed.begin(), hand.concealed.begin() + 3);
        hand.concealed.erase(hand.concealed.begin(), hand.concealed.begin() + 3);
        hand.melds.push_back({MeldKind::Triplet, triple, false, 1, triple.front()});
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        std::vector<Command> kans = game.legalKans(0);
        std::vector<Command>::iterator added = std::find_if(
            kans.begin(), kans.end(), [](const Command& command) {
                return command.action == Action::Shouminkan;
            });
        check(added != kans.end());
        game.apply(*added);
        check(game.state().haoKanPayments.size() == 3);
        check(game.state().players[0].score == 28000);
    }
    void notenExcludesHaoWithoutRedistribution() {
        GameState state = dealt({range(0), range(13),
                                 range(0), range(13)}, 27);
        state.activeCards[1] = haoHuiyuCard;
        state.haoSuit[1] = 2;
        for (int player = 0; player < 4; ++player) {
            const std::vector<TileId>& live = state.wall.live();
            size_t index = static_cast<size_t>(std::find_if(
                live.begin(), live.end(), [](TileId tile) {
                    int type = tileType(tile);
                    return type < 27 && type % 9 >= 1 && type % 9 <= 7;
                }) - live.begin());
            check(index < live.size());
            TileId discard = state.wall.takeLive(index);
            state.players[player].pond.push_back({discard, false, true});
            state.players[player].discardHistory.push_back({discard, false, true});
        }
        state.phase = Phase::DrawReveal;
        DrawRevealWindow reveal;
        reveal.structuralTenpai = {true, false, true, false};
        reveal.show = {true, false, true, false};
        reveal.responded = {true, false, true, true};
        state.drawReveal = reveal;
        Game game(state);
        game.apply({Action::Pass, 1, {}});
        check(game.state().drawOutcome.has_value());
        const std::vector<Payment>& payments = game.state().drawOutcome->payments;
        check(payments.size() == 1);
        check(payments[0].from == 3 && payments[0].to == 2 &&
              payments[0].points == 1500);
    }
}

int main() {
    try {
        suitChoiceAndNormalYaku();
        yakulessRonAndFuriten();
        yakulessOpenTsumoHonba();
        declaredSuitBlocksTenpaiClaim();
        kanPaysAtDeclarationEvenWhenRobbed();
        daiminkanPaysBeforeOtherResponses();
        shouminkanPaysAtDeclaration();
        notenExcludesHaoWithoutRedistribution();
        std::cout << "Hao tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
