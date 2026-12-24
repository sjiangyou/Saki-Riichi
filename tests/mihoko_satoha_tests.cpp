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
            throw std::runtime_error("Mihoko/Satoha test failed at line " +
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

    size_t liveIndex(const GameState& state, int type) {
        const std::vector<TileId>& live = state.wall.live();
        std::vector<TileId>::const_iterator found =
            std::find_if(live.begin(), live.end(), [&](TileId tile) {
                return tileType(tile) == type;
            });
        check(found != live.end());
        return static_cast<size_t>(found - live.begin());
    }

    void addPond(GameState& state, int owner, int type) {
        TileId tile = state.wall.takeLive(liveIndex(state, type));
        state.players[owner].pond.push_back({tile, false, true});
        state.players[owner].discardHistory.push_back({tile, false, true});
        state.players[owner].discardedTypes.push_back(type);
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

    void mihokoPrivateTargets() {
        GameState state = dealt({range(13), range(0), range(13), range(0)}, 26);
        state.activeCards[0] = fukujiMihokoCard;
        state.activeCards[1] = shirouzuMairuCard;
        state.mairuFaceDown[1] = true;
        state.mairuHiddenTiles[1] = state.players[1].hand.concealed;
        Game game(state);
        check(game.state().choice && game.state().choice->player == 0);
        check(std::find(game.state().choice->options.begin(),
                        game.state().choice->options.end(), "mihoko:6:1:0") !=
              game.state().choice->options.end());
        check(std::none_of(game.state().choice->options.begin(),
                           game.state().choice->options.end(),
                           [](const std::string& option) {
                               return option == "mihoko:6:2:0";
                           }));
        game.apply({Action::Choose, 0, {}, {}, "mihoko:6:1:0"});
        check(viewFor(game.state(), 0).seats[1].hand[0].face.has_value());
        check(!viewFor(game.state(), 2).seats[1].hand[0].face.has_value());
        check(!viewFor(game.state(), 1).seats[1].hand[0].face.has_value());

        Game wall(state);
        TileId peeked = wall.state().wall.live().front();
        wall.apply({Action::Choose, 0, {}, {}, "mihoko:0:0:0"});
        check(wall.state().wall.live().front() == peeked);
        check(viewFor(wall.state(), 0).knownWallTiles.front().tile.type == tileType(peeked));
        check(viewFor(wall.state(), 2).knownWallTiles.empty());
    }

    void mihokoReactionAndSnapshot() {
        GameState state = dealt({range(13), range(0), range(13), range(0)}, 26);
        state.activeCards[0] = fukujiMihokoCard;
        state.currentPlayer = 3;
        Game game(state);
        game.apply({Action::Draw, 3, {}});
        game.apply({Action::Discard, 3, game.state().players[3].hand.drawn});
        check(game.state().choice && game.state().choice->player == 0 &&
              game.state().choice->point == TimingPoint::AfterDiscard);
        game.apply({Action::Choose, 0, {}, {}, "mihoko:0:0:0"});
        passReactions(game);
        check(game.state().currentPlayer == 0 && game.state().phase == Phase::Draw);
        game.apply({Action::Draw, 0, {}});
        check(game.state().phase == Phase::Discard);

        state.currentPlayer = 0;
        state.players[0].score = 1000;
        Game last(state);
        last.apply({Action::Choose, 0, {}, {}, "mihoko:0:0:0"});
        check(last.state().choice && last.state().choice->options ==
              std::vector<std::string>{"mihoko:look-hands"});
        last.apply({Action::Choose, 0, {}, {}, "mihoko:look-hands"});
        check(viewFor(last.state(), 0).seats[1].hand[0].face.has_value());
        check(!viewFor(last.state(), 2).seats[1].hand[0].face.has_value());
        GameState later = last.state();
        swapTiles(later, {TileZone::ConcealedHand, 0, 1}, {TileZone::LiveWall, 1});
        check(!viewFor(later, 0).seats[1].hand[0].face.has_value());
    }

    void mihokoFaceDownDiscard() {
        GameState state = dealt({range(13), range(0), range(13), range(0)}, 26);
        state.activeCards[0] = fukujiMihokoCard;
        addPond(state, 0, 27);
        addPond(state, 1, 27);
        Game game(state);
        game.apply({Action::Pass, 0, {}});
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Pass, 0, {}});
        game.apply({Action::DiscardFaceDown, 0, game.state().players[0].hand.drawn});
        check(!game.state().players[0].pond.back().faceUp);

        state.players[1].pond.back().faceUp = false;
        Game blocked(state);
        blocked.apply({Action::Pass, 0, {}});
        blocked.apply({Action::Draw, 0, {}});
        blocked.apply({Action::Pass, 0, {}});
        rejects([&] {
            blocked.apply({Action::DiscardFaceDown, 0,
                           blocked.state().players[0].hand.drawn});
        });
    }

    void satohaFaceDownSwapAndPrevention() {
        GameState state = dealt({range(13), range(0), range(13), range(0)}, 26);
        state.activeCards[0] = tsujigaitoSatohaCard;
        state.activeCards[1] = sawamuraTomokiCard;
        state.currentPlayer = 1;
        Game game(state);
        game.apply({Action::Draw, 1, {}});
        game.apply({Action::DiscardFaceDown, 1, game.state().players[1].hand.drawn});
        check(game.state().choice && game.state().offTurnEvent &&
              game.state().offTurnEvent->kind == OffTurnEventKind::Discard);
        check(game.state().choice->options.front() == "satoha:0");
        TileId peeked = game.state().wall.live().front();
        check(viewFor(game.state(), 0).knownWallTiles.front().tile.type == tileType(peeked));
        check(viewFor(game.state(), 2).knownWallTiles.empty());
        TileId outgoing = game.state().players[0].hand.concealed[0];
        game.apply({Action::Choose, 0, {}, {}, "satoha:0"});
        check(game.state().players[0].hand.concealed[0] == peeked);
        check(game.state().wall.live().front() == outgoing);
        check(viewFor(game.state(), 0).knownWallTiles.front().tile.type == tileType(outgoing));
        check(viewFor(game.state(), 2).knownWallTiles.empty());

        state.activeCards[2] = motouchiNarukaCard;
        Game prevented(state);
        prevented.apply({Action::Draw, 1, {}});
        prevented.apply({Action::DiscardFaceDown, 1,
                         prevented.state().players[1].hand.drawn});
        check(prevented.state().phase == Phase::Prevention);
        prevented.apply({Action::Pass, 2, {}});
        prevented.apply({Action::Choose, 0, {}, {}, "satoha:0"});
        check(prevented.state().phase == Phase::Prevention);
        prevented.apply({Action::Prevent, 2, {}});
        check(prevented.state().wall.live().front() == peeked);
        check(prevented.state().cardBetPot == 1000);
    }

    void satohaIppatsuPayment() {
        GameState state = dealt({waitOnWhite, range(0), range(13), range(0)}, 31);
        state.activeCards[0] = tsujigaitoSatohaCard;
        state.honbaCount = 1;
        state.players[1].ippatsu = true;
        Game threatened(state);
        threatened.apply({Action::Draw, 0, {}});
        threatened.apply({Action::Win, 0, threatened.state().players[0].hand.drawn});

        state.players[1].ippatsu = false;
        Game ordinary(state);
        ordinary.apply({Action::Draw, 0, {}});
        ordinary.apply({Action::Win, 0, ordinary.state().players[0].hand.drawn});
        for (int payer = 1; payer < 4; ++payer) {
            check(paidBy(threatened.state().wins[0], payer) ==
                  2 * paidBy(ordinary.state().wins[0], payer));
        }
    }

    void satohaRiichiAndChiiEvents() {
        GameState riichiState = dealt({range(13), waitOnWhite, range(13), range(0)}, 31);
        riichiState.activeCards[0] = tsujigaitoSatohaCard;
        riichiState.currentPlayer = 1;
        Game riichi(riichiState);
        riichi.apply({Action::Draw, 1, {}});
        riichi.apply({Action::Riichi, 1, riichi.state().players[1].hand.drawn});
        check(riichi.state().choice && riichi.state().offTurnEvent &&
              riichi.state().offTurnEvent->kind == OffTurnEventKind::RiichiDeclared &&
              riichi.state().choice->options.front() == "satoha:0");

        const std::array<int, 13> caller =
            {4, 5, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23};
        GameState chiiState = dealt({range(0), caller, range(13), range(13)}, 3);
        chiiState.activeCards[2] = tsujigaitoSatohaCard;
        Game chii(chiiState);
        chii.apply({Action::Draw, 0, {}});
        chii.apply({Action::Discard, 0, chii.state().players[0].hand.drawn});
        std::vector<Command> options = chii.legalReactions(1);
        std::vector<Command>::const_iterator call =
            std::find_if(options.begin(), options.end(), [](const Command& command) {
                return command.action == Action::Chii &&
                       command.consumed.size() == 2 &&
                       tileType(command.consumed[0]) == 4 &&
                       tileType(command.consumed[1]) == 5;
            });
        check(call != options.end());
        chii.apply(*call);
        passReactions(chii);
        check(chii.state().choice && chii.state().offTurnEvent &&
              chii.state().offTurnEvent->kind == OffTurnEventKind::CallResolved &&
              chii.state().choice->player == 2 &&
              chii.state().choice->options.front() == "satoha:0");
    }

    void satohaExtraTurnAndSeparateTriggers() {
        GameState extraState = dealt({range(13), range(0), range(13), range(0)}, 26);
        extraState.activeCards[0] = tsujigaitoSatohaCard;
        extraState.activeCards[1] = aislinnWishartCard;
        extraState.currentPlayer = 1;
        extraState.dealer = 1;
        extraState.startingScore = 30000;
        Game extra(extraState);
        extra.apply({Action::Draw, 1, {}});
        extra.apply({Action::Discard, 1, extra.state().players[1].hand.drawn});
        passReactions(extra);
        check(extra.state().choice && extra.state().offTurnEvent &&
              extra.state().offTurnEvent->kind == OffTurnEventKind::ExtraTurnStarted &&
              extra.state().choice->options.front() == "satoha:0");

        GameState doubleState = dealt({range(13), waitOnWhite, range(13), range(0)}, 31);
        doubleState.activeCards[0] = tsujigaitoSatohaCard;
        doubleState.activeCards[1] = toyoukoMomokoCard;
        doubleState.currentPlayer = 1;
        for (int index = 0; index < 12; ++index) {
            size_t last = doubleState.wall.live().size() - 1;
            TileId tile = doubleState.wall.takeLive(last);
            doubleState.players[1].pond.push_back({tile, false, true});
            doubleState.players[1].discardHistory.push_back({tile, false, true});
            doubleState.players[1].discardedTypes.push_back(tileType(tile));
        }
        Game doubleTrigger(doubleState);
        doubleTrigger.apply({Action::Draw, 1, {}});
        doubleTrigger.apply({Action::Riichi, 1,
                             doubleTrigger.state().players[1].hand.drawn});
        check(doubleTrigger.state().choice && doubleTrigger.state().offTurnEvent &&
              doubleTrigger.state().offTurnEvent->kind == OffTurnEventKind::Discard &&
              doubleTrigger.state().offTurnEvent->faceDown);
        check(doubleTrigger.state().choice->options.front() == "satoha:0");
        doubleTrigger.apply({Action::Pass, 0, {}});
        check(doubleTrigger.state().choice && doubleTrigger.state().offTurnEvent &&
              doubleTrigger.state().offTurnEvent->kind == OffTurnEventKind::RiichiDeclared &&
              doubleTrigger.state().choice->options.front() == "satoha:0");
    }
}

int main() {
    try {
        mihokoPrivateTargets();
        mihokoReactionAndSnapshot();
        mihokoFaceDownDiscard();
        satohaFaceDownSwapAndPrevention();
        satohaIppatsuPayment();
        satohaRiichiAndChiiEvents();
        satohaExtraTurnAndSeparateTriggers();
        std::cout << "Mihoko and Satoha tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
