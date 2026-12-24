#include "Game.h"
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
            throw std::runtime_error("Presentation card test failed at line " +
                                     std::to_string(location.line()));
        }
    }

    GameState readyHand() {
        const std::array<int, 13> winner =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
        std::array<int, 13> first{};
        std::array<int, 13> second{};
        std::iota(first.begin(), first.end(), 0);
        std::iota(second.begin(), second.end(), 13);
        std::array<std::array<int, 13>, 4> hands = {winner, first, second, first};
        std::array<int, 34> copies{};
        std::vector<TileId> order;
        for (int index = 0; index < 13; ++index) {
            for (int player = 0; player < 4; ++player) {
                int type = hands[player][index];
                order.push_back(static_cast<TileId>(4 * type + copies[type]++));
            }
        }
        order.push_back(static_cast<TileId>(4 * 31 + copies[31]++));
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

    void testKomakiRevealAndTurn() {
        GameState state = readyHand();
        state.activeCards[0] = jindaiKomakiCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Discard, 0, game.state().players[0].hand.drawn});
        check(game.state().phase == Phase::Choice);
        check(game.state().choice->options == std::vector<std::string>{"komaki:reveal"});
        game.apply({Action::Choose, 0, {}, {}, "komaki:reveal"});
        check(game.state().komakiRevealed[0]);
        GameView publicView = viewFor(game.state(), 1);
        for (const TileView& tile : publicView.seats[0].hand) {
            check(tile.face.has_value());
        }
        passReactions(game);
        check(game.state().currentPlayer == 0 && game.state().turnIsExtra);
        game.apply({Action::Draw, 0, {}});
        check(viewFor(game.state(), 1).seats[0].hand.back().face.has_value());
        game.apply({Action::Discard, 0, game.state().players[0].hand.drawn});
        passReactions(game);
        check(game.state().currentPlayer == 1);
    }

    void testKomakiScoring() {
        GameState base = readyHand();
        base.openingInterrupted = true;
        Game normal(base);
        normal.apply({Action::Draw, 0, {}});
        normal.apply({Action::Win, 0, normal.state().players[0].hand.drawn});
        int ordinaryGain = normal.state().players[0].score - 25000;
        base.activeCards[0] = jindaiKomakiCard;
        base.komakiRevealed[0] = true;
        for (int viewer = 0; viewer < 4; ++viewer) {
            revealHandTo(base, 0, viewer);
        }
        Game komaki(base);
        komaki.apply({Action::Draw, 0, {}});
        komaki.apply({Action::Win, 0, komaki.state().players[0].hand.drawn});
        check(komaki.state().players[0].score - 25000 == 2 * ordinaryGain);

        base.players[0].riichi = true;
        base.players[0].ippatsu = true;
        Game riichi(base);
        riichi.apply({Action::Draw, 0, {}});
        riichi.apply({Action::Win, 0, riichi.state().players[0].hand.drawn});
        const std::vector<Yaku>& yaku = riichi.state().wins[0].score.yaku;
        check(std::any_of(yaku.begin(), yaku.end(), [](const Yaku& entry) {
            return entry.name == "riichi" && entry.han == 2;
        }));
        check(std::any_of(yaku.begin(), yaku.end(), [](const Yaku& entry) {
            return entry.name == "ippatsu" && entry.han == 2;
        }));
        base.players[0].doubleRiichi = true;
        Game doubleRiichi(base);
        doubleRiichi.apply({Action::Draw, 0, {}});
        doubleRiichi.apply({Action::Win, 0, doubleRiichi.state().players[0].hand.drawn});
        const std::vector<Yaku>& doubleYaku = doubleRiichi.state().wins[0].score.yaku;
        check(std::any_of(doubleYaku.begin(), doubleYaku.end(), [](const Yaku& entry) {
            return entry.name == "double riichi" && entry.han == 4;
        }));
    }

    void testMomokoClosedWin() {
        GameState state = readyHand();
        state.openingInterrupted = true;
        state.activeCards[0] = toyoukoMomokoCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        game.apply({Action::Win, 0, game.state().players[0].hand.drawn});
        check(std::any_of(game.state().wins[0].score.yaku.begin(),
                          game.state().wins[0].score.yaku.end(),
                          [](const Yaku& entry) { return entry.name == "riichi"; }));
        check(!viewFor(game.state(), 1).uraIndicators.empty());
        state.activeCards[1] = takakamoShizunoCard;
        Game blocked(state);
        blocked.apply({Action::Draw, 0, {}});
        blocked.apply({Action::Win, 0, blocked.state().players[0].hand.drawn});
        check(viewFor(blocked.state(), 1).uraIndicators.empty());
    }

    void testMomokoDiscardRows() {
        GameState state = readyHand();
        state.activeCards[0] = toyoukoMomokoCard;
        for (int index = 0; index < 12; ++index) {
            TileId tile = state.wall.draw();
            state.players[0].pond.push_back({tile, false, true});
            state.players[0].discardHistory.push_back({tile, false, true});
            state.players[0].discardedTypes.push_back(tileType(tile));
            if (index == 5) {
                state.players[0].pond[3].faceUp = false;
                state.players[0].discardHistory[3].faceUp = false;
                GameView oneRow = viewFor(state, 1);
                check(oneRow.seats[0].pond.size() == 6);
                check(oneRow.seats[0].pond[3].faceDown);
            }
        }
        GameState fullState = state;
        Game fullRows(state);
        fullRows.apply({Action::Draw, 0, {}});
        fullRows.apply({Action::Discard, 0, fullRows.state().players[0].hand.drawn});
        check(!fullRows.state().players[0].pond.back().faceUp);

        TileId called = state.players[0].pond.back().tile;
        state.players[0].pond.pop_back();
        state.setAside.push_back({called, 1});
        state.players[0].discardHistory.back().claimed = true;
        Game repacked(state);
        repacked.apply({Action::Draw, 0, {}});
        repacked.apply({Action::Discard, 0, repacked.state().players[0].hand.drawn});
        check(repacked.state().players[0].pond.back().faceUp);

        fullState.activeCards[1] = haramuraNodokaCard;
        Game nodoka(fullState);
        nodoka.apply({Action::Draw, 0, {}});
        nodoka.apply({Action::Discard, 0, nodoka.state().players[0].hand.drawn});
        check(nodoka.state().players[0].pond.back().faceUp);

        fullState.activeCards[1] = motouchiNarukaCard;
        Game prevented(fullState);
        prevented.apply({Action::Draw, 0, {}});
        prevented.apply({Action::Discard, 0, prevented.state().players[0].hand.drawn});
        check(prevented.state().phase == Phase::Prevention);
        prevented.apply({Action::Prevent, 1, {}});
        check(prevented.state().players[0].pond.back().faceUp);
        check(prevented.state().cardBetPot == 1000);

        Game allowed(fullState);
        allowed.apply({Action::Draw, 0, {}});
        allowed.apply({Action::Discard, 0, allowed.state().players[0].hand.drawn});
        allowed.apply({Action::Pass, 1, {}});
        check(!allowed.state().players[0].pond.back().faceUp);

        Game riichi(fullState);
        riichi.apply({Action::Draw, 0, {}});
        TileId declarationTile = *riichi.state().players[0].hand.drawn;
        std::vector<TileId> riichiChoices = riichi.legalRiichiDiscards(0);
        check(std::find(riichiChoices.begin(), riichiChoices.end(), declarationTile) !=
              riichiChoices.end());
        riichi.apply({Action::Riichi, 0, declarationTile});
        check(riichi.state().phase == Phase::Prevention);
        riichi.apply({Action::Prevent, 1, {}});
        check(riichi.state().players[0].pond.back().faceUp);
        check(riichi.state().reaction->pendingRiichi);
    }
}

int main() {
    try {
        testKomakiRevealAndTurn();
        testKomakiScoring();
        testMomokoClosedWin();
        testMomokoDiscardRows();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
