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
            throw std::runtime_error("Kinue/Yuan test failed at line " +
                                     std::to_string(location.line()));
        }
    }
    template <class Function> void rejects(Function action) {
        bool rejected = false;
        try {
            action();
        } catch (const std::exception&) {
            rejected = true;
        }
        check(rejected);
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
        std::vector<TileId>::const_iterator found =
            std::find_if(live.begin(), live.end(), [&](TileId tile) {
                return tileType(tile) == type;
            });
        check(found != live.end());
        return static_cast<size_t>(found - live.begin());
    }
    void reserve(GameState& state, int owner, int type) {
        const std::vector<TileId>& live = state.wall.live();
        std::vector<TileId>::const_reverse_iterator found =
            std::find_if(live.rbegin(), live.rend(), [&](TileId tile) {
                return tileType(tile) == type;
            });
        check(found != live.rend());
        size_t index = live.size() - 1 - static_cast<size_t>(found - live.rbegin());
        state.setAside.push_back({state.wall.takeLive(index), owner, false});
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
        int result = 0;
        for (const Payment& payment : outcome.payments) {
            if (payment.from == payer) {
                result += payment.points;
            }
        }
        return result;
    }
    constexpr std::array<int, 13> waitOnWhite =
        {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
    constexpr std::array<int, 13> yuanWait =
        {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 32};

    void kinueCollectsOnCall() {
        const std::array<int, 13> caller =
            {4, 5, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23};
        GameState state = dealt({range(0), caller, range(13), range(13)}, 3);
        state.activeCards[2] = atagoKinueCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Discard, 0, game.state().players[0].hand.drawn});
        TileId next = game.state().wall.live().front();
        std::vector<Command> options = game.legalReactions(1);
        std::vector<Command>::const_iterator call =
            std::find_if(options.begin(), options.end(), [](const Command& command) {
                return command.action == Action::Chii &&
                       command.consumed.size() == 2 &&
                       tileType(command.consumed[0]) == 4 &&
                       tileType(command.consumed[1]) == 5;
            });
        check(call != options.end());
        game.apply(*call);
        passReactions(game);
        check(game.state().setAside.size() == 1 &&
              game.state().setAside[0].owner == 2 &&
              game.state().setAside[0].tile == next);
        check(viewFor(game.state(), 2).setAside[0].tile.face.has_value());
        check(!viewFor(game.state(), 0).setAside[0].tile.face.has_value());
    }

    void kinueBetGuaranteeAndLock() {
        GameState state = dealt({waitOnWhite, range(13), range(13), range(13)}, 3);
        state.activeCards[0] = atagoKinueCard;
        reserve(state, 0, 3);
        TileId oldDiscard = state.wall.takeLive(liveIndex(state, 3) + 1);
        state.players[0].pond.push_back({oldDiscard, false, true});
        state.players[0].discardHistory.push_back({oldDiscard, false, true});
        state.players[0].discardedTypes.push_back(3);
        Game game(state);
        check(!game.isFuriten(0));
        check(game.state().choice &&
              game.state().choice->options == std::vector<std::string>{"kinue:bet"});
        game.apply({Action::Choose, 0, {}, {}, "kinue:bet"});
        check(game.state().kinueBetPlaced[0] && game.state().cardBetPot == 1000 &&
              game.state().players[0].score == 24000);
        check(!game.isFuriten(0));
        game.apply({Action::Draw, 0, {}});
        check(tileType(*game.state().players[0].hand.drawn) == 3 && game.canTsumo(0));
        game.apply({Action::Win, 0, game.state().players[0].hand.drawn});
        check(game.state().wins[0].score.jokerIdentity == 31);

        GameState lockState = dealt({waitOnWhite, range(13), range(13), range(13)}, 6);
        lockState.activeCards[0] = atagoKinueCard;
        reserve(lockState, 0, 3);
        Game locked(lockState);
        locked.apply({Action::Choose, 0, {}, {}, "kinue:bet"});
        locked.apply({Action::Draw, 0, {}});
        check(!locked.canTsumo(0));
        rejects([&] { locked.apply({Action::Discard, 0,
                                   locked.state().players[0].hand.concealed[0]}); });
        rejects([&] {
            GameState copy = locked.state();
            swapTiles(copy, {TileZone::ConcealedHand, 0, 0}, {TileZone::LiveWall, 0});
        });
        locked.apply({Action::Discard, 0, locked.state().players[0].hand.drawn});
    }

    void kinueRiichiStyleAnkan() {
        const std::array<int, 13> kanWait =
            {0, 0, 0, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
        GameState state = dealt({kanWait, range(13), range(13), range(13)}, 0);
        state.activeCards[0] = atagoKinueCard;
        reserve(state, 0, 3);
        Game game(state);
        game.apply({Action::Choose, 0, {}, {}, "kinue:bet"});
        game.apply({Action::Draw, 0, {}});
        std::vector<Command> kans = game.legalKans(0);
        check(kans.size() == 1 && kans[0].action == Action::Ankan &&
              kans[0].tile == game.state().players[0].hand.drawn);
        game.apply(kans[0]);
        passReactions(game);
        check(game.state().kinueBetPlaced[0] && game.state().phase == Phase::Draw);
        game.apply({Action::Draw, 0, {}});
        check(game.state().players[0].hand.drawn.has_value());
    }

    void replacementDrawTakesPriority() {
        const std::array<int, 13> kanWait =
            {0, 0, 0, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
        GameState state = dealt({kanWait, range(13), range(13), range(13)}, 0);
        state.activeCards[2] = atagoKinueCard;
        while (state.wall.live().size() > 2) {
            state.setAside.push_back(
                {state.wall.takeLive(state.wall.live().size() - 1), 3, false});
        }
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        std::vector<Command> kans = game.legalKans(0);
        check(!kans.empty());
        game.apply(kans.front());
        passReactions(game);
        check(game.state().setAside.size() == state.setAside.size());
        check(game.state().phase == Phase::Draw && game.state().pendingReplacement);
        game.apply({Action::Draw, 0, {}});
        check(game.state().players[0].hand.drawn.has_value());
    }

    void yuanInterpretationAndPayments() {
        GameState state = dealt({yuanWait, range(14), range(14), range(14)}, 13);
        state.openingInterrupted = true;
        state.activeCards[0] = iwadateYuanCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        check(game.canTsumo(0));
        WinContext context;
        context.winner = 0;
        context.source = 0;
        context.tsumo = true;
        context.winningTile = game.state().players[0].hand.drawn;
        context.riichi = true;
        context.ippatsu = true;
        context.yuanInterpretationAllowed = true;
        context.doraIndicators.push_back(12);
        context.uraIndicators.push_back(48); // 4p indicator: both 5p count.
        ScoreResult withUra = ScoringPolicy{}.score(game.state().players[0].hand, context);
        check(withUra.yuanChunAsFive && withUra.redHan == 2 &&
              withUra.uraHan == 2 && withUra.yuanBonusItems == 6);
        game.apply({Action::Win, 0, game.state().players[0].hand.drawn});
        const WinOutcome& win = game.state().wins[0];
        check(win.score.yuanChunAsFive && win.score.redHan == 2 &&
              win.score.yuanBonusItems == 3);
        for (int payer = 1; payer < 4; ++payer) {
            check(paidBy(win, payer) >= 3000);
            check(std::count_if(win.payments.begin(), win.payments.end(),
                                [&](const Payment& payment) {
                                    return payment.from == payer &&
                                           payment.points == 3000;
                                }) >= 1);
        }

        GameState ordinary = state;
        ordinary.mode = GameMode::Ordinary;
        ordinary.activeCards[0].reset();
        Game noCard(ordinary);
        noCard.apply({Action::Draw, 0, {}});
        check(!noCard.canTsumo(0));
    }
}

int main() {
    try {
        kinueCollectsOnCall();
        kinueBetGuaranteeAndLock();
        kinueRiichiStyleAnkan();
        replacementDrawTakesPriority();
        yuanInterpretationAndPayments();
        std::cout << "Kinue and Yuan tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
