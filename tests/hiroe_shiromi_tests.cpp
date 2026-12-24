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
            throw std::runtime_error("Hiroe/Shiromi test failed at line " +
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
    size_t liveIndex(const GameState& state, int type, bool last = false) {
        const std::vector<TileId>& live = state.wall.live();
        if (last) {
            for (size_t index = live.size(); index > 0; --index) {
                if (tileType(live[index - 1]) == type) {
                    return index - 1;
                }
            }
        } else {
            for (size_t index = 0; index < live.size(); ++index) {
                if (tileType(live[index]) == type) {
                    return index;
                }
            }
        }
        throw std::runtime_error("Test tile unavailable");
    }
    void showCopies(GameState& state, int type, int count) {
        for (int copy = 0; copy < count; ++copy) {
            state.setAside.push_back(
                {state.wall.takeLive(liveIndex(state, type, true)), 3, true});
        }
    }
    void passReactions(Game& game) {
        for (int player = 0; player < 4 && game.state().phase == Phase::Reaction; ++player) {
            if (player != game.state().reaction->discarder &&
                !game.state().reaction->responses[player]) {
                game.apply({Action::Pass, player, {}});
            }
        }
    }
    bool hasWin(const Game& game, int player) {
        std::vector<Command> options = game.legalReactions(player);
        return std::any_of(options.begin(), options.end(), [](const Command& command) {
            return command.action == Action::Win;
        });
    }
    int pointsFrom(const std::vector<Payment>& payments, int player) {
        int sum = 0;
        for (const Payment& payment : payments) {
            if (payment.from == player) {
                sum += payment.points;
            }
        }
        return sum;
    }
    constexpr std::array<int, 13> whiteWait =
        {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
    constexpr std::array<int, 13> southTripletWait =
        {0, 1, 2, 9, 10, 11, 18, 19, 20, 28, 28, 28, 31};

    void hiroeTsumoCap() {
        GameState state = dealt(
            {southTripletWait, whiteWait, range(13), range(13)}, 31);
        state.activeCards[1] = atagoHiroeCard;
        state.honbaCount = 1;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Win, 0, game.state().players[0].hand.drawn});
        check(pointsFrom(game.state().wins[0].payments, 1) == 0);

        state.activeCards[1].reset();
        Game ordinary(state);
        ordinary.apply({Action::Draw, 0, {}});
        ordinary.apply({Action::Win, 0, ordinary.state().players[0].hand.drawn});
        check(pointsFrom(ordinary.state().wins[0].payments, 1) > 0);
    }

    void hiroeFuritenRon() {
        GameState state = dealt(
            {southTripletWait, whiteWait, range(13), range(13)}, 31);
        state.activeCards[1] = atagoHiroeCard;
        state.players[1].riichi = true;
        state.players[1].riichiFuriten = true;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Discard, 0, game.state().players[0].hand.drawn});
        check(hasWin(game, 1));
        game.apply({Action::Win, 1, game.state().reaction->tile});
        passReactions(game);
        check(game.state().wins.size() == 1);
        const ScoreResult& score = game.state().wins[0].score;
        check(std::any_of(score.yaku.begin(), score.yaku.end(), [](const Yaku& yaku) {
            return yaku.name == "hiroe furiten ron" && yaku.han == 1;
        }));
    }

    void hiroeIppatsuDiscard() {
        GameState state = dealt({range(0), whiteWait, range(13), range(13)}, 3);
        state.activeCards[1] = atagoHiroeCard;
        state.players[0].score = 30000;
        state.players[1].score = 20000;
        state.players[0].riichi = true;
        state.players[0].ippatsu = true;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId tile = *game.state().players[0].hand.drawn;
        check(game.state().hiroeIppatsuDraw[0] == tile);
        game.apply({Action::Discard, 0, tile});
        check(hasWin(game, 1));
        game.apply({Action::Win, 1, game.state().reaction->tile});
        passReactions(game);
        check(game.state().wins.size() == 1 &&
              game.state().wins[0].score.jokerIdentity.has_value());

        state.players[0].score = 20000;
        Game tied(state);
        tied.apply({Action::Draw, 0, {}});
        tied.apply({Action::Discard, 0, tied.state().players[0].hand.drawn});
        check(!hasWin(tied, 1));
    }

    void shiromiReverseDora() {
        Hand hand;
        hand.concealed = {0, 4, 8, 12, 16, 20, 24, 28, 32,
                          36, 40, 44, 108, 109};
        hand.drawn = 109;
        WinContext context;
        context.winner = 0;
        context.source = 0;
        context.tsumo = true;
        context.winningTile = 109;
        context.doraIndicators.push_back(9); // 3m: forward 4m, backward 2m.
        ScoreResult ordinary = ScoringPolicy{}.score(hand, context);
        context.shiromiReverseDora = true;
        ScoreResult shiromi = ScoringPolicy{}.score(hand, context);
        check(ordinary.doraHan == 1 && shiromi.doraHan == 2);
    }

    void shiromiGenbutsuExtraTurn() {
        GameState state = dealt({range(0), range(13), range(13), range(13)}, 3);
        state.activeCards[0] = kosegawaShiromiCard;
        state.activeCards[1] = atagoHiroeCard;
        state.players[1].riichi = true;
        TileId old = state.wall.takeLive(liveIndex(state, 3, true));
        state.players[1].pond.push_back({old, false, true});
        state.players[1].discardHistory.push_back({old, false, true});
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Discard, 0, game.state().players[0].hand.drawn});
        check(game.state().shiromiSafeDiscard[0]);
        passReactions(game);
        check(game.state().choice &&
              game.state().choice->options ==
                  std::vector<std::string>{"shiromi:extra"});
        game.apply({Action::Choose, 0, {}, {}, "shiromi:extra"});
        check(game.state().turnIsExtra && game.state().currentPlayer == 0);
        game.apply({Action::Draw, 0, {}});
        check(!game.legalFaceDownDiscards(0).empty());
        game.apply({Action::DiscardFaceDown, 0,
                    game.state().players[0].hand.drawn});
    }

    void shiromiFourthCopies() {
        GameState honor = dealt({range(0), range(13), range(13), range(13)}, 31);
        honor.activeCards[0] = kosegawaShiromiCard;
        honor.players[1].riichi = true;
        showCopies(honor, 31, 3);
        showCopies(honor, 33, 4); // Kokushi cannot hold another required orphan.
        Game honorGame(honor);
        honorGame.apply({Action::Draw, 0, {}});
        honorGame.apply({Action::Discard, 0,
                         honorGame.state().players[0].hand.drawn});
        check(honorGame.state().shiromiSafeDiscard[0]);

        GameState held = dealt({range(0), whiteWait, range(13), range(13)}, 31);
        held.activeCards[0] = kosegawaShiromiCard;
        held.players[1].riichi = true;
        TileId opponentWhite = *std::find_if(
            held.players[1].hand.concealed.begin(),
            held.players[1].hand.concealed.end(),
            [](TileId tile) { return tileType(tile) == 31; });
        held.visibility.tileRevealTo[opponentWhite] = 0x0f;
        showCopies(held, 31, 2);
        Game heldGame(held);
        heldGame.apply({Action::Draw, 0, {}});
        heldGame.apply({Action::Discard, 0,
                        heldGame.state().players[0].hand.drawn});
        check(!heldGame.state().shiromiSafeDiscard[0]);

        GameState number = dealt({range(0), range(0), range(0), range(0)}, 22);
        number.activeCards[0] = kosegawaShiromiCard;
        number.players[1].riichi = true;
        showCopies(number, 22, 3);
        showCopies(number, 21, 4);
        showCopies(number, 23, 4);
        Game numberGame(number);
        numberGame.apply({Action::Draw, 0, {}});
        numberGame.apply({Action::Discard, 0,
                          numberGame.state().players[0].hand.drawn});
        check(numberGame.state().shiromiSafeDiscard[0]);
    }

    void shiromiFullSujiAndPassedTile() {
        GameState state = dealt({range(13), range(13), range(13), range(13)}, 3);
        state.activeCards[0] = kosegawaShiromiCard;
        state.players[1].riichi = true;
        TileId one = state.wall.takeLive(liveIndex(state, 0));
        state.players[1].pond.push_back({one, false, true});
        state.players[1].discardHistory.push_back({one, false, true});
        Game half(state);
        half.apply({Action::Draw, 0, {}});
        half.apply({Action::Discard, 0, half.state().players[0].hand.drawn});
        check(!half.state().shiromiSafeDiscard[0]);

        TileId seven = state.wall.takeLive(liveIndex(state, 6));
        state.players[1].pond.push_back({seven, false, true});
        state.players[1].discardHistory.push_back({seven, false, true});
        Game full(state);
        full.apply({Action::Draw, 0, {}});
        full.apply({Action::Discard, 0, full.state().players[0].hand.drawn});
        check(full.state().shiromiSafeDiscard[0]);

        state.players[1].pond.clear();
        state.players[1].discardHistory.clear();
        state.setAside.push_back({one, 1, false});
        state.setAside.push_back({seven, 1, false});
        state.riichiPassedTypes[1][0] = true;
        state.riichiPassedTypes[1][6] = true;
        Game passed(state);
        passed.apply({Action::Draw, 0, {}});
        passed.apply({Action::Discard, 0,
                      passed.state().players[0].hand.drawn});
        check(passed.state().shiromiSafeDiscard[0]);
    }

    void shiromiAbilityOverridesSafety() {
        GameState dragon = dealt({range(0), range(13), range(13), range(13)}, 31);
        dragon.activeCards[0] = kosegawaShiromiCard;
        dragon.activeCards[1] = karijukuTomoeCard;
        dragon.players[1].riichi = true;
        TileId older = dragon.wall.takeLive(liveIndex(dragon, 31, true));
        dragon.players[1].pond.push_back({older, false, true});
        dragon.players[1].discardHistory.push_back({older, false, true});
        Game tomoe(dragon);
        tomoe.apply({Action::Draw, 0, {}});
        tomoe.apply({Action::Discard, 0, tomoe.state().players[0].hand.drawn});
        check(!tomoe.state().shiromiSafeDiscard[0]);

        GameState number = dealt({range(18), range(18), range(18), range(18)}, 12);
        number.activeCards[0] = kosegawaShiromiCard;
        number.activeCards[1] = iwadateYuanCard;
        number.players[1].riichi = true;
        showCopies(number, 12, 3);
        showCopies(number, 11, 4);
        showCopies(number, 13, 4);
        Game yuan(number);
        yuan.apply({Action::Draw, 0, {}});
        yuan.apply({Action::Discard, 0, yuan.state().players[0].hand.drawn});
        check(!yuan.state().shiromiSafeDiscard[0]);
    }
}

int main() {
    try {
        hiroeTsumoCap();
        hiroeFuritenRon();
        hiroeIppatsuDiscard();
        shiromiReverseDora();
        shiromiGenbutsuExtraTurn();
        shiromiFourthCopies();
        shiromiFullSujiAndPassedTile();
        shiromiAbilityOverridesSafety();
        std::cout << "Hiroe and Shiromi tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
