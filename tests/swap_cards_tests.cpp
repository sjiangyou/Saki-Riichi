#include "Game.h"
#include "TileSwap.h"
#include <algorithm>
#include <array>
#include <iostream>
#include <numeric>
#include <source_location>
#include <stdexcept>

using namespace riichi;

namespace {
    void check(bool condition, std::source_location location = std::source_location::current()) {
        if (!condition) {
            throw std::runtime_error("Swap card test failed at line " +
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

    void addPondTile(GameState& state, int owner, int type, bool faceUp = true) {
        const std::vector<TileId>& live = state.wall.live();
        std::vector<TileId>::const_iterator found =
            std::find_if(live.begin(), live.end(),
                         [&](TileId tile) { return tileType(tile) == type; });
        check(found != live.end());
        TileId tile = state.wall.takeLive(static_cast<size_t>(found - live.begin()));
        state.players[owner].pond.push_back({tile, false, faceUp});
        state.players[owner].discardHistory.push_back({tile, false, faceUp});
        state.players[owner].discardedTypes.push_back(type);
        rebuildFuritenTiles(state);
    }

    void makeTriplet(GameState& state, int owner, int type) {
        Hand& hand = state.players[owner].hand;
        std::vector<TileId> tiles;
        for (std::vector<TileId>::iterator tile = hand.concealed.begin();
             tile != hand.concealed.end() && tiles.size() < 3;) {
            if (tileType(*tile) == type) {
                tiles.push_back(*tile);
                tile = hand.concealed.erase(tile);
            } else {
                ++tile;
            }
        }
        check(tiles.size() == 3);
        hand.melds.push_back({MeldKind::Triplet, tiles, false, {}, {}});
    }

    std::optional<Command> findAction(const std::vector<Command>& commands, Action action) {
        std::vector<Command>::const_iterator found =
            std::find_if(commands.begin(), commands.end(),
                         [&](const Command& command) { return command.action == action; });
        return found == commands.end() ? std::nullopt : std::optional<Command>(*found);
    }

    void choose(Game& game, int player, const std::string& option) {
        check(game.state().phase == Phase::Choice);
        check(game.state().choice->player == player);
        check(std::find(game.state().choice->options.begin(),
                        game.state().choice->options.end(), option) !=
              game.state().choice->options.end());
        game.apply({Action::Choose, player, {}, {}, option});
    }

    Game yumiCall(bool nodoka = false, bool fujita = false,
                  bool suppressed = false) {
        std::array<int, 13> yumiHand =
            {27, 27, 27, 3, 3, 0, 1, 2, 9, 10, 11, 18, 19};
        std::array<int, 13> targetHand =
            {28, 28, 28, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22};
        GameState state = dealt({range(0), yumiHand, targetHand, range(13)}, 3);
        makeTriplet(state, 1, 27);
        makeTriplet(state, 2, 28);
        addPondTile(state, 0, 8);
        addPondTile(state, 1, 8);
        state.activeCards[1] = kajikiYumiCard;
        if (nodoka) {
            state.activeCards[2] = haramuraNodokaCard;
        } else if (fujita) {
            state.activeCards[2] = fujitaYasukoCard;
            state.players[1].score = 26000;
        }
        if (suppressed) {
            state.activeCards[3] = meganDavinCard;
            state.duel = DuelState{3, 1};
            state.duelDecided[3] = true;
        }
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId offered = *game.state().players[0].hand.drawn;
        game.apply({Action::Discard, 0, offered});
        std::optional<Command> pon = findAction(game.legalReactions(1), Action::Pon);
        check(pon.has_value());
        game.apply(*pon);
        game.apply({Action::Pass, 2, {}});
        game.apply({Action::Pass, 3, {}});
        if (!suppressed) {
            check(game.state().phase == Phase::Choice);
            check(game.state().offTurnEvent->kind == OffTurnEventKind::CallResolved);
        }
        return game;
    }

    Game acceptedRiichi(int fujitaScore) {
        std::array<int, 13> tenpai =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 3};
        GameState state = dealt({tenpai, range(13), range(13), range(13)}, 3);
        addPondTile(state, 0, 8);
        state.activeCards[1] = fujitaYasukoCard;
        state.players[1].score = fujitaScore;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId discard = *game.state().players[0].hand.drawn;
        std::vector<TileId> legal = game.legalRiichiDiscards(0);
        check(std::find(legal.begin(), legal.end(), discard) != legal.end());
        game.apply({Action::Riichi, 0, discard});
        for (int player = 1; player < 4; ++player) {
            game.apply({Action::Pass, player, {}});
        }
        check(game.state().players[0].score == 24000);
        check(game.state().riichiPot == 1000);
        return game;
    }
}

int main() {
    try {
        Game paired = yumiCall(false, true);
        TileId oldPond = paired.state().players[0].pond[0].tile;
        check(paired.state().players[1].hand.melds.size() == 2);
        choose(paired, 1, "yumi:1:2:0:0:0");
        check(paired.state().players[0].pond[0].tile == oldPond);
        check(!paired.state().players[0].pond[0].faceUp);
        check(paired.state().players[1].hand.melds[1].tiles.front() / 4 == 28);
        check(paired.state().players[2].hand.melds[0].tiles.front() / 4 == 3);
        check(std::find(paired.state().players[0].furitenTiles.begin(),
                        paired.state().players[0].furitenTiles.end(), oldPond) ==
              paired.state().players[0].furitenTiles.end());
        check(paired.state().phase == Phase::Choice &&
              paired.state().offTurnEvent->kind == OffTurnEventKind::CallResolved &&
              paired.state().choice->player == 2);
        paired.apply({Action::Pass, 2, {}});
        check(paired.state().phase == Phase::Choice &&
              paired.state().offTurnEvent->kind == OffTurnEventKind::PondTileFlipped &&
              paired.state().offTurnEvent->actor == 1 &&
              paired.state().choice->player == 2);
        std::string fujitaOption = paired.state().choice->options.front();
        check(fujitaOption.starts_with("fujita:"));
        TileId fujitaPond = paired.state().players[1].pond[0].tile;
        choose(paired, 2, fujitaOption);
        check(paired.state().players[1].pond[0].tile != fujitaPond);
        check(paired.state().phase == Phase::Discard);

        Game blocked = yumiCall(true);
        check(std::all_of(blocked.state().choice->options.begin(),
                          blocked.state().choice->options.end(),
                          [](const std::string& option) {
                              return option.ends_with(":-1:-1");
                          }));
        choose(blocked, 1, "yumi:1:2:0:-1:-1");
        check(blocked.state().players[1].hand.melds[1].tiles.front() / 4 == 28);
        check(blocked.state().players[0].pond[0].faceUp);

        Game naruka = yumiCall();
        GameState narukaState = naruka.state();
        narukaState.activeCards[2] = motouchiNarukaCard;
        naruka = naruka.withState(narukaState);
        choose(naruka, 1, "yumi:1:2:0:0:0");
        check(!naruka.state().players[0].pond[0].faceUp &&
              naruka.state().phase != Phase::Prevention);

        Game own = yumiCall();
        choose(own, 1, "yumi:0:1:1:0:0");
        check(own.state().players[1].hand.melds[0].tiles.front() / 4 == 3 &&
              own.state().players[1].hand.melds[1].tiles.front() / 4 == 27);
        check(!own.state().players[0].pond[0].faceUp);

        Game illegal = yumiCall();
        GameState illegalState = illegal.state();
        Meld& pair = illegalState.players[2].hand.melds[0];
        TileId returned = pair.tiles.back();
        pair.tiles.pop_back();
        pair.kind = MeldKind::Pair;
        illegalState.players[2].hand.concealed.push_back(returned);
        illegalState.activeCards[2] = kakuraKurumiCard;
        illegal = illegal.withState(illegalState);
        choose(illegal, 1, "yumi:1:2:0:0:0");
        check(!illegal.state().meldLegal[1]);

        Game suppressed = yumiCall(false, false, true);
        check(suppressed.state().phase == Phase::Discard);
        check(suppressed.state().players[1].hand.melds.size() == 2);

        GameState faceDown = blocked.state();
        faceDown.players[0].pond[0].faceUp = false;
        rebuildFuritenTiles(faceDown);
        rejects([&] {
            swapTiles(faceDown, {TileZone::ConcealedHand, 0, 1},
                      {TileZone::Pond, 0, 0});
        });

        GameState scoringState{1};
        scoringState.mode = GameMode::Saki;
        scoringState.activeCards[0] = kajikiYumiCard;
        std::array<int, 34> copies{};
        for (int type : {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 4, 4}) {
            scoringState.players[0].hand.concealed.push_back(
                static_cast<TileId>(4 * type + copies[type]++));
        }
        WinContext context;
        context.winner = 0;
        context.source = 1;
        context.dealer = 0;
        context.seatWind = 27;
        context.roundWind = 27;
        context.winningTile = scoringState.players[0].hand.concealed.back();
        ScoringPolicy scoring;
        ScoreResult base = scoring.score(scoringState, context);
        scoringState.players[1].pond.push_back({100, false, false});
        scoringState.players[2].pond.push_back({104, false, false});
        scoringState.players[0].pond.push_back({108, false, false});
        ScoreResult bonus = scoring.score(scoringState, context);
        check(bonus.abilityHan == base.abilityHan + 1);
        scoringState.players[2].pond[0].faceUp = true;
        check(scoring.score(scoringState, context).abilityHan == base.abilityHan);

        Game noRiichiTrigger = acceptedRiichi(24500);
        check(noRiichiTrigger.state().phase != Phase::Choice);
        Game riichiTrigger = acceptedRiichi(23000);
        check(riichiTrigger.state().phase == Phase::Choice);
        check(riichiTrigger.state().offTurnEvent->kind ==
              OffTurnEventKind::RiichiAccepted);
        check(riichiTrigger.state().choice->player == 1);
        check(riichiTrigger.state().choice->options.front().starts_with("fujita:"));
        TileId riichiPond = riichiTrigger.state().players[0].pond[0].tile;
        choose(riichiTrigger, 1, riichiTrigger.state().choice->options.front());
        check(riichiTrigger.state().players[0].pond[0].tile != riichiPond);

        GameState faceDownEvent =
            dealt({range(0), range(13), range(13), range(13)}, 3);
        addPondTile(faceDownEvent, 0, 8);
        faceDownEvent.activeCards[0] = sawamuraTomokiCard;
        faceDownEvent.activeCards[1] = fujitaYasukoCard;
        faceDownEvent.players[0].score = 26000;
        Game faceDownTrigger(faceDownEvent);
        faceDownTrigger.apply({Action::Draw, 0, {}});
        faceDownTrigger.apply({Action::DiscardFaceDown, 0,
                               faceDownTrigger.state().players[0].hand.drawn});
        check(faceDownTrigger.state().phase == Phase::Choice &&
              faceDownTrigger.state().offTurnEvent->kind == OffTurnEventKind::Discard &&
              faceDownTrigger.state().offTurnEvent->faceDown &&
              faceDownTrigger.state().choice->player == 1);
        check(std::all_of(faceDownTrigger.state().choice->options.begin(),
                          faceDownTrigger.state().choice->options.end(),
                          [](const std::string& option) {
                              return option.ends_with(":0");
                          }));
        GameState suppressedFujita = faceDownEvent;
        suppressedFujita.activeCards[2] = meganDavinCard;
        suppressedFujita.duel = DuelState{2, 1};
        suppressedFujita.duelDecided[2] = true;
        Game noFujita(suppressedFujita);
        noFujita.apply({Action::Draw, 0, {}});
        noFujita.apply({Action::DiscardFaceDown, 0,
                        noFujita.state().players[0].hand.drawn});
        check(noFujita.state().phase == Phase::Reaction);

        GameState extraEvent =
            dealt({range(0), range(13), range(13), range(13)}, 1);
        addPondTile(extraEvent, 0, 8);
        extraEvent.activeCards[0] = takimiHaruCard;
        extraEvent.activeCards[1] = fujitaYasukoCard;
        extraEvent.players[0].score = 26000;
        Game extraTrigger(extraEvent);
        extraTrigger.apply({Action::Draw, 0, {}});
        extraTrigger.apply({Action::Discard, 0,
                            extraTrigger.state().players[0].hand.drawn});
        for (int player = 1; player < 4; ++player) {
            extraTrigger.apply({Action::Pass, player, {}});
        }
        check(extraTrigger.state().phase == Phase::Choice &&
              extraTrigger.state().offTurnEvent->kind ==
                  OffTurnEventKind::ExtraTurnStarted &&
              extraTrigger.state().choice->player == 1);

        std::cout << "swap_cards_tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
