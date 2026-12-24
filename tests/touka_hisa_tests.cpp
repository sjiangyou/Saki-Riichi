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
            throw std::runtime_error("Touka/Hisa test failed at line " +
                                     std::to_string(location.line()));
        }
    }
    std::array<int, 13> range(int first) {
        std::array<int, 13> result{};
        std::iota(result.begin(), result.end(), first);
        return result;
    }
    GameState dealt(const std::array<std::array<int, 13>, 4>& hands,
                    int firstDraw, int secondDraw = -1) {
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
        if (secondDraw >= 0) {
            check(copies[secondDraw] < 4);
            order.push_back(static_cast<TileId>(4 * secondDraw + copies[secondDraw]++));
        }
        for (int type = 0; type < 34; ++type) {
            while (copies[type] < 4) {
                order.push_back(static_cast<TileId>(4 * type + copies[type]++));
            }
        }
        std::rotate(order.begin() + (secondDraw >= 0 ? 54 : 53),
                    order.end() - 14, order.end());
        GameState state{Wall(order)};
        state.mode = GameMode::Saki;
        for (int index = 0; index < 13; ++index) {
            for (Player& player : state.players) {
                player.hand.concealed.push_back(state.wall.draw());
            }
        }
        return state;
    }
    size_t liveIndex(const GameState& state, int type) {
        const std::vector<TileId>& live = state.wall.live();
        for (size_t index = live.size(); index > 0; --index) {
            if (tileType(live[index - 1]) == type) {
                return index - 1;
            }
        }
        throw std::runtime_error("Missing live tile");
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
    int paidBy(const WinOutcome& outcome, int payer) {
        int total = 0;
        for (const Payment& payment : outcome.payments) {
            if (payment.from == payer) {
                total += payment.points;
            }
        }
        return total;
    }
    constexpr std::array<int, 13> whiteWait =
        {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
    constexpr std::array<int, 13> chinitsuWait =
        {0, 1, 2, 1, 2, 3, 2, 3, 4, 3, 4, 5, 6};
    constexpr std::array<int, 13> honitsuFiveWait =
        {0, 1, 2, 5, 6, 7, 33, 33, 33, 30, 30, 30, 4};

    void toukaDealerPaymentsAndRank() {
        GameState nondealer = dealt({range(13), whiteWait, range(13), range(13)}, 31);
        nondealer.activeCards[1] = ryuumonbuchiToukaCard;
        nondealer.currentPlayer = 1;
        nondealer.players[1].riichi = true;
        nondealer.honbaCount = 2;
        Game game(nondealer);
        game.apply({Action::Draw, 1, {}});
        game.apply({Action::Win, 1, game.state().players[1].hand.drawn});
        int base = game.state().wins[0].score.basePoints;
        check(paidBy(game.state().wins[0], 0) == 2 * base + 200);
        check(paidBy(game.state().wins[0], 2) == 2 * base + 200);

        GameState dealer = dealt({chinitsuWait, range(13), range(13), range(13)}, 6);
        dealer.openingInterrupted = true;
        dealer.activeCards[0] = ryuumonbuchiToukaCard;
        dealer.players[0].riichi = true;
        Game promoted(dealer);
        promoted.apply({Action::Draw, 0, {}});
        promoted.apply({Action::Win, 0, promoted.state().players[0].hand.drawn});
        check(promoted.state().wins[0].score.limit == Limit::Sanbaiman);
    }
    void toukaGuaranteedNextDraw() {
        GameState state = dealt({chinitsuWait, range(13), range(13), range(13)},
                                31, 32);
        state.activeCards[0] = ryuumonbuchiToukaCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Riichi, 0, game.state().players[0].hand.drawn});
        passReactions(game);
        check(game.state().toukaGuaranteedDraw[0]);
        GameState ready = game.state();
        ready.phase = Phase::Draw;
        ready.currentPlayer = 0;
        ready.reaction.reset();
        ready.choice.reset();
        Game resumed(ready);
        resumed.apply({Action::Draw, 0, {}});
        check(resumed.state().toukaGuaranteedTile[0] ==
              resumed.state().players[0].hand.drawn);
        check(resumed.canTsumo(0));
    }
    void toukaChecksRedAndPlainCopies() {
        GameState state = dealt({range(13), honitsuFiveWait,
                                 range(13), range(13)}, 31);
        state.activeCards[1] = ryuumonbuchiToukaCard;
        state.currentPlayer = 1;
        state.openingInterrupted = true;
        std::vector<TileId>& hand = state.players[1].hand.concealed;
        std::vector<TileId>::iterator five = std::find_if(
            hand.begin(), hand.end(), [](TileId tile) { return tileType(tile) == 4; });
        check(five != hand.end() && *five == 16);
        const std::vector<TileId>& live = state.wall.live();
        size_t plain = static_cast<size_t>(std::find(live.begin(), live.end(), 17) -
                                           live.begin());
        check(plain < live.size());
        std::swap(*five, state.wall.slot(WallZone::Live, plain));
        std::swap(state.wall.slot(WallZone::Indicator, 0),
                  state.wall.slot(WallZone::Live, liveIndex(state, 12)));
        Game game(state);
        game.apply({Action::Draw, 1, {}});
        game.apply({Action::Riichi, 1, game.state().players[1].hand.drawn});
        passReactions(game);
        check(!game.state().toukaGuaranteedDraw[1]);
    }
    void hisaSingleWaitAndHellPair() {
        GameState state = dealt({whiteWait, range(13), range(13), range(13)}, 31);
        state.openingInterrupted = true;
        state.activeCards[0] = takeiHisaCard;
        state.honbaCount = 1;
        Game normal(state);
        normal.apply({Action::Draw, 0, {}});
        normal.apply({Action::Win, 0, normal.state().players[0].hand.drawn});
        check(std::any_of(normal.state().wins[0].score.yaku.begin(),
                          normal.state().wins[0].score.yaku.end(),
                          [](const Yaku& yaku) {
                              return yaku.name == "hisa single wait" && yaku.han == 2;
                          }));
        for (int copy = 0; copy < 2; ++copy) {
            TileId shown = state.wall.takeLive(liveIndex(state, 31));
            state.setAside.push_back({shown, 1, copy == 0});
            if (copy == 1) {
                state.visibility.tileRevealTo[shown] = 1u;
            }
        }
        Game hell(state);
        hell.apply({Action::Draw, 0, {}});
        hell.apply({Action::Win, 0, hell.state().players[0].hand.drawn});
        check(paidBy(hell.state().wins[0], 1) ==
              2 * paidBy(normal.state().wins[0], 1));
    }
    void hisaAddedWaitFuriten() {
        GameState state = dealt({range(13), whiteWait, range(13), range(13)}, 3);
        state.activeCards[1] = takeiHisaCard;
        state.players[1].riichi = true;
        state.hisaAdditionalWaits[1][3] = true;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Discard, 0, game.state().players[0].hand.drawn});
        check(hasWin(game, 1));
        game.apply({Action::Win, 1, game.state().reaction->tile});
        passReactions(game);
        check(game.state().wins.size() == 1 &&
              game.state().wins[0].score.jokerIdentity.has_value());

        TileId previous = state.wall.takeLive(liveIndex(state, 3));
        state.players[1].pond.push_back({previous, false, true});
        state.players[1].discardHistory.push_back({previous, false, true});
        Game furiten(state);
        furiten.apply({Action::Draw, 0, {}});
        furiten.apply({Action::Discard, 0, furiten.state().players[0].hand.drawn});
        check(!hasWin(furiten, 1));
    }
    void hisaChoosesLowerQualityRiichi() {
        const std::array<int, 13> hand =
            {9, 10, 11, 18, 19, 20, 27, 27, 27, 0, 0, 0, 1};
        GameState state = dealt({hand, range(13), range(13), range(13)}, 1);
        state.activeCards[0] = takeiHisaCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId discard = *game.state().players[0].hand.drawn;
        std::vector<TileId> choices = game.legalRiichiDiscards(0);
        check(std::find(choices.begin(), choices.end(), discard) != choices.end());
        game.apply({Action::Riichi, 0, discard});
        check(game.state().hisaAdditionalWaits[0][0]);
        passReactions(game);
        check(game.state().players[0].riichi);
    }
}

int main() {
    try {
        toukaDealerPaymentsAndRank();
        toukaGuaranteedNextDraw();
        toukaChecksRedAndPlainCopies();
        hisaSingleWaitAndHellPair();
        hisaAddedWaitFuriten();
        hisaChoosesLowerQualityRiichi();
        std::cout << "Touka and Hisa tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
