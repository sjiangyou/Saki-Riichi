#include "Match.h"
#include "TileSwap.h"
#include "View.h"
#include <array>
#include <iostream>
#include <numeric>
#include <source_location>

using namespace riichi;

void check(bool condition, std::source_location location = std::source_location::current()) {
    if (!condition) {
        throw std::runtime_error("Round check failed at line " + std::to_string(location.line()));
    }
}

template <class Function> void rejects(Function function) {
    bool rejected = false;
    try {
        function();
    } catch (const std::exception&) {
        rejected = true;
    }
    check(rejected);
}

const std::array<int, 13> ordinaryWinner = {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
const std::array<int, 13> secondWinner = {3, 4, 5, 12, 13, 14, 21, 22, 23, 32, 32, 32, 31};
const std::array<int, 13> thirdWinner = {5, 6, 7, 14, 15, 16, 23, 24, 25, 28, 28, 28, 31};
const std::array<int, 13> noYaku = {0, 1, 2, 3, 4, 5, 15, 16, 17, 19, 20, 21, 31};
const std::array<int, 13> twoSidedWait = {9, 10, 11, 18, 19, 20, 27, 27, 27, 31, 31, 3, 4};

GameState fixture(const std::array<std::array<int, 13>, 4>& hands, int firstDraw,
                  int replacementType = -1, int fourthDrawType = -1,
                  std::array<int, 3> nextDrawTypes = {-1, -1, -1}) {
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
    // An 8-man indicator points to 9-man, absent from the scoring fixtures.
    for (size_t index = 53; index < order.size(); ++index) {
        if (tileType(order[index]) == 7) {
            std::swap(order[index], order[126]);
            break;
        }
    }
    if (replacementType >= 0) {
        bool found = false;
        for (size_t index = 53; index < order.size(); ++index) {
            if (tileType(order[index]) == replacementType) {
                std::swap(order[index], order[122]);
                found = true;
                break;
            }
        }
        check(found);
    }
    if (fourthDrawType >= 0) {
        bool found = false;
        for (size_t index = 56; index < 122; ++index) {
            if (tileType(order[index]) == fourthDrawType) {
                std::swap(order[index], order[56]);
                found = true;
                break;
            }
        }
        check(found);
    }
    for (size_t offset = 0; offset < nextDrawTypes.size(); ++offset) {
        if (nextDrawTypes[offset] < 0) {
            continue;
        }
        bool found = false;
        for (size_t index = 53 + offset; index < 122; ++index) {
            if (tileType(order[index]) == nextDrawTypes[offset]) {
                std::swap(order[index], order[53 + offset]);
                found = true;
                break;
            }
        }
        check(found);
    }
    GameState state{Wall(order)};
    for (int index = 0; index < 13; ++index) {
        for (Player& player : state.players) {
            player.hand.concealed.push_back(state.wall.draw());
        }
    }
    Game::validateIntegrity(state);
    return state;
}

std::array<int, 13> filler(int start) {
    std::array<int, 13> types{};
    for (int index = 0; index < 13; ++index) {
        types[index] = start + index;
    }
    return types;
}

void placePondTile(GameState& state, int player, int type) {
    const std::vector<TileId>& live = state.wall.live();
    std::vector<TileId>::const_iterator found = std::find_if(
        live.begin(), live.end(), [&](TileId tile) { return tileType(tile) == type; });
    check(found != live.end());
    size_t index = static_cast<size_t>(std::distance(live.begin(), found));
    std::swap(state.wall.slot(WallZone::Live, 0), state.wall.slot(WallZone::Live, index));
    TileId tile = state.wall.draw();
    state.players[player].pond.push_back({tile, false, true});
    state.players[player].discardHistory.push_back({tile, false, true});
    state.players[player].discardedTypes.push_back(type);
}

bool hasWin(const Game& game, int player) {
    for (const Command& option : game.legalReactions(player)) {
        if (option.action == Action::Win) {
            return true;
        }
    }
    return false;
}

void passWindow(Game& game) {
    int source = game.state().reaction->discarder;
    for (int player = 0; player < 4; ++player) {
        if (player != source) {
            game.apply({Action::Pass, player, {}});
        }
    }
    if (game.state().phase == Phase::DrawReveal) {
        for (int player = 0; player < 4 && game.state().phase == Phase::DrawReveal;
             ++player) {
            if (!game.state().drawReveal->responded[player]) {
                game.apply({Action::ShowTenpai, player, {}});
            }
        }
    }
}

void reachLastReaction(Game& game) {
    while (game.state().phase != Phase::Ended) {
        if (game.state().phase == Phase::Reaction) {
            if (game.state().wall.empty()) {
                return;
            }
            passWindow(game);
        } else if (game.state().phase == Phase::Draw) {
            game.apply({Action::Draw, game.state().currentPlayer, {}});
        } else {
            int player = game.state().currentPlayer;
            game.apply({Action::Discard, player, game.state().players[player].hand.drawn});
        }
    }
    throw std::logic_error("Round ended before the final live-wall discard");
}

int main() {
    try {
        // Two independently paid ron claims use one physical discard.
        GameState multiState = fixture({filler(0), ordinaryWinner, secondWinner, filler(18)}, 31);
        Game multi(multiState);
        multi.apply({Action::Draw, 0, {}});
        TileId winningTile = *multi.state().players[0].hand.drawn;
        multi.apply({Action::Discard, 0, winningTile});
        check(hasWin(multi, 1) && hasWin(multi, 2));
        rejects([&] {
            multi.apply({Action::Win, 3, winningTile});
        });
        multi.apply({Action::Win, 2, winningTile});
        multi.apply({Action::Pass, 3, {}});
        multi.apply({Action::Win, 1, winningTile});
        check(multi.state().phase == Phase::Ended && multi.state().wins.size() == 2);
        check(multi.state().wins[0].winner == 1 && multi.state().wins[1].winner == 2);
        int paid = 0;
        for (const WinOutcome& outcome : multi.state().wins) {
            check(outcome.source == 0 && !outcome.tsumo && outcome.score.eligible);
            check(outcome.payments.size() == 1);
            paid += outcome.payments[0].points;
        }
        check(multi.state().wins[0].payments[0].points == 8000);
        // The second hand has two red fives, reaching mangan.
        check(multi.state().wins[1].payments[0].points == 8000);
        check(paid == 16000 && multi.state().players[0].score == 9000);
        check(multi.state().players[1].score == 33000);
        check(multi.state().players[2].score == 33000);
        check(multi.state().players[0].pond.back().tile == winningTile);
        Game::validateIntegrity(multi.state());

        Game triple(fixture({filler(0), ordinaryWinner, secondWinner, thirdWinner}, 31));
        triple.apply({Action::Draw, 0, {}});
        TileId tripleTile = *triple.state().players[0].hand.drawn;
        triple.apply({Action::Discard, 0, tripleTile});
        for (int player = 1; player < 4; ++player) {
            check(hasWin(triple, player));
            triple.apply({Action::Win, player, tripleTile});
        }
        check(triple.state().wins.size() == 3 && triple.state().phase == Phase::Ended);
        check(triple.state().wins[0].payments[0].points == 8000);
        // All three red fives reach the second winner in this fixture.
        check(triple.state().wins[1].payments[0].points == 12000);
        check(triple.state().wins[2].payments[0].points == 3200);
        check(triple.state().players[0].score == 1800);
        Game::validateIntegrity(triple.state());

        std::array<int, 13> ponHand = filler(18);
        ponHand[11] = 31;
        ponHand[12] = 31;
        Game priority(fixture({filler(0), ordinaryWinner, filler(0), ponHand}, 31));
        priority.apply({Action::Draw, 0, {}});
        TileId priorityTile = *priority.state().players[0].hand.drawn;
        priority.apply({Action::Discard, 0, priorityTile});
        std::optional<Command> pon;
        for (const Command& option : priority.legalReactions(3)) {
            if (option.action == Action::Pon) {
                pon = option;
            }
        }
        check(pon.has_value());
        priority.apply(*pon);
        priority.apply({Action::Pass, 2, {}});
        priority.apply({Action::Win, 1, priorityTile});
        check(priority.state().wins.size() == 1 && priority.state().players[3].hand.melds.empty());
        Game::validateIntegrity(priority.state());

        // Passing a structurally winning ron marks furiten until the next discard.
        Game pass(multiState);
        pass.apply({Action::Draw, 0, {}});
        pass.apply({Action::Discard, 0, *pass.state().players[0].hand.drawn});
        pass.apply({Action::Pass, 1, {}});
        check(pass.state().players[1].temporaryFuriten && pass.isFuriten(1));
        pass.apply({Action::Pass, 2, {}});
        pass.apply({Action::Pass, 3, {}});
        pass.apply({Action::Draw, 1, {}});
        check(pass.state().players[1].temporaryFuriten);
        rejects([&] {
            pass.apply({Action::Win, 1, winningTile});
        });
        pass.apply({Action::Discard, 1, *pass.state().players[1].hand.drawn});
        check(!pass.state().players[1].temporaryFuriten);

        // A structural wait physically in one's pond bars all ron waits.
        GameState discardedState = multiState;
        discardedState.mode = GameMode::Saki;
        placePondTile(discardedState, 1, 31);
        Game discarded(discardedState);
        check(discarded.isFuriten(1));
        GameState hiddenWait = discardedState;
        hiddenWait.players[1].pond.front().faceUp = false;
        rebuildFuritenTiles(hiddenWait);
        Game hiddenWaitGame(hiddenWait);
        check(!hiddenWaitGame.isFuriten(1));
        GameState movedDiscard = discardedState;
        TileId oldPondTile = movedDiscard.players[1].pond.front().tile;
        TileId incomingPondTile = movedDiscard.players[2].hand.concealed.front();
        swapTiles(movedDiscard, {TileZone::Pond, 0, 1},
                  {TileZone::ConcealedHand, 0, 2});
        Game movedDiscardGame(movedDiscard);
        check(!movedDiscardGame.isFuriten(1));
        check(movedDiscardGame.state().players[1].pond.front().tile == incomingPondTile);
        check(movedDiscardGame.state().players[1].discardHistory.front().tile == oldPondTile);
        check(movedDiscardGame.state().players[1].furitenTiles ==
              std::vector<TileId>{incomingPondTile});
        discarded.apply({Action::Draw, 0, {}});
        discarded.apply({Action::Discard, 0, *discarded.state().players[0].hand.drawn});
        check(!hasWin(discarded, 1));
        rejects([&] {
            discarded.apply({Action::Win, 1, discarded.state().reaction->tile});
        });

        GameState twoWaitState = fixture({filler(0), twoSidedWait, filler(0), filler(18)}, 5);
        placePondTile(twoWaitState, 1, 2);
        Game twoWait(twoWaitState);
        check(twoWait.isFuriten(1));
        twoWait.apply({Action::Draw, 0, {}});
        twoWait.apply({Action::Discard, 0, *twoWait.state().players[0].hand.drawn});
        check(!hasWin(twoWait, 1));

        // A called tile stays on its source player's furiten list as its meld moves.
        std::array<int, 13> calledTriplet = {31, 31, 31, 18, 19, 20, 21,
                                              22, 23, 24, 25, 26, 29};
        GameState meldState = fixture({filler(0), ordinaryWinner, calledTriplet,
                                       filler(18)}, 5);
        std::vector<TileId> triplet(meldState.players[2].hand.concealed.begin(),
                                    meldState.players[2].hand.concealed.begin() + 3);
        meldState.players[2].hand.concealed.erase(
            meldState.players[2].hand.concealed.begin(),
            meldState.players[2].hand.concealed.begin() + 3);
        meldState.players[2].hand.melds.push_back(
            {MeldKind::Triplet, triplet, false, 0, triplet.front()});
        Game otherSource(meldState);
        check(!otherSource.isFuriten(1));
        meldState.players[2].hand.melds.back().sourcePlayer = 1;
        Game ownSource(meldState);
        check(ownSource.isFuriten(1));
        Meld movedMeld = meldState.players[2].hand.melds.back();
        meldState.players[2].hand.melds.pop_back();
        meldState.players[3].hand.melds.push_back(movedMeld);
        Game movedToOpponent(meldState);
        check(movedToOpponent.isFuriten(1));
        meldState.players[3].hand.melds.pop_back();
        meldState.players[1].hand.melds.push_back(movedMeld);
        rebuildFuritenTiles(meldState);
        check(std::find(meldState.players[1].furitenTiles.begin(),
                        meldState.players[1].furitenTiles.end(),
                        movedMeld.calledTile.value()) !=
              meldState.players[1].furitenTiles.end());

        // A no-yaku completion still causes furiten when passed.
        GameState yakulessState = fixture({filler(0), noYaku, filler(18), filler(18)}, 31);
        Game yakuless(yakulessState);
        yakuless.apply({Action::Draw, 0, {}});
        yakuless.apply({Action::Discard, 0, *yakuless.state().players[0].hand.drawn});
        check(!hasWin(yakuless, 1));
        rejects([&] {
            yakuless.apply({Action::Win, 1, yakuless.state().reaction->tile});
        });
        yakuless.apply({Action::Pass, 1, {}});
        check(yakuless.state().players[1].temporaryFuriten);

        // Declining tsumo clears temporary furiten on that very discard.
        GameState tsumoState = fixture({ordinaryWinner, filler(0), filler(18), filler(0)}, 31);
        tsumoState.openingInterrupted = true;
        Game tsumo(tsumoState);
        tsumo.apply({Action::Draw, 0, {}});
        TileId drawn = *tsumo.state().players[0].hand.drawn;
        Game take = tsumo;
        take.apply({Action::Win, 0, drawn});
        check(take.state().phase == Phase::Ended && take.state().wins.size() == 1);
        check(take.state().wins[0].tsumo && take.state().wins[0].payments.size() == 3);
        for (const Payment& payment : take.state().wins[0].payments) {
            check(payment.points == 6000 && payment.to == 0);
        }
        check(take.state().players[0].score == 43000);
        Game::validateIntegrity(take.state());
        tsumo.apply({Action::Discard, 0, drawn});
        check(!tsumo.state().players[0].temporaryFuriten);

        GameState riichiState = tsumoState;
        riichiState.players[0].riichi = true;
        Game riichi(riichiState);
        riichi.apply({Action::Draw, 0, {}});
        riichi.apply({Action::Discard, 0, *riichi.state().players[0].hand.drawn});
        check(riichi.state().players[0].riichiFuriten && riichi.isFuriten(0));

        // A declaration is one atomic discard. Invalid choices leave the turn untouched.
        GameState declarationState =
            fixture({ordinaryWinner, filler(0), filler(18), filler(0)}, 31);
        Game declaration(declarationState);
        declaration.apply({Action::Draw, 0, {}});
        TileId declarationTile = *declaration.state().players[0].hand.drawn;
        check(!declaration.legalRiichiDiscards(0).empty());
        int initialScore = declaration.state().players[0].score;
        rejects([&] {
            declaration.apply({Action::Riichi, 0, static_cast<TileId>(200)});
        });
        check(declaration.state().players[0].hand.drawn == declarationTile);
        check(declaration.state().players[0].score == initialScore);
        declaration.apply({Action::Riichi, 0, declarationTile});
        check(declaration.state().phase == Phase::Reaction);
        check(!declaration.state().players[0].riichi && declaration.state().riichiPot == 0);
        for (int player = 1; player < 4; ++player) {
            declaration.apply({Action::Pass, player, {}});
        }
        check(declaration.state().players[0].riichi);
        check(declaration.state().players[0].doubleRiichi);
        check(declaration.state().players[0].ippatsu);
        check(declaration.state().players[0].score == initialScore - 1000);
        check(declaration.state().riichiPot == 1000);
        Game::validateIntegrity(declaration.state());
        for (int player = 1; player < 4; ++player) {
            declaration.apply({Action::Draw, player, {}});
            declaration.apply(
                {Action::Discard, player, *declaration.state().players[player].hand.drawn});
            for (int responder = 0; responder < 4; ++responder) {
                if (responder != player) {
                    declaration.apply({Action::Pass, responder, {}});
                }
            }
        }
        declaration.apply({Action::Draw, 0, {}});
        TileId lockedDraw = *declaration.state().players[0].hand.drawn;
        TileId lockedOldTile = declaration.state().players[0].hand.concealed.front();
        rejects([&] {
            declaration.apply({Action::Discard, 0, lockedOldTile});
        });
        check(declaration.state().players[0].hand.drawn == lockedDraw);
        declaration.apply({Action::Discard, 0, lockedDraw});
        check(!declaration.state().players[0].ippatsu);
        Game::validateIntegrity(declaration.state());

        GameState lowScoreState = declarationState;
        lowScoreState.players[0].score = 999;
        Game lowScore(lowScoreState);
        lowScore.apply({Action::Draw, 0, {}});
        check(lowScore.legalRiichiDiscards(0).empty());
        rejects([&] {
            lowScore.apply({Action::Riichi, 0, *lowScore.state().players[0].hand.drawn});
        });

        const std::array<int, 13> scattered = {0, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 22, 24};
        Game notReady(fixture({scattered, filler(0), filler(18), filler(18)}, 31));
        notReady.apply({Action::Draw, 0, {}});
        check(notReady.legalRiichiDiscards(0).empty());
        rejects([&] {
            notReady.apply({Action::Riichi, 0, *notReady.state().players[0].hand.drawn});
        });

        GameState calledEarlierState = declarationState;
        calledEarlierState.openingInterrupted = true;
        Game calledEarlier(calledEarlierState);
        calledEarlier.apply({Action::Draw, 0, {}});
        calledEarlier.apply({Action::Riichi, 0, *calledEarlier.state().players[0].hand.drawn});
        for (int player = 1; player < 4; ++player) {
            calledEarlier.apply({Action::Pass, player, {}});
        }
        check(calledEarlier.state().players[0].riichi);
        check(!calledEarlier.state().players[0].doubleRiichi);

        // The accepted declaration supplies double riichi, ippatsu, ura, and the pot.
        Game riichiRon(fixture({ordinaryWinner, secondWinner, filler(0), filler(18)}, 5));
        riichiRon.apply({Action::Draw, 0, {}});
        riichiRon.apply({Action::Riichi, 0, *riichiRon.state().players[0].hand.drawn});
        for (int player = 1; player < 4; ++player) {
            riichiRon.apply({Action::Pass, player, {}});
        }
        riichiRon.apply({Action::Draw, 1, {}});
        TileId ronTile = 0;
        for (TileId id : riichiRon.state().players[1].hand.concealed) {
            if (tileType(id) == 31) {
                ronTile = id;
                break;
            }
        }
        check(tileType(ronTile) == 31);
        riichiRon.apply({Action::Discard, 1, ronTile});
        check(hasWin(riichiRon, 0));
        riichiRon.apply({Action::Win, 0, ronTile});
        riichiRon.apply({Action::Pass, 2, {}});
        riichiRon.apply({Action::Pass, 3, {}});
        check(riichiRon.state().wins[0].riichiPotAward == 1000);
        bool foundDouble = false, foundIppatsu = false;
        for (const Yaku& yaku : riichiRon.state().wins[0].score.yaku) {
            foundDouble |= yaku.name == "double riichi";
            foundIppatsu |= yaku.name == "ippatsu";
        }
        check(foundDouble && foundIppatsu);
        check(riichiRon.state().riichiPot == 0);

        Game called(fixture({ordinaryWinner, filler(0), filler(18), filler(0)}, 5));
        called.apply({Action::Draw, 0, {}});
        called.apply({Action::Riichi, 0, *called.state().players[0].hand.drawn});
        std::optional<Command> chii;
        for (const Command& option : called.legalReactions(1)) {
            if (option.action == Action::Chii) {
                chii = option;
                break;
            }
        }
        check(chii.has_value());
        called.apply(*chii);
        called.apply({Action::Pass, 2, {}});
        called.apply({Action::Pass, 3, {}});
        check(called.state().players[0].riichi && !called.state().players[0].ippatsu);
        check(called.state().openingInterrupted);
        check(called.state().players[0].discardHistory.back().claimed);
        check(std::find(called.state().players[0].furitenTiles.begin(),
                        called.state().players[0].furitenTiles.end(),
                        *chii->tile) != called.state().players[0].furitenTiles.end());

        // Ron on the declaration discard prevents acceptance and payment.
        Game interrupted(fixture({ordinaryWinner, secondWinner, filler(0), filler(18)}, 31));
        interrupted.apply({Action::Draw, 0, {}});
        TileId interruptedTile = *interrupted.state().players[0].hand.drawn;
        interrupted.apply({Action::Riichi, 0, interruptedTile});
        check(hasWin(interrupted, 1));
        interrupted.apply({Action::Win, 1, interruptedTile});
        interrupted.apply({Action::Pass, 2, {}});
        interrupted.apply({Action::Pass, 3, {}});
        check(interrupted.state().endReason == EndReason::Win);
        check(!interrupted.state().players[0].riichi);
        check(interrupted.state().players[0].score < 25000);
        check(interrupted.state().riichiPot == 0);
        check(interrupted.state().wins[0].riichiPotAward == 0);

        // Existing accepted sticks go to the first winner in turn order.
        GameState potState = multiState;
        potState.riichiPot = 2000;
        Game potGame(potState);
        potGame.apply({Action::Draw, 0, {}});
        TileId potTile = *potGame.state().players[0].hand.drawn;
        potGame.apply({Action::Discard, 0, potTile});
        potGame.apply({Action::Win, 2, potTile});
        potGame.apply({Action::Pass, 3, {}});
        potGame.apply({Action::Win, 1, potTile});
        check(potGame.state().wins[0].riichiPotAward == 2000);
        check(potGame.state().wins[1].riichiPotAward == 0);
        check(potGame.state().riichiPot == 0);

        GameState fourState = declarationState;
        fourState.riichiPot = 3000;
        for (int player = 1; player < 4; ++player) {
            fourState.players[player].riichi = true;
            fourState.players[player].score -= 1000;
        }
        Game four(fourState);
        four.apply({Action::Draw, 0, {}});
        four.apply({Action::Riichi, 0, *four.state().players[0].hand.drawn});
        for (int player = 1; player < 4; ++player) {
            four.apply({Action::Pass, player, {}});
        }
        check(four.state().phase == Phase::Ended);
        check(four.state().endReason == EndReason::FourRiichi);
        check(four.state().riichiPot == 4000);

        // Ankan reveals dora immediately, draws from the replacement reserve,
        // and allows a rinshan win with the new tile.
        const std::array<int, 13> kanWinner = {0, 0, 0, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
        Game ankan(fixture({kanWinner, filler(9), filler(18), filler(9)}, 0, 31));
        ankan.apply({Action::Draw, 0, {}});
        std::optional<Command> closedKan;
        for (const Command& option : ankan.legalKans(0)) {
            if (option.action == Action::Ankan) {
                closedKan = option;
                break;
            }
        }
        check(closedKan.has_value());
        ankan.apply(*closedKan);
        check(ankan.state().phase == Phase::Reaction);
        check(ankan.state().activeIndicators == 1);
        for (int player = 1; player < 4; ++player) {
            ankan.apply({Action::Pass, player, {}});
        }
        check(ankan.state().activeIndicators == 2);
        check(ankan.state().kansByPlayer[0] == 1);
        check(ankan.state().players[0].hand.melds.back().kind == MeldKind::Quad);
        check(ankan.state().players[0].hand.melds.back().concealed);
        check(ankan.state().openingInterrupted);
        check(ankan.state().replacementDraw && ankan.canTsumo(0));
        ankan.apply({Action::Win, 0, ankan.state().players[0].hand.drawn});
        bool rinshan = false;
        for (const Yaku& yaku : ankan.state().wins[0].score.yaku) {
            rinshan |= yaku.name == "rinshan kaihou";
        }
        check(rinshan);
        Game::validateIntegrity(ankan.state());

        // Daiminkan waits until the next discard has passed ron to reveal dora.
        const std::array<int, 13> caller = {0, 0, 0, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
        Game openKan(fixture({filler(0), caller, filler(9), filler(18)}, 31));
        openKan.apply({Action::Draw, 0, {}});
        TileId offered = 0;
        for (TileId id : openKan.state().players[0].hand.concealed) {
            if (tileType(id) == 0) {
                offered = id;
                break;
            }
        }
        openKan.apply({Action::Discard, 0, offered});
        std::optional<Command> bigKan;
        for (const Command& option : openKan.legalReactions(1)) {
            if (option.action == Action::Daiminkan) {
                bigKan = option;
                break;
            }
        }
        check(bigKan.has_value());
        openKan.apply(*bigKan);
        openKan.apply({Action::Pass, 2, {}});
        openKan.apply({Action::Pass, 3, {}});
        check(openKan.state().activeIndicators == 1 && openKan.state().pendingIndicators == 1);
        check(openKan.state().players[1].hand.melds.back().kind == MeldKind::Quad);
        check(openKan.state().replacementDraw);
        openKan.apply({Action::Discard, 1, *openKan.state().players[1].hand.drawn});
        check(openKan.state().activeIndicators == 1);
        for (int player : {0, 2, 3}) {
            openKan.apply({Action::Pass, player, {}});
        }
        check(openKan.state().activeIndicators == 2 && openKan.state().pendingIndicators == 0);
        check(openKan.state().players[0].discardHistory.back().claimed);
        Game::validateIntegrity(openKan.state());

        // Kokushi may rob ankan; the quad and its dora never become active.
        const std::array<int, 13> kokushiWait = {8, 9, 17, 18, 26, 27, 28, 29, 30, 31, 32, 33, 33};
        const std::array<int, 13> kanHolder = {0, 0, 0, 9, 10, 11, 18, 19, 20, 3, 4, 5, 6};
        const std::array<int, 13> ordinaryKanWait = {31, 31, 9,  10, 11, 18, 19,
                                                     20, 27, 27, 27, 1,  2};
        Game robbedAnkan(fixture({kanHolder, ordinaryKanWait, kokushiWait, filler(9)}, 0));
        robbedAnkan.apply({Action::Draw, 0, {}});
        robbedAnkan.apply(robbedAnkan.legalKans(0).front());
        check(!hasWin(robbedAnkan, 1));
        check(hasWin(robbedAnkan, 2));
        robbedAnkan.apply({Action::Pass, 1, {}});
        check(!robbedAnkan.state().players[1].temporaryFuriten);
        robbedAnkan.apply({Action::Win, 2, robbedAnkan.state().reaction->tile});
        robbedAnkan.apply({Action::Pass, 3, {}});
        check(robbedAnkan.state().endReason == EndReason::Win);
        check(robbedAnkan.state().kansByPlayer[0] == 0);
        check(robbedAnkan.state().activeIndicators == 1);
        Game::validateIntegrity(robbedAnkan.state());

        // A fourth kan from a second player ends the hand after its discard
        // survives ron; four kans by the same player do not trigger that end.
        for (bool shared : {true, false}) {
            GameState fourthKanState = fixture({kanWinner, filler(9), filler(18), filler(9)}, 0);
            fourthKanState.kansByPlayer =
                shared ? std::array<int, 4>{0, 3, 0, 0} : std::array<int, 4>{3, 0, 0, 0};
            fourthKanState.activeIndicators = 4;
            Game fourthKan(fourthKanState);
            fourthKan.apply({Action::Draw, 0, {}});
            fourthKan.apply(fourthKan.legalKans(0).front());
            for (int player = 1; player < 4; ++player) {
                fourthKan.apply({Action::Pass, player, {}});
            }
            check(fourthKan.state().activeIndicators == 5);
            check(fourthKan.state().fourKansPending == shared);
            fourthKan.apply({Action::Discard, 0, *fourthKan.state().players[0].hand.drawn});
            for (int player = 1; player < 4; ++player) {
                fourthKan.apply({Action::Pass, player, {}});
            }
            check((fourthKan.state().endReason == EndReason::FourKans) == shared);
        }

        // A player upgrades an open pon only after a draw. Chankan robs the
        // offered fourth tile before the meld, replacement draw, or dora commit.
        const std::array<int, 13> ponHolder = {0, 0, 0, 9, 10, 11, 18, 19, 20, 31, 31, 32, 33};
        GameState upgradeState = fixture({filler(0), ponHolder, ordinaryKanWait, filler(18)}, 5);
        auto takeType = [](std::vector<TileId>& tiles, int type) {
            std::vector<TileId>::iterator it =
                std::find_if(tiles.begin(), tiles.end(), [&](TileId id) {
                    return tileType(id) == type;
                });
            TileId id = *it;
            tiles.erase(it);
            return id;
        };
        TileId calledZero = takeType(upgradeState.players[0].hand.concealed, 0);
        upgradeState.players[0].hand.concealed.push_back(upgradeState.wall.draw());
        TileId firstZero = takeType(upgradeState.players[1].hand.concealed, 0);
        TileId secondZero = takeType(upgradeState.players[1].hand.concealed, 0);
        upgradeState.players[1].hand.melds.push_back(
            {MeldKind::Triplet, {firstZero, secondZero, calledZero}, false, 0, calledZero});
        TileId priorDiscard = takeType(upgradeState.players[1].hand.concealed, 33);
        upgradeState.players[1].pond.push_back({priorDiscard, false, true});
        upgradeState.currentPlayer = 1;
        Game::validateIntegrity(upgradeState);
        Game upgrade(upgradeState);
        upgrade.apply({Action::Draw, 1, {}});
        std::optional<Command> addedKan;
        for (const Command& option : upgrade.legalKans(1)) {
            if (option.action == Action::Shouminkan) {
                addedKan = option;
                break;
            }
        }
        check(addedKan.has_value());
        upgrade.apply(*addedKan);
        check(hasWin(upgrade, 2));
        upgrade.apply({Action::Pass, 0, {}});
        upgrade.apply({Action::Win, 2, upgrade.state().reaction->tile});
        upgrade.apply({Action::Pass, 3, {}});
        check(upgrade.state().kansByPlayer[1] == 0);
        check(upgrade.state().players[1].hand.melds[0].kind == MeldKind::Triplet);
        bool chankan = false;
        for (const Yaku& yaku : upgrade.state().wins[0].score.yaku) {
            chankan |= yaku.name == "chankan";
        }
        check(chankan);
        Game::validateIntegrity(upgrade.state());

        Game upgradeCommitted(upgradeState);
        upgradeCommitted.apply({Action::Draw, 1, {}});
        upgradeCommitted.apply(*addedKan);
        for (int player : {0, 2, 3}) {
            upgradeCommitted.apply({Action::Pass, player, {}});
        }
        check(upgradeCommitted.state().players[1].hand.melds[0].kind == MeldKind::Quad);
        check(upgradeCommitted.state().activeIndicators == 1);
        check(upgradeCommitted.state().pendingIndicators == 1);
        upgradeCommitted.apply(
            {Action::Discard, 1, *upgradeCommitted.state().players[1].hand.drawn});
        for (int player : {0, 2, 3}) {
            upgradeCommitted.apply({Action::Pass, player, {}});
        }
        check(upgradeCommitted.state().activeIndicators == 2);
        Game::validateIntegrity(upgradeCommitted.state());

        Game delayedRon(fixture({filler(0), ponHolder, secondWinner, filler(18)}, 6));
        delayedRon.apply({Action::Draw, 0, {}});
        TileId fourthZero = 0;
        for (TileId id : delayedRon.state().players[0].hand.concealed) {
            if (tileType(id) == 0) {
                fourthZero = id;
                break;
            }
        }
        delayedRon.apply({Action::Discard, 0, fourthZero});
        for (const Command& option : delayedRon.legalReactions(1)) {
            if (option.action == Action::Daiminkan) {
                delayedRon.apply(option);
                break;
            }
        }
        delayedRon.apply({Action::Pass, 2, {}});
        delayedRon.apply({Action::Pass, 3, {}});
        TileId afterKanRonTile = 0;
        for (TileId id : delayedRon.state().players[1].hand.concealed) {
            if (tileType(id) == 31) {
                afterKanRonTile = id;
                break;
            }
        }
        delayedRon.apply({Action::Discard, 1, afterKanRonTile});
        check(hasWin(delayedRon, 2));
        delayedRon.apply({Action::Pass, 0, {}});
        delayedRon.apply({Action::Win, 2, afterKanRonTile});
        delayedRon.apply({Action::Pass, 3, {}});
        check(delayedRon.state().activeIndicators == 1);
        check(delayedRon.state().pendingIndicators == 1);
        Game::validateIntegrity(delayedRon.state());

        GameState lockedKanState = fixture({kanWinner, filler(9), filler(18), filler(9)}, 0);
        lockedKanState.players[0].riichi = true;
        Game lockedKan(lockedKanState);
        lockedKan.apply({Action::Draw, 0, {}});
        check(!lockedKan.legalKans(0).empty());
        check(lockedKan.legalKans(0).front().action == Action::Ankan);

        const std::array<int, 13> oddTiles = {1, 3, 5, 7, 9, 11, 13, 15, 17, 19, 21, 23, 25};
        Game exhaustive(fixture({ordinaryWinner, scattered, oddTiles, scattered}, 5));
        reachLastReaction(exhaustive);
        GameState finalDiscardState = exhaustive.state();
        passWindow(exhaustive);
        check(exhaustive.state().endReason == EndReason::ExhaustiveDraw);
        check(exhaustive.state().drawOutcome.has_value());
        check(exhaustive.state().drawOutcome->tenpai ==
              (std::array<bool, 4>{true, false, false, false}));
        check(exhaustive.state().drawOutcome->structuralTenpai ==
              (std::array<bool, 4>{true, false, false, false}));
        check(exhaustive.state().drawOutcome->shownWaits[0] == std::vector<int>{31});
        for (int player = 1; player < 4; ++player) {
            check(exhaustive.state().drawOutcome->shownWaits[player].empty());
        }

        Game declinedTenpai(finalDiscardState);
        int lastSource = declinedTenpai.state().reaction->discarder;
        for (int player = 0; player < 4; ++player) {
            if (player != lastSource) {
                declinedTenpai.apply({Action::Pass, player, {}});
            }
        }
        check(declinedTenpai.state().phase == Phase::DrawReveal);
        check(declinedTenpai.state().drawReveal->structuralTenpai[0]);
        rejects([&] { declinedTenpai.apply({Action::ShowTenpai, 1, {}}); });
        declinedTenpai.apply({Action::Pass, 0, {}});
        check(declinedTenpai.state().phase == Phase::Ended);
        check(declinedTenpai.state().drawOutcome->structuralTenpai[0]);
        check(!declinedTenpai.state().drawOutcome->tenpai[0]);
        check(declinedTenpai.state().drawOutcome->shownWaits[0].empty());
        check(declinedTenpai.state().drawOutcome->payments.empty());
        check(decideMatchAdvance(MatchRules{}, declinedTenpai.state()).nextDealer == 1);
        check(!viewFor(declinedTenpai.state(), 1).seats[0].hand.front().face);
        check(viewFor(exhaustive.state(), 1).seats[0].hand.front().face.has_value());

        GameState riichiRevealState = finalDiscardState;
        riichiRevealState.players[0].riichi = true;
        Game riichiReveal(riichiRevealState);
        passWindow(riichiReveal);
        check(riichiReveal.state().phase == Phase::Ended);
        check(riichiReveal.state().drawOutcome->tenpai[0]);
        check(riichiReveal.state().drawOutcome->shownWaits[0] == std::vector<int>{31});
        check(riichiReveal.state().visibility.handRevealTo[0] == 0x0f);

        GameState invalidRiichiState = finalDiscardState;
        invalidRiichiState.players[1].riichi = true;
        Game invalidRiichi(invalidRiichiState);
        passWindow(invalidRiichi);
        check(!invalidRiichi.state().drawOutcome->structuralTenpai[1]);
        check(!invalidRiichi.state().drawOutcome->tenpai[1]);
        check(viewFor(invalidRiichi.state(), 2).seats[1].hand.front().face.has_value());
        check(exhaustive.state().drawOutcome->nagashi ==
              (std::array<bool, 4>{false, false, false, false}));
        check(exhaustive.state().players[0].score == 28000);
        for (int player = 1; player < 4; ++player) {
            check(exhaustive.state().players[player].score == 24000);
        }

        Game twoReady(fixture({ordinaryWinner, secondWinner, scattered, oddTiles}, 6));
        reachLastReaction(twoReady);
        GameState twoReadyFinalDiscard = twoReady.state();
        passWindow(twoReady);
        check(twoReady.state().drawOutcome->tenpai ==
              (std::array<bool, 4>{true, true, false, false}));
        check(twoReady.state().drawOutcome->shownWaits[0] == std::vector<int>{31});
        check(twoReady.state().drawOutcome->shownWaits[1] == std::vector<int>{31});
        check(twoReady.state().players[0].score == 26500);
        check(twoReady.state().players[1].score == 26500);
        Game privateDeclarations(twoReadyFinalDiscard);
        int finalSource = privateDeclarations.state().reaction->discarder;
        for (int player = 0; player < 4; ++player) {
            if (player != finalSource) {
                privateDeclarations.apply({Action::Pass, player, {}});
            }
        }
        check(privateDeclarations.state().phase == Phase::DrawReveal);
        privateDeclarations.apply({Action::ShowTenpai, 0, {}});
        check(privateDeclarations.state().phase == Phase::DrawReveal);
        check(!viewFor(privateDeclarations.state(), 2).seats[0].hand.front().face);
        check(viewFor(privateDeclarations.state(), 1).canShowTenpai);
        privateDeclarations.apply({Action::ShowTenpai, 1, {}});
        check(viewFor(privateDeclarations.state(), 2).seats[0].hand.front().face.has_value());
        check(twoReady.state().players[2].score == 23500);
        check(twoReady.state().players[3].score == 23500);

        Game noneReady(fixture({scattered, oddTiles, scattered, oddTiles}, 5));
        reachLastReaction(noneReady);
        passWindow(noneReady);
        check(noneReady.state().drawOutcome->tenpai ==
              (std::array<bool, 4>{false, false, false, false}));
        check(noneReady.state().drawOutcome->payments.empty());

        GameState hiddenDiscards = finalDiscardState;
        hiddenDiscards.mode = GameMode::Saki;
        hiddenDiscards.riichiPot = 1000;
        hiddenDiscards.honbaCount = 2;
        for (int player = 0; player < 4; ++player) {
            for (Discard& discard : hiddenDiscards.players[player].pond) {
                discard.faceUp = false;
            }
            for (Discard& discard : hiddenDiscards.players[player].discardHistory) {
                discard.faceUp = false;
            }
        }
        for (int player = 1; player < 4; ++player) {
            bool foundSimple = false;
            for (Discard& discard : hiddenDiscards.players[player].pond) {
                int type = tileType(discard.tile);
                if (type < 27 && type % 9 != 0 && type % 9 != 8) {
                    discard.faceUp = true;
                    foundSimple = true;
                    break;
                }
            }
            check(foundSimple);
        }
        Game noMinimum(hiddenDiscards);
        passWindow(noMinimum);
        check(noMinimum.state().drawOutcome->nagashi ==
              (std::array<bool, 4>{true, false, false, false}));
        check(noMinimum.state().players[0].score == 37000);
        for (int player = 1; player < 4; ++player) {
            check(noMinimum.state().players[player].score == 21000);
        }
        check(noMinimum.state().riichiPot == 1000);
        check(noMinimum.state().roundSettlement->honbaCount == 2);

        // Nagashi uses current face-up pond tiles, while a claimed discard
        // remains disqualifying even when its physical tile moves later.
        GameState swappedNagashiState = hiddenDiscards;
        size_t pondSlot = 0;
        while (swappedNagashiState.players[0].pond[pondSlot].tile ==
               swappedNagashiState.reaction->tile) {
            ++pondSlot;
        }
        const std::vector<TileId>& otherHand = swappedNagashiState.players[1].hand.concealed;
        std::vector<TileId>::const_iterator simple = std::find_if(
            otherHand.begin(), otherHand.end(), [](TileId tile) {
                int type = tileType(tile);
                return type < 27 && type % 9 != 0 && type % 9 != 8;
            });
        check(simple != otherHand.end());
        size_t handSlot = static_cast<size_t>(std::distance(otherHand.begin(), simple));
        swappedNagashiState.players[0].pond[pondSlot].faceUp = true;
        swapTiles(swappedNagashiState, {TileZone::Pond, pondSlot, 0},
                  {TileZone::ConcealedHand, handSlot, 1});
        Game swappedNagashi(swappedNagashiState);
        passWindow(swappedNagashi);
        check(!swappedNagashi.state().drawOutcome->nagashi[0]);

        Game claimedNagashi(openKan.state());
        reachLastReaction(claimedNagashi);
        GameState claimedState = claimedNagashi.state();
        claimedState.mode = GameMode::Saki;
        for (Discard& discard : claimedState.players[0].pond) {
            discard.faceUp = false;
        }
        for (Discard& discard : claimedState.players[0].discardHistory) {
            discard.faceUp = false;
        }
        Game claimedTerminal(claimedState);
        passWindow(claimedTerminal);
        check(!claimedTerminal.state().drawOutcome->nagashi[0]);

        GameState openNagashiState = claimedState;
        for (Discard& discard : openNagashiState.players[1].pond) {
            discard.faceUp = false;
        }
        for (Discard& discard : openNagashiState.players[1].discardHistory) {
            discard.faceUp = false;
        }
        Game openNagashi(openNagashiState);
        passWindow(openNagashi);
        check(!openNagashi.state().players[1].hand.melds.back().concealed);
        check(openNagashi.state().drawOutcome->nagashi[1]);
        Game::validateIntegrity(openNagashi.state());

        GameState allHidden = finalDiscardState;
        allHidden.mode = GameMode::Saki;
        for (Player& player : allHidden.players) {
            for (Discard& discard : player.pond) {
                discard.faceUp = false;
            }
        }
        Game simultaneousNagashi(allHidden);
        passWindow(simultaneousNagashi);
        check(simultaneousNagashi.state().drawOutcome->nagashi ==
              (std::array<bool, 4>{true, true, true, true}));
        check(simultaneousNagashi.state().drawOutcome->payments.size() == 12);
        for (const Player& player : simultaneousNagashi.state().players) {
            check(player.score == 25000);
        }

        const std::array<int, 13> nineTypes = {0, 8, 9, 17, 18, 26, 27, 28, 29, 30, 31, 32, 33};
        Game nine(fixture({nineTypes, filler(0), filler(9), filler(18)}, 5));
        nine.apply({Action::Draw, 0, {}});
        check(nine.canNineTerminals(0));
        nine.apply({Action::NineTerminals, 0, {}});
        check(nine.state().drawOutcome->reason == EndReason::NineTerminals);
        check(nine.state().drawOutcome->payments.empty());
        GameState interruptedOpening = fixture({nineTypes, filler(0), filler(9), filler(18)}, 5);
        interruptedOpening.openingInterrupted = true;
        Game noNine(interruptedOpening);
        noNine.apply({Action::Draw, 0, {}});
        check(!noNine.canNineTerminals(0));
        rejects([&] {
            noNine.apply({Action::NineTerminals, 0, {}});
        });

        std::array<int, 13> firstWindA = filler(0);
        std::array<int, 13> firstWindB = filler(9);
        std::array<int, 13> firstWindC = filler(18);
        std::array<int, 13> firstWindD = scattered;
        for (std::array<int, 13>* hand : {&firstWindA, &firstWindB, &firstWindD}) {
            (*hand)[12] = 27;
        }
        Game winds(fixture({firstWindA, firstWindB, firstWindC, firstWindD}, 5));
        for (int player = 0; player < 4; ++player) {
            winds.apply({Action::Draw, player, {}});
            TileId windTile = 0;
            for (TileId tile : winds.state().players[player].hand.concealed) {
                if (tileType(tile) == 27) {
                    windTile = tile;
                    break;
                }
            }
            winds.apply({Action::Discard, player, windTile});
            passWindow(winds);
        }
        check(winds.state().drawOutcome->reason == EndReason::FourWinds);
        GameState interruptedWinds = fixture({firstWindA, firstWindB, firstWindC, firstWindD}, 5);
        interruptedWinds.openingInterrupted = true;
        Game noWinds(interruptedWinds);
        for (int player = 0; player < 4; ++player) {
            noWinds.apply({Action::Draw, player, {}});
            TileId windTile = 0;
            for (TileId tile : noWinds.state().players[player].hand.concealed) {
                if (tileType(tile) == 27) {
                    windTile = tile;
                    break;
                }
            }
            noWinds.apply({Action::Discard, player, windTile});
            passWindow(noWinds);
        }
        check(noWinds.state().phase == Phase::Draw);

        const std::array<int, 13> dragonCaller = {31, 31, 31, 32, 32, 32, 33, 33, 9, 10, 27, 27, 5};
        std::array<int, 13> dragonSource = filler(0);
        dragonSource[12] = 33;
        auto dragonSetup = [&](int fourthDrawType) {
            GameState state =
                fixture({dragonSource, dragonCaller, filler(9), filler(18)}, 6, -1, fourthDrawType);
            for (int type : {31, 32}) {
                std::vector<TileId> set;
                for (int n = 0; n < 3; ++n) {
                    set.push_back(takeType(state.players[1].hand.concealed, type));
                }
                state.players[1].hand.melds.push_back(
                    {MeldKind::Triplet, set, false, 3, set.front()});
            }
            state.honbaCount = 2;
            state.riichiPot = 1000;
            state.cardBetPot = 3500;
            state.players[3].score -= 4500;
            Game::validateIntegrity(state);
            return state;
        };
        auto feedThirdDragon = [&](Game& game) {
            game.apply({Action::Draw, 0, {}});
            TileId thirdDragon = 0;
            for (TileId tile : game.state().players[0].hand.concealed) {
                if (tileType(tile) == 33) {
                    thirdDragon = tile;
                    break;
                }
            }
            game.apply({Action::Discard, 0, thirdDragon});
            std::optional<Command> pon;
            for (const Command& option : game.legalReactions(1)) {
                if (option.action == Action::Pon) {
                    pon = option;
                    break;
                }
            }
            check(pon.has_value());
            game.apply(*pon);
            check(game.state().paoLiabilities.empty());
            game.apply({Action::Pass, 2, {}});
            game.apply({Action::Pass, 3, {}});
            check(game.state().paoLiabilities.size() == 1);
            check(game.state().paoLiabilities[0].kind == PaoKind::Daisangen);
            check(game.state().paoLiabilities[0].liablePlayer == 0);
            TileId extra = 0;
            for (TileId tile : game.state().players[1].hand.concealed) {
                if (tileType(tile) == 5) {
                    extra = tile;
                    break;
                }
            }
            game.apply({Action::Discard, 1, extra});
            passWindow(game);
        };

        Game dragonRon(dragonSetup(-1));
        feedThirdDragon(dragonRon);
        dragonRon.apply({Action::Draw, 2, {}});
        TileId dragonWinTile = 0;
        for (TileId tile : dragonRon.state().players[2].hand.concealed) {
            if (tileType(tile) == 11) {
                dragonWinTile = tile;
                break;
            }
        }
        dragonRon.apply({Action::Discard, 2, dragonWinTile});
        check(hasWin(dragonRon, 1));
        dragonRon.apply({Action::Pass, 0, {}});
        dragonRon.apply({Action::Win, 1, dragonWinTile});
        dragonRon.apply({Action::Pass, 3, {}});
        const WinOutcome& dragonRonWin = dragonRon.state().wins[0];
        check(dragonRonWin.score.yakuman == 1);
        check(dragonRonWin.appliedPao == std::vector<PaoKind>{PaoKind::Daisangen});
        check(dragonRonWin.payments.size() == 2);
        check(dragonRonWin.payments[0].from == 0 && dragonRonWin.payments[0].points == 16000);
        check(dragonRonWin.payments[1].from == 2 && dragonRonWin.payments[1].points == 16600);
        check(dragonRonWin.riichiPotAward == 1000 && dragonRonWin.cardBetPotAward == 3500);
        check(dragonRon.state().roundSettlement->payments.size() == 2);
        check(dragonRon.state().roundSettlement->riichiPotRemaining == 0 &&
              dragonRon.state().roundSettlement->cardBetPotRemaining == 0);
        int dragonRonTotal = 0;
        for (const Player& player : dragonRon.state().players) {
            dragonRonTotal += player.score;
        }
        check(dragonRonTotal == 100000);

        Game dragonTsumo(dragonSetup(11));
        feedThirdDragon(dragonTsumo);
        for (int player : {2, 3, 0}) {
            dragonTsumo.apply({Action::Draw, player, {}});
            dragonTsumo.apply(
                {Action::Discard, player, dragonTsumo.state().players[player].hand.drawn});
            passWindow(dragonTsumo);
        }
        dragonTsumo.apply({Action::Draw, 1, {}});
        check(tileType(*dragonTsumo.state().players[1].hand.drawn) == 11);
        dragonTsumo.apply({Action::Win, 1, dragonTsumo.state().players[1].hand.drawn});
        const WinOutcome& dragonTsumoWin = dragonTsumo.state().wins[0];
        check(dragonTsumoWin.payments.size() == 1);
        check(dragonTsumoWin.payments[0].from == 0 && dragonTsumoWin.payments[0].points == 32600);
        check(dragonTsumo.state().roundSettlement->honbaCount == 2);
        check(dragonTsumo.state().roundSettlement->cardBetPotAward == 3500);

        const std::array<int, 13> windWinner = {27, 27, 27, 28, 28, 28, 29, 29, 29, 30, 30, 30, 31};
        GameState stackedState = fixture({filler(0), windWinner, filler(9), filler(18)}, 31);
        std::vector<TileId> openWind;
        for (int n = 0; n < 3; ++n) {
            openWind.push_back(takeType(stackedState.players[1].hand.concealed, 27));
        }
        stackedState.players[1].hand.melds.push_back({MeldKind::Triplet, openWind, false, {}, {}});
        stackedState.paoLiabilities.push_back({1, 3, PaoKind::Daisuushii});
        stackedState.honbaCount = 1;
        Game stacked(stackedState);
        stacked.apply({Action::Draw, 0, {}});
        stacked.apply({Action::Discard, 0, *stacked.state().players[0].hand.drawn});
        stacked.apply({Action::Win, 1, stacked.state().reaction->tile});
        stacked.apply({Action::Pass, 2, {}});
        stacked.apply({Action::Pass, 3, {}});
        const WinOutcome& stackedWin = stacked.state().wins[0];
        check(stackedWin.score.yakuman == 3);
        check(stackedWin.appliedPao == std::vector<PaoKind>{PaoKind::Daisuushii});
        int stackedPayer0 = 0, stackedPayer3 = 0;
        for (const Payment& payment : stackedWin.payments) {
            if (payment.from == 0) {
                stackedPayer0 += payment.points;
            }
            if (payment.from == 3) {
                stackedPayer3 += payment.points;
            }
        }
        check(stackedPayer0 == 64300 && stackedPayer3 == 32000);

        GameState noPaoState = multiState;
        noPaoState.paoLiabilities.push_back({1, 3, PaoKind::Daisangen});
        Game noPao(noPaoState);
        noPao.apply({Action::Draw, 0, {}});
        noPao.apply({Action::Discard, 0, *noPao.state().players[0].hand.drawn});
        noPao.apply({Action::Win, 1, noPao.state().reaction->tile});
        noPao.apply({Action::Pass, 2, {}});
        noPao.apply({Action::Pass, 3, {}});
        check(noPao.state().wins[0].appliedPao.empty());
        check(noPao.state().wins[0].payments[0].from == 0);

        std::array<int, 13> windSource = filler(0);
        windSource[12] = 30;
        const std::array<int, 13> windCaller = {27, 27, 27, 28, 28, 28, 29, 29, 29, 30, 30, 31, 31};
        GameState windPaoState = fixture({windSource, windCaller, filler(9), filler(18)}, 6);
        for (int type : {27, 28, 29}) {
            std::vector<TileId> set;
            for (int n = 0; n < 3; ++n) {
                set.push_back(takeType(windPaoState.players[1].hand.concealed, type));
            }
            windPaoState.players[1].hand.melds.push_back(
                {MeldKind::Triplet, set, false, 3, set.front()});
        }
        Game windPao(windPaoState);
        windPao.apply({Action::Draw, 0, {}});
        TileId fourthWind = 0;
        for (TileId tile : windPao.state().players[0].hand.concealed) {
            if (tileType(tile) == 30) {
                fourthWind = tile;
                break;
            }
        }
        windPao.apply({Action::Discard, 0, fourthWind});
        for (const Command& option : windPao.legalReactions(1)) {
            if (option.action == Action::Pon) {
                windPao.apply(option);
                break;
            }
        }
        windPao.apply({Action::Pass, 2, {}});
        windPao.apply({Action::Pass, 3, {}});
        check(windPao.state().paoLiabilities.size() == 1);
        check(windPao.state().paoLiabilities[0].kind == PaoKind::Daisuushii);
        check(windPao.state().paoLiabilities[0].liablePlayer == 0);

        const std::array<int, 13> quadSource = {1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 12, 13, 27};
        const std::array<int, 13> quadCaller = {0, 0, 0, 9, 9, 9, 18, 18, 18, 27, 27, 27, 31};
        const std::array<int, 13> quadOtherA = {14, 15, 16, 17, 19, 20, 21, 22, 23, 24, 25, 26, 28};
        const std::array<int, 13> quadOtherB = {29, 30, 31, 32, 33, 1, 2, 3, 4, 5, 6, 7, 8};
        GameState quadPaoState =
            fixture({quadSource, quadCaller, quadOtherA, quadOtherB}, 10, 31, -1, {0, 9, 18});
        TileId setupDraw = quadPaoState.wall.draw();
        quadPaoState.players[0].hand.concealed.push_back(setupDraw);
        quadPaoState.players[0].hand.drawn = setupDraw;
        for (int type : {0, 9, 18}) {
            TileId extra = quadPaoState.wall.draw();
            check(tileType(extra) == type);
            quadPaoState.players[1].hand.concealed.push_back(extra);
            std::vector<TileId> set;
            for (int n = 0; n < 4; ++n) {
                set.push_back(takeType(quadPaoState.players[1].hand.concealed, type));
            }
            quadPaoState.players[1].hand.melds.push_back({MeldKind::Quad, set, true, {}, {}});
        }
        quadPaoState.kansByPlayer[1] = 3;
        quadPaoState.activeIndicators = 4;
        quadPaoState.phase = Phase::Discard;
        quadPaoState.honbaCount = 1;
        Game::validateIntegrity(quadPaoState);
        Game quadPao(quadPaoState);
        TileId fourthQuadTile = 0;
        for (TileId tile : quadPao.state().players[0].hand.concealed) {
            if (tileType(tile) == 27) {
                fourthQuadTile = tile;
                break;
            }
        }
        quadPao.apply({Action::Discard, 0, fourthQuadTile});
        std::optional<Command> fourthQuad;
        for (const Command& option : quadPao.legalReactions(1)) {
            if (option.action == Action::Daiminkan) {
                fourthQuad = option;
                break;
            }
        }
        check(fourthQuad.has_value());
        quadPao.apply(*fourthQuad);
        check(quadPao.state().paoLiabilities.empty());
        quadPao.apply({Action::Pass, 2, {}});
        quadPao.apply({Action::Pass, 3, {}});
        check(quadPao.state().paoLiabilities.size() == 1);
        check(quadPao.state().paoLiabilities[0].kind == PaoKind::Suukantsu);
        check(quadPao.state().replacementDraw);
        check(tileType(*quadPao.state().players[1].hand.drawn) == 31);
        quadPao.apply({Action::Win, 1, quadPao.state().players[1].hand.drawn});
        check(quadPao.state().wins[0].score.yakuman == 1);
        check(quadPao.state().wins[0].appliedPao == std::vector<PaoKind>{PaoKind::Suukantsu});
        check(quadPao.state().wins[0].payments.size() == 1);
        check(quadPao.state().wins[0].payments[0].from == 0 &&
              quadPao.state().wins[0].payments[0].points == 32300);

        GameState multiSettlementState = multiState;
        multiSettlementState.honbaCount = 2;
        multiSettlementState.riichiPot = 1000;
        multiSettlementState.cardBetPot = 2500;
        multiSettlementState.players[3].score -= 3500;
        Game multiSettlement(multiSettlementState);
        multiSettlement.apply({Action::Draw, 0, {}});
        TileId multiSettlementTile = *multiSettlement.state().players[0].hand.drawn;
        multiSettlement.apply({Action::Discard, 0, multiSettlementTile});
        multiSettlement.apply({Action::Win, 2, multiSettlementTile});
        multiSettlement.apply({Action::Pass, 3, {}});
        multiSettlement.apply({Action::Win, 1, multiSettlementTile});
        check(multiSettlement.state().wins[0].winner == 1);
        check(multiSettlement.state().wins[0].payments[0].points ==
              multiSettlement.state().wins[1].payments[0].points + 600);
        check(multiSettlement.state().wins[0].riichiPotAward == 1000);
        check(multiSettlement.state().wins[0].cardBetPotAward == 2500);
        check(multiSettlement.state().wins[1].riichiPotAward == 0);
        check(multiSettlement.state().wins[1].cardBetPotAward == 0);
        check(multiSettlement.state().roundSettlement->payments.size() == 2);
        check(multiSettlement.state().roundSettlement->riichiPotAward == 1000);
        check(multiSettlement.state().roundSettlement->cardBetPotAward == 2500);
        for (int player = 0; player < 4; ++player) {
            check(multiSettlement.state().roundSettlement->finalScores[player] ==
                  multiSettlement.state().players[player].score);
        }
        int multiSettlementTotal = 0;
        for (const Player& player : multiSettlement.state().players) {
            multiSettlementTotal += player.score;
        }
        check(multiSettlementTotal == 100000);

        GameState ordinaryTsumoState = tsumoState;
        ordinaryTsumoState.honbaCount = 3;
        Game ordinaryTsumo(ordinaryTsumoState);
        ordinaryTsumo.apply({Action::Draw, 0, {}});
        ordinaryTsumo.apply({Action::Win, 0, ordinaryTsumo.state().players[0].hand.drawn});
        Game noHonbaTsumo(tsumoState);
        noHonbaTsumo.apply({Action::Draw, 0, {}});
        noHonbaTsumo.apply({Action::Win, 0, noHonbaTsumo.state().players[0].hand.drawn});
        check(ordinaryTsumo.state().wins[0].payments.size() == 3);
        for (size_t index = 0; index < 3; ++index) {
            check(ordinaryTsumo.state().wins[0].payments[index].points ==
                  noHonbaTsumo.state().wins[0].payments[index].points + 300);
        }
        check(ordinaryTsumo.state().roundSettlement->honbaCount == 3);

        GameState drawCarryState = finalDiscardState;
        drawCarryState.honbaCount = 4;
        drawCarryState.riichiPot = 2000;
        drawCarryState.cardBetPot = 1750;
        drawCarryState.players[3].score -= 3750;
        Game drawCarry(drawCarryState);
        passWindow(drawCarry);
        check(drawCarry.state().roundSettlement->reason == EndReason::ExhaustiveDraw);
        check(drawCarry.state().roundSettlement->honbaCount == 4);
        check(drawCarry.state().roundSettlement->riichiPotRemaining == 2000);
        check(drawCarry.state().roundSettlement->cardBetPotRemaining == 1750);
        check(drawCarry.state().roundSettlement->riichiPotAward == 0);
        check(drawCarry.state().roundSettlement->cardBetPotAward == 0);
        int drawCarryTotal = drawCarry.state().riichiPot + drawCarry.state().cardBetPot;
        for (const Player& player : drawCarry.state().players) {
            drawCarryTotal += player.score;
        }
        check(drawCarryTotal == 100000);

        GameState abortiveCarryState = fixture({nineTypes, filler(0), filler(9), filler(18)}, 5);
        abortiveCarryState.honbaCount = 3;
        abortiveCarryState.riichiPot = 1000;
        abortiveCarryState.cardBetPot = 1750;
        Game abortiveCarry(abortiveCarryState);
        abortiveCarry.apply({Action::Draw, 0, {}});
        abortiveCarry.apply({Action::NineTerminals, 0, {}});
        check(abortiveCarry.state().roundSettlement->reason == EndReason::NineTerminals);
        check(abortiveCarry.state().roundSettlement->honbaCount == 3);
        check(abortiveCarry.state().roundSettlement->riichiPotRemaining == 1000);
        check(abortiveCarry.state().roundSettlement->cardBetPotRemaining == 1750);
        check(abortiveCarry.state().roundSettlement->payments.empty());

        Game lateHonba(multiState);
        lateHonba.apply({Action::Draw, 0, {}});
        lateHonba.apply({Action::Discard, 0, *lateHonba.state().players[0].hand.drawn});
        GameState increasedHonba = lateHonba.state();
        increasedHonba.honbaCount = 3;
        Game settleAddedHonba(increasedHonba);
        settleAddedHonba.apply({Action::Win, 1, settleAddedHonba.state().reaction->tile});
        settleAddedHonba.apply({Action::Pass, 2, {}});
        settleAddedHonba.apply({Action::Pass, 3, {}});
        check(settleAddedHonba.state().wins[0].payments[0].points ==
              multiSettlement.state().wins[1].payments[0].points + 900);

        Game sameLiable(dragonSetup(-1));
        feedThirdDragon(sameLiable);
        for (int player : {2, 3}) {
            sameLiable.apply({Action::Draw, player, {}});
            sameLiable.apply(
                {Action::Discard, player, sameLiable.state().players[player].hand.drawn});
            passWindow(sameLiable);
        }
        sameLiable.apply({Action::Draw, 0, {}});
        TileId liableRonTile = 0;
        for (TileId tile : sameLiable.state().players[0].hand.concealed) {
            if (tileType(tile) == 11) {
                liableRonTile = tile;
                break;
            }
        }
        sameLiable.apply({Action::Discard, 0, liableRonTile});
        check(hasWin(sameLiable, 1));
        sameLiable.apply({Action::Win, 1, liableRonTile});
        sameLiable.apply({Action::Pass, 2, {}});
        sameLiable.apply({Action::Pass, 3, {}});
        check(sameLiable.state().wins[0].payments.size() == 1);
        check(sameLiable.state().wins[0].payments[0].from == 0 &&
              sameLiable.state().wins[0].payments[0].points == 32600);

        GameState stackedTsumoState = stackedState;
        stackedTsumoState.currentPlayer = 1;
        Game stackedTsumo(stackedTsumoState);
        stackedTsumo.apply({Action::Draw, 1, {}});
        stackedTsumo.apply({Action::Win, 1, stackedTsumo.state().players[1].hand.drawn});
        check(stackedTsumo.state().wins[0].score.yakuman == 3);
        int stackedTsumoPayer0 = 0, stackedTsumoPayer2 = 0, stackedTsumoPayer3 = 0;
        for (const Payment& payment : stackedTsumo.state().wins[0].payments) {
            if (payment.from == 0) {
                stackedTsumoPayer0 += payment.points;
            }
            if (payment.from == 2) {
                stackedTsumoPayer2 += payment.points;
            }
            if (payment.from == 3) {
                stackedTsumoPayer3 += payment.points;
            }
        }
        check(stackedTsumoPayer0 == 16100 && stackedTsumoPayer2 == 8100 &&
              stackedTsumoPayer3 == 72100);
        std::cout << "All round checks passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
