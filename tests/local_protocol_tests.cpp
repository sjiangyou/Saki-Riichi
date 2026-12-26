#include "Match.h"
#include "server/LocalProtocol.h"
#include <array>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
    void check(bool condition, const std::string& message) {
        if (!condition) {
            throw std::runtime_error(message);
        }
    }

    size_t occurrences(const std::string& text, const std::string& needle) {
        size_t count = 0;
        size_t position = 0;
        while ((position = text.find(needle, position)) != std::string::npos) {
            ++count;
            position += needle.size();
        }
        return count;
    }

    std::uint64_t versionOf(const std::string& snapshot) {
        size_t start = snapshot.find("\"version\":") + 10;
        check(start >= 10, "Snapshot has no version");
        return std::stoull(snapshot.substr(start));
    }

    size_t offerIdFor(const std::string& snapshot, const std::string& label) {
        size_t position = snapshot.find(label);
        check(position != std::string::npos, "Expected action was not offered: " + label);
        size_t start = snapshot.rfind("\"id\":", position) + 5;
        return std::stoul(snapshot.substr(start));
    }

    std::string offerDetails(const std::string& snapshot, const std::string& label) {
        size_t start = snapshot.find(label);
        check(start != std::string::npos, "Expected preview offer: " + label);
        size_t furiten = snapshot.find("\"furiten\":", start);
        check(furiten != std::string::npos, "Preview lacks Furiten state");
        return snapshot.substr(start, snapshot.find('}', furiten) - start + 1);
    }

    riichi::Match mixedWaitHand(bool furiten = false) {
        // Open 123m, concealed 789m 123p 23s 99p: 1s has chanta;
        // 4s has no ordinary Ron yaku. Draw and discard 5m.
        constexpr std::array<int, 13> dealer = {
            6, 7, 8, 9, 10, 11, 19, 20, 17, 17, 0, 1, 2
        };
        std::array<int, 34> copies{};
        std::vector<riichi::TileId> order;
        auto take = [&](int type) {
            order.push_back(static_cast<riichi::TileId>(type * 4 + copies[type]++));
        };
        for (int index = 0; index < 13; ++index) {
            take(dealer[index]);
            for (int player = 1; player < 4; ++player) {
                int filler = index == 0 && player == 1 ? 21 :
                             index == 0 && player == 2 ? 18 : 24;
                while (copies[filler] == 4) {
                    ++filler;
                }
                take(filler);
            }
        }
        take(4);
        for (int type = 0; type < 34; ++type) {
            while (copies[type] < 4) {
                take(type);
            }
        }
        riichi::GameState state{riichi::Wall(order)};
        for (int index = 0; index < 13; ++index) {
            for (riichi::Player& player : state.players) {
                player.hand.concealed.push_back(state.wall.draw());
            }
        }
        riichi::Hand& hand = state.players[0].hand;
        std::vector<riichi::TileId> called(hand.concealed.end() - 3,
                                          hand.concealed.end());
        hand.concealed.resize(10);
        hand.melds.push_back({riichi::MeldKind::Sequence, called, false, 3,
                              called.front()});
        riichi::TileId shownFour = state.players[1].hand.concealed.front();
        check(riichi::tileType(shownFour) == 21, "Visible fixture tile must be 4s");
        state.players[1].hand.concealed.erase(state.players[1].hand.concealed.begin());
        state.players[1].pond.push_back({shownFour, false});
        if (furiten) {
            riichi::TileId shownOne = state.players[2].hand.concealed.front();
            state.players[2].hand.concealed.erase(state.players[2].hand.concealed.begin());
            state.players[0].pond.push_back({shownOne, false});
        }
        check(furiten || state.players[0].pond.empty(), "Unexpected dealer pond in fixture");
        riichi::Game::validateIntegrity(state);
        return riichi::Match(riichi::Game(state), 139);
    }

    riichi::Match sevenPairsWaitHand(bool exhausted) {
        constexpr std::array<int, 13> dealer = {
            27, 27, 28, 28, 29, 29, 31, 31, 32, 32, 33, 33, 13
        };
        std::array<int, 34> copies{};
        std::vector<riichi::TileId> order;
        auto take = [&](int type) {
            order.push_back(static_cast<riichi::TileId>(type * 4 + copies[type]++));
        };
        for (int index = 0; index < 13; ++index) {
            take(dealer[index]);
            for (int player = 1; player < 4; ++player) {
                take(index == 12 ? 13 : index);
            }
        }
        take(8);
        for (int type = 0; type < 34; ++type) {
            while (copies[type] < 4) {
                take(type);
            }
        }
        riichi::GameState state{riichi::Wall(order)};
        for (int index = 0; index < 13; ++index) {
            for (riichi::Player& player : state.players) {
                player.hand.concealed.push_back(state.wall.draw());
            }
        }
        check(state.players[0].hand.concealed.back() == 52,
              "Seven-pairs wait fixture must hold the red 5p");
        if (exhausted) {
            for (int player = 1; player < 4; ++player) {
                riichi::TileId tile = state.players[player].hand.concealed.back();
                state.players[player].hand.concealed.pop_back();
                state.players[player].pond.push_back({tile, false});
            }
        }
        riichi::Game::validateIntegrity(state);
        return riichi::Match(riichi::Game(state), 140);
    }

    riichi::Match screenshotHand(bool temporaryFuriten = false) {
        // 567m 233445p 23s 77s waits on 1s or 4s after discarding 3m.
        constexpr std::array<int, 13> concealed = {
            4, 5, 6, 10, 11, 11, 12, 12, 13, 19, 20, 24, 24
        };
        std::array<int, 34> copies{};
        std::vector<riichi::TileId> order;
        auto take = [&](int type) {
            order.push_back(static_cast<riichi::TileId>(type * 4 + copies[type]++));
        };
        for (int index = 0; index < 13; ++index) {
            take(concealed[index]);
            for (int player = 1; player < 4; ++player) {
                int filler = 0;
                while (filler == 2 || copies[filler] == 4) {
                    ++filler;
                }
                take(filler);
            }
        }
        take(2); // Dealer's draw is the 3m that can be used for riichi.
        for (int type = 0; type < 34; ++type) {
            while (copies[type] < 4) {
                take(type);
            }
        }
        riichi::GameState state{riichi::Wall(order)};
        for (int index = 0; index < 13; ++index) {
            for (riichi::Player& player : state.players) {
                player.hand.concealed.push_back(state.wall.draw());
            }
        }
        state.players[0].temporaryFuriten = temporaryFuriten;
        riichi::Game::validateIntegrity(state);
        riichi::HandRules rules;
        check(rules.waits(state.players[0].hand) == std::vector<int>({18, 21}),
              "Screenshot hand must wait on 1s and 4s");
        return riichi::Match(riichi::Game(state), 123);
    }

    riichi::Match redCallHand() {
        constexpr std::array<int, 13> dealer = {
            27, 28, 29, 30, 31, 32, 33, 0, 1, 2, 9, 10, 11
        };
        constexpr std::array<int, 13> caller = {
            4, 4, 5, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16
        };
        std::array<int, 34> copies{};
        std::vector<riichi::TileId> order;
        auto take = [&](int type) {
            order.push_back(static_cast<riichi::TileId>(type * 4 + copies[type]++));
        };
        for (int index = 0; index < 13; ++index) {
            take(dealer[index]);
            take(caller[index]);
            for (int player = 2; player < 4; ++player) {
                int filler = 20;
                while (copies[filler] == 4) {
                    ++filler;
                }
                take(filler);
            }
        }
        take(3); // Dealer draws the 4m offered for Chii.
        for (int type = 0; type < 34; ++type) {
            while (copies[type] < 4) {
                take(type);
            }
        }
        riichi::GameState state{riichi::Wall(order)};
        for (int index = 0; index < 13; ++index) {
            for (riichi::Player& player : state.players) {
                player.hand.concealed.push_back(state.wall.draw());
            }
        }
        riichi::Game::validateIntegrity(state);
        return riichi::Match(riichi::Game(state), 456);
    }

    riichi::Match ankanHand() {
        constexpr std::array<int, 13> dealer = {
            0, 0, 0, 0, 3, 4, 5, 9, 10, 11, 18, 19, 20
        };
        std::array<int, 34> copies{};
        std::vector<riichi::TileId> order;
        auto take = [&](int type) {
            order.push_back(static_cast<riichi::TileId>(type * 4 + copies[type]++));
        };
        for (int index = 0; index < 13; ++index) {
            take(dealer[index]);
            for (int player = 1; player < 4; ++player) {
                int filler = 21;
                while (filler == 24 || copies[filler] == 4) {
                    ++filler;
                }
                take(filler);
            }
        }
        take(24);
        for (int type = 0; type < 34; ++type) {
            while (copies[type] < 4) {
                take(type);
            }
        }
        riichi::GameState state{riichi::Wall(order)};
        for (int index = 0; index < 13; ++index) {
            for (riichi::Player& player : state.players) {
                player.hand.concealed.push_back(state.wall.draw());
            }
        }
        riichi::Game::validateIntegrity(state);
        return riichi::Match(riichi::Game(state), 789);
    }

    riichi::Match winningHand(bool riichiDeclared = false) {
        const std::array<int, 13> winner = {
            0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31
        };
        std::array<int, 34> copies{};
        std::vector<riichi::TileId> order;
        auto take = [&](int type) {
            check(copies[type] < 4, "Winning fixture has too many copies of a tile");
            order.push_back(static_cast<riichi::TileId>(type * 4 + copies[type]++));
        };
        for (int index = 0; index < 13; ++index) {
            take(winner[index]);
            take(index);
            take(18 + index);
            take(index);
        }
        take(31);
        for (int type = 0; type < 34; ++type) {
            while (copies[type] < 4) {
                take(type);
            }
        }
        riichi::GameState state{riichi::Wall(order)};
        for (int index = 0; index < 13; ++index) {
            for (riichi::Player& player : state.players) {
                player.hand.concealed.push_back(state.wall.draw());
            }
        }
        state.openingInterrupted = true;
        state.players[0].riichi = riichiDeclared;
        riichi::Game::validateIntegrity(state);
        riichi::MatchRules rules;
        rules.pauseBetweenHands = true;
        return riichi::Match(riichi::Game(state), 321, rules);
    }

    riichi::Match ronAndPonHand() {
        const std::array<int, 13> caller = {
            0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 31, 31
        };
        std::array<int, 34> copies{};
        std::vector<riichi::TileId> order;
        auto take = [&](int type) {
            check(copies[type] < 4, "Ron fixture has too many copies of a tile");
            order.push_back(static_cast<riichi::TileId>(type * 4 + copies[type]++));
        };
        for (int index = 0; index < 13; ++index) {
            take(index);
            take(caller[index]);
            take(18 + index);
            take(index);
        }
        take(31);
        for (int type = 0; type < 34; ++type) {
            while (copies[type] < 4) {
                take(type);
            }
        }
        riichi::GameState state{riichi::Wall(order)};
        for (int index = 0; index < 13; ++index) {
            for (riichi::Player& player : state.players) {
                player.hand.concealed.push_back(state.wall.draw());
            }
        }
        state.openingInterrupted = true;
        riichi::Game::validateIntegrity(state);
        riichi::MatchRules rules;
        rules.pauseBetweenHands = true;
        return riichi::Match(riichi::Game(state), 654, rules);
    }

    riichi::Match exhaustiveHand() {
        riichi::Match opening = winningHand();
        riichi::Game game = opening.game();
        for (int step = 0; step < 400 && game.state().phase != riichi::Phase::DrawReveal;
             ++step) {
            const riichi::GameState& state = game.state();
            if (state.phase == riichi::Phase::Draw) {
                game.apply({riichi::Action::Draw, state.currentPlayer, {}});
            } else if (state.phase == riichi::Phase::Discard) {
                game.apply({riichi::Action::Discard, state.currentPlayer,
                            state.players[state.currentPlayer].hand.drawn});
            } else if (state.phase == riichi::Phase::Reaction) {
                int source = state.reaction->discarder;
                for (int player = 0; player < 4; ++player) {
                    if (player != source && game.state().phase == riichi::Phase::Reaction) {
                        game.apply({riichi::Action::Pass, player, {}});
                    }
                }
            } else {
                break;
            }
        }
        check(game.state().phase == riichi::Phase::DrawReveal &&
                  game.state().drawReveal->structuralTenpai[0],
              "Exhaustive fixture must offer a tenpai choice to East");
        riichi::MatchRules rules;
        rules.pauseBetweenHands = true;
        return riichi::Match(std::move(game), 987, rules);
    }
} // namespace

int main() {
    try {
        for (bool furiten : {false, true}) {
            riichi::local::Service preview(mixedWaitHand(furiten));
            std::string owner = preview.snapshot(preview.codes()[0]).body;
            std::string discard = offerDetails(owner,
                "\"kind\":\"discard\",\"label\":\"Discard 5m\"");
            std::string expected = std::string("\"waits\":[{\"type\":18,\"unseen\":") +
                (furiten ? "3" : "4") +
                ",\"noYaku\":false},{\"type\":21,\"unseen\":3,\"noYaku\":true}]";
            check(discard.find(expected) !=
                      std::string::npos,
                  "Wait preview must distinguish each wait's yaku and visible count: " +
                      std::string(furiten ? "furiten: " : "clear: ") + discard);
            check(discard.find(furiten ? "\"furiten\":true" :
                                         "\"furiten\":false") != std::string::npos,
                  "Furiten preview must use the resulting hand state");
            check(preview.snapshot(preview.codes()[1]).body.find("\"waits\":[{") ==
                      std::string::npos,
                  "Private wait previews leaked to another seat");
        }
        for (bool exhausted : {false, true}) {
            riichi::local::Service preview(sevenPairsWaitHand(exhausted));
            std::string owner = preview.snapshot(preview.codes()[0]).body;
            std::string discard = offerDetails(owner,
                "\"kind\":\"discard\",\"label\":\"Discard 9m\"");
            check(discard.find(std::string("\"waits\":[{\"type\":13,\"unseen\":") +
                               (exhausted ? "0" : "3") +
                               ",\"noYaku\":false}]") != std::string::npos,
                  "Seven-pairs preview must count the red five and retain zero waits: " +
                      discard);
        }
        for (bool show : {true, false}) {
            riichi::local::Service draw(exhaustiveHand());
            std::string before = draw.snapshot(draw.codes()[0]).body;
            check(before.find("\"phase\":\"drawReveal\"") != std::string::npos &&
                      before.find("\"kind\":\"tenpai\"") != std::string::npos &&
                      before.find("\"kind\":\"pass\"") != std::string::npos,
                  "Tenpai player must choose before the result screen");
            for (int seat = 0; seat < 4; ++seat) {
                std::string seatView = draw.snapshot(draw.codes()[seat]).body;
                std::string selected = seat == 0 && show ?
                    "\"kind\":\"tenpai\"" : "\"kind\":\"pass\"";
                if (seatView.find(selected) == std::string::npos) {
                    continue;
                }
                riichi::local::Response choice = draw.submit(
                    draw.codes()[seat], versionOf(seatView),
                    "draw-choice-" + std::to_string(seat), offerIdFor(seatView, selected));
                check(choice.status == 200, "Exhaustive draw choice failed");
            }
            std::string result = draw.snapshot(draw.codes()[1]).body;
            check(result.find("\"phase\":\"ended\"") != std::string::npos,
                  "Exhaustive draw did not settle after all choices");
            check(result.find(show ? "\"waits\":[[31]," :
                                   "\"waits\":[[],[],[],[]]") != std::string::npos,
                  "Waits were disclosed for the wrong tenpai decision");
            size_t seatList = result.find("\"seats\":[");
            size_t firstHand = result.find("\"hand\":[", seatList);
            size_t firstFace = result.find("\"face\":", firstHand);
            check(result.compare(firstFace, show ? 8 : 11,
                                 show ? "\"face\":{" : "\"face\":null") == 0,
                  "Tenpai hand visibility did not follow the player's choice");
        }
        riichi::local::Service automaticTsumo(winningHand());
        riichi::local::Response automaticWin = automaticTsumo.setAutomation(
            automaticTsumo.codes()[0], true, false);
        check(automaticWin.status == 200 &&
                  automaticWin.body.find("\"phase\":\"ended\"") != std::string::npos &&
                  automaticWin.body.find("\"tsumo\":true") != std::string::npos &&
                  automaticWin.body.find("\"uraIndicators\":[]") != std::string::npos,
              "Auto-win did not declare an available Tsumo");
        riichi::local::Service riichiWin(winningHand(true));
        check(riichiWin.snapshot(riichiWin.codes()[1]).body.find(
                  "\"uraIndicators\":[]") != std::string::npos,
              "Ura dora indicators leaked before the win");
        riichi::local::Response revealedUra = riichiWin.setAutomation(
            riichiWin.codes()[0], true, false);
        check(revealedUra.status == 200 &&
                  revealedUra.body.find("\"phase\":\"ended\"") != std::string::npos &&
                  revealedUra.body.find("\"uraIndicators\":[{") != std::string::npos &&
                  riichiWin.snapshot(riichiWin.codes()[1]).body.find(
                      "\"uraIndicators\":[{") != std::string::npos,
              "All seats must see revealed ura indicators after a Riichi win");
        check(automaticTsumo.snapshot(automaticTsumo.codes()[0]).body.find(
                  "\"autoWin\":true") != std::string::npos &&
                  automaticTsumo.snapshot(automaticTsumo.codes()[1]).body.find(
                      "\"autoWin\":true") == std::string::npos,
              "Auto-win setting was not kept private for its seat");
        riichi::local::Service mixedChoices(ronAndPonHand());
        riichi::local::Response mixedStart = mixedChoices.snapshot(mixedChoices.codes()[0]);
        check(mixedChoices.submit(
            mixedChoices.codes()[0], versionOf(mixedStart.body), "mixed-fixture-discard",
            offerIdFor(mixedStart.body,
                       "\"kind\":\"discard\",\"label\":\"Discard Wh\"")).status == 200,
            "Could not open the mixed Ron and Pon reaction");
        std::string mixedOffers = mixedChoices.snapshot(mixedChoices.codes()[1]).body;
        check(mixedOffers.find("\"kind\":\"ron\"") != std::string::npos &&
                  mixedOffers.find("\"kind\":\"pon\"") != std::string::npos,
              "Mixed reaction fixture must offer both Ron and Pon");
        riichi::local::Service manualRon(ronAndPonHand());
        check(manualRon.setAutomation(manualRon.codes()[1], false, true).status == 200,
              "Could not enable Auto-decline calls");
        riichi::local::Response manualStart = manualRon.snapshot(manualRon.codes()[0]);
        riichi::local::Response manualDiscard = manualRon.submit(
            manualRon.codes()[0], versionOf(manualStart.body), "ron-fixture-discard",
            offerIdFor(manualStart.body, "\"kind\":\"discard\",\"label\":\"Discard Wh\""));
        check(manualDiscard.status == 200, "Could not offer the winning White dragon");
        std::string ronChoices = manualRon.snapshot(manualRon.codes()[1]).body;
        check(ronChoices.find("\"kind\":\"ron\"") != std::string::npos &&
                  ronChoices.find("\"kind\":\"pass\"") != std::string::npos &&
                  ronChoices.find("\"kind\":\"pon\"") == std::string::npos &&
                  ronChoices.find("\"phase\":\"reaction\"") != std::string::npos,
              "Auto-decline calls must leave Ron and Pass available");
        riichi::local::Response chosenRon = manualRon.submit(
            manualRon.codes()[1], versionOf(ronChoices), "manual-ron-with-auto-decline",
            offerIdFor(ronChoices, "\"kind\":\"ron\""));
        check(chosenRon.status == 200 &&
                  chosenRon.body.find("\"phase\":\"ended\"") != std::string::npos,
              "Auto-decline calls blocked a manual Ron");
        riichi::local::Service automaticRon(ronAndPonHand());
        check(automaticRon.setAutomation(automaticRon.codes()[1], true, true).status == 200,
              "Could not enable both automatic choices");
        riichi::local::Response automaticStart = automaticRon.snapshot(automaticRon.codes()[0]);
        riichi::local::Response automaticDiscard = automaticRon.submit(
            automaticRon.codes()[0], versionOf(automaticStart.body), "auto-ron-discard",
            offerIdFor(automaticStart.body, "\"kind\":\"discard\",\"label\":\"Discard Wh\""));
        check(automaticDiscard.status == 200 &&
                  automaticDiscard.body.find("\"phase\":\"ended\"") != std::string::npos &&
                  automaticDiscard.body.find("\"tsumo\":false") != std::string::npos,
              "Auto-win must choose Ron ahead of Auto-decline calls");
        riichi::local::Service winning(winningHand());
        riichi::local::Response winningStart = winning.snapshot(winning.codes()[0]);
        check(winningStart.body.find("\"kind\":\"tsumo\"") != std::string::npos,
              "Winning fixture must offer tsumo");
        size_t tsumoLabel = winningStart.body.find("\"kind\":\"tsumo\"");
        size_t tsumoIdStart = winningStart.body.rfind("\"id\":", tsumoLabel) + 5;
        size_t tsumoId = std::stoul(winningStart.body.substr(tsumoIdStart));
        size_t winningVersion = std::stoul(winningStart.body.substr(
            winningStart.body.find("\"version\":") + 10));
        riichi::local::Response settled = winning.submit(winning.codes()[0], winningVersion,
                                                          "win-fixture", tsumoId);
        check(settled.status == 200 && settled.body.find("\"resultPending\":true") !=
                  std::string::npos, "Win must wait for confirmations");
        check(settled.body.find("\"winningTile\":{\"type\":31") != std::string::npos,
              "Winning tile must be sent to the result screen");
        check(settled.body.find("\"yaku\":[{") != std::string::npos,
              "Win must include scored yaku");
        check(settled.body.find("\"payments\":[{") != std::string::npos,
              "Win must include payments");
        for (int seat = 0; seat < 4; ++seat) {
            riichi::local::Response enabled = winning.setAutomation(
                winning.codes()[seat], true, true);
            check(enabled.status == 200 &&
                      enabled.body.find("\"autoWin\":true,\"autoDeclineCalls\":true") !=
                          std::string::npos,
                  "Result-screen automation settings did not turn on");
        }
        for (int seat = 0; seat < 4; ++seat) {
            riichi::local::Response before = winning.snapshot(winning.codes()[seat]);
            size_t version = std::stoul(before.body.substr(before.body.find("\"version\":") + 10));
            check(before.body.find("\"kind\":\"confirmResult\"") != std::string::npos,
                  "Each seat must be able to confirm");
            riichi::local::Response after = winning.submit(winning.codes()[seat], version,
                                                             "confirm-" + std::to_string(seat), 0);
            check(after.status == 200, "Confirmation failed");
            check(after.body.find("\"phase\":\"ended\"") != std::string::npos ==
                      (seat < 3), "Hand advanced before all players confirmed");
            if (seat < 3) {
                check(winning.snapshot(winning.codes()[seat]).body.find(
                          "\"kind\":\"confirmResult\"") == std::string::npos,
                      "Confirmed seat still has a confirmation action");
                check(winning.snapshot(winning.codes()[seat]).body.find(
                          "\"autoWin\":true,\"autoDeclineCalls\":true") !=
                          std::string::npos,
                      "Automation reset before the next hand began");
            }
        }
        for (int seat = 0; seat < 4; ++seat) {
            check(winning.snapshot(winning.codes()[seat]).body.find(
                      "\"autoWin\":false,\"autoDeclineCalls\":false") !=
                      std::string::npos,
                  "Automation settings must reset when the next hand starts");
        }
        riichi::local::Service service(screenshotHand());
        riichi::local::Response response = service.snapshot(service.codes()[0]);
        check(response.status == 200, "Seat view failed");
        check(response.body.find("\"phase\":\"discard\"") != std::string::npos,
              "Dealer draw was not automatic");
        check(response.body.find("\"kind\":\"riichi\",\"label\":\"Riichi: discard 3m\","
                                 "\"tileIndex\":13") != std::string::npos,
              "Screenshot hand must offer Riichi with 3m");
        std::string riichiPreview = offerDetails(response.body,
            "\"kind\":\"riichi\",\"label\":\"Riichi: discard 3m\"");
        check(riichiPreview.find("\"type\":18") != std::string::npos &&
                  riichiPreview.find("\"type\":21") != std::string::npos &&
                  riichiPreview.find("\"noYaku\":true") == std::string::npos,
              "Riichi preview must count Riichi as a guaranteed yaku");
        check(service.snapshot(service.codes()[1]).body.find("\"kind\":\"riichi\"") ==
                  std::string::npos,
              "Another seat received the dealer's Riichi choice");
        size_t label = response.body.find("\"kind\":\"riichi\",\"label\":\"Riichi: discard 3m\"");
        size_t idStart = response.body.rfind("\"id\":", label) + 5;
        size_t idEnd = response.body.find(',', idStart);
        size_t versionStart = response.body.find("\"version\":") + 10;
        size_t versionEnd = response.body.find(',', versionStart);
        size_t offerId = std::stoul(response.body.substr(idStart, idEnd - idStart));
        std::uint64_t version = std::stoull(
            response.body.substr(versionStart, versionEnd - versionStart));
        riichi::local::Response declared = service.submit(
            service.codes()[0], version, "screenshot-riichi", offerId);
        check(declared.status == 200,
              "Riichi action was rejected: " + declared.body);
        check(declared.body.find("\"pendingRiichi\":true") != std::string::npos &&
                  declared.body.find("\"riichiPot\":0") != std::string::npos &&
                  declared.body.find("\"riichi\":false") != std::string::npos,
              "Declaration must be public before Riichi is accepted");
        check(occurrences(declared.body, "\"riichiDeclaration\":true") == 1,
              "Pending Riichi discard needs a persistent pond marker");
        check(occurrences(declared.body, "\"tsumogiri\":true") == 1,
              "Discarding the drawn Riichi tile must be marked Tsumogiri");
        for (int seat = 1; seat < 4; ++seat) {
            check(service.snapshot(service.codes()[seat]).body.find(
                      "\"pendingRiichi\":true") != std::string::npos,
                  "A reacting seat did not see the pending Riichi declaration");
        }
        riichi::local::Response caller = service.snapshot(service.codes()[1]);
        check(occurrences(caller.body, "\"label\":\"Chii (1m, 2m)\"") == 1,
              "Equivalent physical Chii choices must have one offer: " + caller.body);
        for (int seat = 1; seat < 4; ++seat) {
            riichi::local::Response reaction = service.snapshot(service.codes()[seat]);
            size_t pass = reaction.body.find("\"kind\":\"pass\"");
            if (pass == std::string::npos) {
                continue;
            }
            size_t passStart = reaction.body.rfind("\"id\":", pass) + 5;
            size_t passEnd = reaction.body.find(',', passStart);
            size_t reactionVersionStart = reaction.body.find("\"version\":") + 10;
            size_t reactionVersionEnd = reaction.body.find(',', reactionVersionStart);
            size_t passId = std::stoul(reaction.body.substr(passStart, passEnd - passStart));
            std::uint64_t reactionVersion = std::stoull(
                reaction.body.substr(reactionVersionStart,
                                     reactionVersionEnd - reactionVersionStart));
            riichi::local::Response passed = service.submit(
                service.codes()[seat], reactionVersion,
                "screenshot-pass-" + std::to_string(seat), passId);
            check(passed.status == 200, "Reaction pass was rejected: " + passed.body);
        }
        riichi::local::Response accepted = service.snapshot(service.codes()[0]);
        check(accepted.body.find("\"riichiPot\":1000") != std::string::npos,
              "Riichi declaration with 3m did not complete: " + accepted.body);
        check(accepted.body.find("\"pendingRiichi\":true") == std::string::npos &&
                  accepted.body.find("\"riichi\":true") != std::string::npos,
              "Accepted Riichi must replace the pending declaration");
        check(occurrences(accepted.body, "\"riichiDeclaration\":true") == 1,
              "Accepted Riichi discard lost its sideways marker");
        riichi::local::Service furitenService(screenshotHand(true));
        std::string furitenOwner = furitenService.snapshot(furitenService.codes()[0]).body;
        std::string furitenOther = furitenService.snapshot(furitenService.codes()[1]).body;
        size_t ownerSeats = furitenOwner.find("\"seats\":[");
        size_t otherSeats = furitenOther.find("\"seats\":[");
        check(furitenOwner.find("\"furiten\":true", ownerSeats) <
                  furitenOwner.find("\"furiten\":false", ownerSeats),
              "The affected player did not see their Furiten status");
        check(furitenOther.compare(furitenOther.find("\"furiten\":", otherSeats),
                                   14, "\"furiten\":null") == 0,
              "Another seat received private Furiten status");
        riichi::local::Service ankanService(ankanHand());
        riichi::local::Response ankanView = ankanService.snapshot(ankanService.codes()[0]);
        const std::string ankanLabel = "\"kind\":\"kan\",\"label\":\"Declare kan with 1m\"";
        check(occurrences(ankanView.body, ankanLabel) == 1,
              "Equivalent Ankan commands must have one offer");
        size_t ankan = ankanView.body.find(ankanLabel);
        size_t ankanIdStart = ankanView.body.rfind("\"id\":", ankan) + 5;
        size_t ankanIdEnd = ankanView.body.find(',', ankanIdStart);
        size_t ankanVersionStart = ankanView.body.find("\"version\":") + 10;
        size_t ankanVersionEnd = ankanView.body.find(',', ankanVersionStart);
        riichi::local::Response declaredAnkan = ankanService.submit(
            ankanService.codes()[0],
            std::stoull(ankanView.body.substr(ankanVersionStart,
                                               ankanVersionEnd - ankanVersionStart)),
            "single-ankan",
            std::stoul(ankanView.body.substr(ankanIdStart, ankanIdEnd - ankanIdStart)));
        check(declaredAnkan.status == 200,
              "The retained Ankan command was rejected: " + declaredAnkan.body);
        riichi::local::Service redService(redCallHand());
        riichi::local::Response redStart = redService.snapshot(redService.codes()[0]);
        size_t discard = redStart.body.find(
            "\"kind\":\"discard\",\"label\":\"Discard 4m\"");
        check(discard != std::string::npos, "Dealer could not discard the 4m fixture tile");
        size_t discardStart = redStart.body.rfind("\"id\":", discard) + 5;
        size_t discardEnd = redStart.body.find(',', discardStart);
        size_t redVersionStart = redStart.body.find("\"version\":") + 10;
        size_t redVersionEnd = redStart.body.find(',', redVersionStart);
        riichi::local::Response redDiscard = redService.submit(
            redService.codes()[0],
            std::stoull(redStart.body.substr(redVersionStart,
                                             redVersionEnd - redVersionStart)),
            "red-fixture-discard",
            std::stoul(redStart.body.substr(discardStart, discardEnd - discardStart)));
        check(redDiscard.status == 200, "Fixture 4m discard failed");
        std::string redChoices = redService.snapshot(redService.codes()[1]).body;
        check(occurrences(redChoices, "\"tsumogiri\":true") == 1,
              "An opponent must see that the offered tile was Tsumogiri");
        check(redChoices.find("\"pendingRiichi\":false") != std::string::npos,
              "An ordinary discard was marked as a Riichi declaration");
        check(occurrences(redChoices, "\"label\":\"Chii (5m red, 6m)\"") == 1 &&
                  occurrences(redChoices, "\"label\":\"Chii (5m, 6m)\"") == 1,
              "Red and normal five calls must remain distinct: " + redChoices);
        riichi::local::Service tedashiService(redCallHand());
        riichi::local::Response tedashiStart = tedashiService.snapshot(
            tedashiService.codes()[0]);
        riichi::local::Response tedashiDiscard = tedashiService.submit(
            tedashiService.codes()[0], versionOf(tedashiStart.body), "tedashi-fixture-discard",
            offerIdFor(tedashiStart.body,
                       "\"kind\":\"discard\",\"label\":\"Discard 1m\""));
        check(tedashiDiscard.status == 200 &&
                  occurrences(tedashiDiscard.body, "\"tsumogiri\":false") == 1 &&
                  occurrences(tedashiService.snapshot(tedashiService.codes()[1]).body,
                              "\"tsumogiri\":false") == 1,
              "Discarding a tile from the hand must show Tedashi to all seats");
        riichi::local::Service decline(redCallHand());
        riichi::local::Response declineStart = decline.snapshot(decline.codes()[0]);
        riichi::local::Response declineDiscard = decline.submit(
            decline.codes()[0], versionOf(declineStart.body), "decline-fixture-discard",
            offerIdFor(declineStart.body,
                       "\"kind\":\"discard\",\"label\":\"Discard 4m\""));
        check(declineDiscard.status == 200, "Could not open a Chii reaction");
        riichi::local::Response declined = decline.setAutomation(decline.codes()[1], false, true);
        check(declined.status == 200 &&
                  declined.body.find("\"phase\":\"reaction\"") == std::string::npos &&
                  decline.snapshot(decline.codes()[1]).body.find(
                      "\"autoDeclineCalls\":true") != std::string::npos,
              "Enabling Auto-decline during a call window did not pass");
        size_t normalCall = redChoices.find(
            "\"kind\":\"chii\",\"label\":\"Chii (5m, 6m)\"");
        size_t callStart = redChoices.rfind("\"id\":", normalCall) + 5;
        size_t callEnd = redChoices.find(',', callStart);
        size_t callVersionStart = redChoices.find("\"version\":") + 10;
        size_t callVersionEnd = redChoices.find(',', callVersionStart);
        riichi::local::Response called = redService.submit(
            redService.codes()[1],
            std::stoull(redChoices.substr(callVersionStart,
                                          callVersionEnd - callVersionStart)),
            "normal-five-chii",
            std::stoul(redChoices.substr(callStart, callEnd - callStart)));
        check(called.status == 200, "Deduplicated Chii action was rejected: " + called.body);
        std::cout << "Local Riichi offer for the screenshot hand passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
