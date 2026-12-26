#include "LocalProtocol.h"
#include "Tile.h"
#include <algorithm>
#include <cctype>
#include <iomanip>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <sys/random.h>

namespace riichi::local {
    namespace {
        void randomBytes(void* target, size_t count) {
            unsigned char* next = static_cast<unsigned char*>(target);
            while (count > 0) {
                ssize_t received = getrandom(next, count, 0);
                if (received <= 0) {
                    throw std::runtime_error("Unable to obtain server randomness");
                }
                next += received;
                count -= static_cast<size_t>(received);
            }
        }

        std::string randomCode() {
            std::array<unsigned char, 16> bytes{};
            randomBytes(bytes.data(), bytes.size());
            std::ostringstream output;
            for (unsigned char byte : bytes) {
                output << std::hex << std::setfill('0') << std::setw(2)
                       << static_cast<int>(byte);
            }
            return output.str();
        }

        void jsonString(std::ostream& output, const std::string& value) {
            output << '"';
            for (unsigned char character : value) {
                if (character == '"' || character == '\\') {
                    output << '\\' << character;
                } else if (character < 0x20) {
                    output << "\\u" << std::hex << std::setfill('0') << std::setw(4)
                           << static_cast<int>(character) << std::dec;
                } else {
                    output << character;
                }
            }
            output << '"';
        }

        void faceJson(std::ostream& output, const TileFace& face) {
            output << "{\"type\":" << face.type << ",\"red\":";
            if (face.red) {
                output << (*face.red ? "true" : "false");
            } else {
                output << "null";
            }
            output << '}';
        }

        void tileJson(std::ostream& output, const TileView& tile) {
            output << "{\"face\":";
            if (tile.face) {
                faceJson(output, *tile.face);
            } else {
                output << "null";
            }
            output << ",\"faceDown\":" << (tile.faceDown ? "true" : "false")
                   << ",\"riichiDeclaration\":"
                   << (tile.riichiDeclaration ? "true" : "false")
                   << ",\"tsumogiri\":";
            if (tile.tsumogiri) {
                output << (*tile.tsumogiri ? "true" : "false");
            } else {
                output << "null";
            }
            output << '}';
        }

        template<typename T, typename Writer>
        void arrayJson(std::ostream& output, const T& items, Writer write) {
            output << '[';
            bool first = true;
            for (const auto& item : items) {
                if (!first) {
                    output << ',';
                }
                first = false;
                write(output, item);
            }
            output << ']';
        }

        const char* phaseName(Phase phase) {
            switch (phase) {
                case Phase::Draw: return "draw";
                case Phase::Discard: return "discard";
                case Phase::Reaction: return "reaction";
                case Phase::DrawReveal: return "drawReveal";
                case Phase::Ended: return "ended";
                default: return "unsupported";
            }
        }

        const char* endName(EndReason reason) {
            switch (reason) {
                case EndReason::Win: return "win";
                case EndReason::ExhaustiveDraw: return "exhaustiveDraw";
                case EndReason::FourRiichi: return "fourRiichi";
                case EndReason::FourKans: return "fourKans";
                case EndReason::NineTerminals: return "nineTerminals";
                case EndReason::FourWinds: return "fourWinds";
                default: return "none";
            }
        }

        const char* meldName(MeldKind kind) {
            switch (kind) {
                case MeldKind::Sequence: return "chii";
                case MeldKind::Triplet: return "pon";
                case MeldKind::Quad: return "kan";
                default: return "other";
            }
        }

        std::string tileLabel(TileId tile) {
            return tileName(tile);
        }

        std::string responseJson(const std::string& message) {
            std::ostringstream output;
            output << "{\"error\":";
            jsonString(output, message);
            output << '}';
            return output.str();
        }
    } // namespace

    Service::Service() : Service([&] {
        std::uint32_t seed;
        randomBytes(&seed, sizeof(seed));
        MatchRules rules;
        rules.pauseBetweenHands = true;
        return Match(seed, rules);
    }()) {
    }

    Service::Service(std::array<std::string, 4> names) : Service([&] {
        std::uint32_t seed;
        randomBytes(&seed, sizeof(seed));
        MatchRules rules;
        rules.pauseBetweenHands = true;
        return Match(seed, rules);
    }(), std::move(names)) {
    }

    Service::Service(Match initialMatch, std::array<std::string, 4> names)
        : match_(std::move(initialMatch)), names_(std::move(names)) {
        for (std::string& code : codes_) {
            code = randomCode();
        }
        advanceForcedActions();
    }

    int Service::seatFor(const std::string& code) const {
        for (int seat = 0; seat < 4; ++seat) {
            if (codes_[seat] == code) {
                return seat;
            }
        }
        return -1;
    }

    void Service::advanceForcedActions() {
        for (;;) {
            const GameState& state = match_.game().state();
            if (state.phase == Phase::Draw) {
                int seat = state.currentPlayer;
                std::vector<Offer> choices = offersFor(seat);
                if (choices.size() == 1 && choices.front().command.action == Action::Draw) {
                    match_.apply(choices.front().command);
                    ++version_;
                    continue;
                }
            }
            if (state.phase == Phase::Discard && autoWin_[state.currentPlayer] &&
                match_.game().canTsumo(state.currentPlayer)) {
                int seat = state.currentPlayer;
                match_.apply({Action::Win, seat, state.players[seat].hand.drawn});
                ++version_;
                continue;
            }
            if (state.phase != Phase::Reaction) {
                break;
            }
            bool advanced = false;
            for (int seat = 0; seat < 4; ++seat) {
                if (match_.game().state().phase != Phase::Reaction) {
                    break;
                }
                std::vector<Command> choices = match_.game().legalReactions(seat);
                std::vector<Command>::const_iterator ron = std::find_if(
                    choices.begin(), choices.end(), [](const Command& command) {
                        return command.action == Action::Win;
                    });
                std::vector<Command>::const_iterator pass = std::find_if(
                    choices.begin(), choices.end(), [](const Command& command) {
                        return command.action == Action::Pass;
                    });
                if (autoWin_[seat] && ron != choices.end()) {
                    match_.apply(*ron);
                    ++version_;
                    advanced = true;
                } else if (pass != choices.end() &&
                           ((autoDeclineCalls_[seat] && ron == choices.end()) ||
                            choices.size() == 1)) {
                    match_.apply(*pass);
                    ++version_;
                    advanced = true;
                }
            }
            if (!advanced) {
                break;
            }
        }
    }

    std::vector<Service::Offer> Service::offersFor(int seat) const {
        std::vector<Offer> offers;
        if (match_.finished()) {
            return offers;
        }
        const Game& game = match_.game();
        const GameState& state = game.state();
        const Hand& hand = state.players[seat].hand;
        auto add = [&](Command command, std::string kind, std::string label,
                       int tileIndex = -1) {
            offers.push_back({std::move(command), std::move(kind), std::move(label),
                              tileIndex, false, {}, false});
        };
        auto attachWaits = [&](Offer& offer, const Match& candidate, bool assumeRiichi) {
            std::vector<WaitYakuPreview> waits =
                candidate.game().waitYakuPreview(seat, assumeRiichi);
            if (waits.empty()) {
                return;
            }
            const GameView view = candidate.viewFor(seat).game;
            std::array<int, 34> unseen;
            unseen.fill(4);
            auto countFace = [&](const TileFace& face) {
                if (face.type >= 0 && face.type < 34) {
                    --unseen[face.type];
                }
            };
            for (const TileFace& indicator : view.doraIndicators) {
                countFace(indicator);
            }
            for (const SeatView& player : view.seats) {
                for (const TileView& tile : player.hand) {
                    if (tile.face) {
                        countFace(*tile.face);
                    }
                }
                for (const TileView& tile : player.pond) {
                    if (tile.face) {
                        countFace(*tile.face);
                    }
                }
                for (const MeldView& meld : player.melds) {
                    for (const TileFace& tile : meld.tiles) {
                        countFace(tile);
                    }
                }
                for (const TileFace& tile : player.kita) {
                    countFace(tile);
                }
            }
            offer.furiten = candidate.game().isFuriten(seat);
            for (const WaitYakuPreview& wait : waits) {
                offer.waits.push_back({wait.type, std::max(0, unseen[wait.type]),
                                       wait.noYaku});
            }
        };
        if (match_.awaitingAdvance()) {
            if (!resultConfirmed_[seat]) {
                offers.push_back({{Action::Pass, seat, {}}, "confirmResult",
                                  "Confirm result", -1, true, {}, false});
            }
            return offers;
        }
        if (state.phase == Phase::Draw) {
            if (state.currentPlayer == seat) {
                add({Action::Draw, seat, {}}, "draw", "Draw tile");
            }
        } else if (state.phase == Phase::Discard && state.currentPlayer == seat) {
            MatchView view = match_.viewFor(seat);
            const std::vector<size_t>& display = view.game.seats[seat].displayToConcealedIndex;
            for (size_t index = 0; index < display.size(); ++index) {
                TileId tile = hand.concealed[display[index]];
                Command command{Action::Discard, seat, tile};
                try {
                    Match candidate = match_;
                    candidate.apply(command);
                    add(command, "discard", "Discard " + tileLabel(tile),
                        static_cast<int>(index));
                    attachWaits(offers.back(), candidate, false);
                } catch (const std::exception&) {
                    // The engine is the authority for kuikae and riichi restrictions.
                }
            }
            for (TileId tile : game.legalRiichiDiscards(seat)) {
                std::vector<TileId>::const_iterator position =
                    std::find(hand.concealed.begin(), hand.concealed.end(), tile);
                size_t concealed = static_cast<size_t>(position - hand.concealed.begin());
                std::vector<size_t>::const_iterator shown =
                    std::find(display.begin(), display.end(), concealed);
                Command command{Action::Riichi, seat, tile};
                Match candidate = match_;
                candidate.apply(command);
                add(command, "riichi", "Riichi: discard " + tileLabel(tile),
                    static_cast<int>(shown - display.begin()));
                attachWaits(offers.back(), candidate, true);
            }
            std::set<int> shownAnkanTypes;
            for (const Command& command : game.legalKans(seat)) {
                if (state.mode == GameMode::Ordinary && command.action == Action::Ankan &&
                    !shownAnkanTypes.insert(tileType(*command.tile)).second) {
                    continue;
                }
                add(command, "kan", "Declare kan with " + tileLabel(*command.tile));
            }
            if (game.canTsumo(seat)) {
                add({Action::Win, seat, hand.drawn}, "tsumo", "Declare tsumo");
            }
            if (game.canNineTerminals(seat)) {
                add({Action::NineTerminals, seat, {}}, "abort", "Nine terminals draw");
            }
        } else if (state.phase == Phase::Reaction) {
            MatchView view = match_.viewFor(seat);
            const SeatView& seatView = view.game.seats[seat];
            auto redOf = [&](TileId tile) {
                std::vector<TileId>::const_iterator owned =
                    std::find(hand.concealed.begin(), hand.concealed.end(), tile);
                if (owned == hand.concealed.end()) {
                    throw std::logic_error("Reaction tile is not in the player's hand");
                }
                size_t concealed = static_cast<size_t>(owned - hand.concealed.begin());
                std::vector<size_t>::const_iterator shown = std::find(
                    seatView.displayToConcealedIndex.begin(),
                    seatView.displayToConcealedIndex.end(), concealed);
                if (shown == seatView.displayToConcealedIndex.end()) {
                    throw std::logic_error("Reaction tile is absent from the seat view");
                }
                const TileView& tileView = seatView.hand[
                    shown - seatView.displayToConcealedIndex.begin()];
                return tileView.face && tileView.face->red.value_or(false);
            };
            using CallFace = std::pair<int, bool>;
            using CallKey = std::pair<Action, std::vector<CallFace>>;
            std::set<CallKey> seenCalls;
            for (const Command& command : game.legalReactions(seat)) {
                std::string kind;
                std::string label;
                switch (command.action) {
                    case Action::Pass: kind = "pass"; label = "Pass"; break;
                    case Action::Win: kind = "ron"; label = "Declare ron"; break;
                    case Action::Chii: kind = "chii"; label = "Chii"; break;
                    case Action::Pon: kind = "pon"; label = "Pon"; break;
                    case Action::Daiminkan: kind = "kan"; label = "Daiminkan"; break;
                    default: continue;
                }
                if (autoDeclineCalls_[seat] && command.action != Action::Pass &&
                    command.action != Action::Win) {
                    continue;
                }
                if (!command.consumed.empty()) {
                    std::vector<TileId> shownTiles = command.consumed;
                    std::sort(shownTiles.begin(), shownTiles.end(), [](TileId left, TileId right) {
                        int leftType = tileType(left);
                        int rightType = tileType(right);
                        if (leftType != rightType) {
                            return leftType < rightType;
                        }
                        return left < right;
                    });
                    std::vector<CallFace> faces;
                    for (TileId tile : shownTiles) {
                        faces.emplace_back(tileType(tile), redOf(tile));
                    }
                    std::sort(faces.begin(), faces.end());
                    if (state.mode == GameMode::Ordinary &&
                        !seenCalls.emplace(command.action, faces).second) {
                        continue;
                    }
                    label += " (";
                    for (size_t index = 0; index < shownTiles.size(); ++index) {
                        if (index > 0) {
                            label += ", ";
                        }
                        label += tileLabel(shownTiles[index]);
                        if (redOf(shownTiles[index])) {
                            label += " red";
                        }
                    }
                    label += ")";
                }
                add(command, std::move(kind), std::move(label));
            }
        } else if (state.phase == Phase::DrawReveal && state.drawReveal &&
                   !state.drawReveal->responded[seat]) {
            add({Action::Pass, seat, {}}, "pass", "Count as noten");
            if (state.drawReveal->structuralTenpai[seat]) {
                add({Action::ShowTenpai, seat, {}}, "tenpai", "Show tenpai hand");
            }
        }
        return offers;
    }

    std::string Service::snapshotFor(int seat) const {
        MatchView view = match_.viewFor(seat);
        const GameView& game = view.game;
        std::ostringstream output;
        output << "{\"protocolVersion\":1,\"version\":" << version_
               << ",\"seat\":" << seat << ",\"finished\":"
               << (match_.finished() ? "true" : "false")
               << ",\"automation\":{\"autoWin\":"
               << (autoWin_[seat] ? "true" : "false")
               << ",\"autoDeclineCalls\":"
               << (autoDeclineCalls_[seat] ? "true" : "false") << "},\"game\":{";
        output << "\"phase\":";
        jsonString(output, phaseName(game.phase));
        output << ",\"currentPlayer\":" << game.currentPlayer
               << ",\"dealer\":" << game.dealer
               << ",\"roundWind\":" << game.roundWind
               << ",\"handNumber\":" << game.dealer + 1
               << ",\"honba\":" << game.honbaCount
               << ",\"riichiPot\":" << game.riichiPot
               << ",\"liveWallCount\":" << game.liveWallCount
               << ",\"dora\":";
        arrayJson(output, game.doraIndicators, faceJson);
        output << ",\"uraIndicators\":";
        arrayJson(output, game.uraIndicators, faceJson);
        output << ",\"seats\":";
        int seatIndex = 0;
        arrayJson(output, game.seats, [&](std::ostream& stream, const SeatView& player) {
            stream << "{\"name\":";
            jsonString(stream, names_[seatIndex++]);
            stream << ",\"score\":" << player.score << ",\"riichi\":"
                   << (player.riichi ? "true" : "false") << ",\"furiten\":";
            if (player.furiten) {
                stream << (*player.furiten ? "true" : "false");
            } else {
                stream << "null";
            }
            stream << ",\"drawnIndex\":";
            if (player.drawnIndex) {
                stream << *player.drawnIndex;
            } else {
                stream << "null";
            }
            stream << ",\"hand\":";
            arrayJson(stream, player.hand, tileJson);
            stream << ",\"pond\":";
            arrayJson(stream, player.pond, tileJson);
            stream << ",\"melds\":";
            arrayJson(stream, player.melds, [&](std::ostream& meldStream,
                                                const MeldView& meld) {
                meldStream << "{\"kind\":";
                jsonString(meldStream, meldName(meld.kind));
                meldStream << ",\"concealed\":"
                           << (meld.concealed ? "true" : "false")
                           << ",\"addedKan\":" << (meld.addedKan ? "true" : "false")
                           << ",\"sourceOffset\":";
                if (meld.sourceOffset) {
                    meldStream << *meld.sourceOffset;
                } else {
                    meldStream << "null";
                }
                meldStream << ",\"calledIndex\":";
                if (meld.calledIndex) {
                    meldStream << *meld.calledIndex;
                } else {
                    meldStream << "null";
                }
                meldStream << ",\"tiles\":";
                arrayJson(meldStream, meld.tiles, faceJson);
                meldStream << '}';
            });
            stream << '}';
        });
        output << ",\"reaction\":";
        if (game.reaction) {
            output << "{\"sourcePlayer\":" << game.reaction->sourcePlayer
                   << ",\"pendingRiichi\":"
                   << (game.reaction->pendingRiichi ? "true" : "false")
                   << ",\"tile\":";
            if (game.reaction->tile) {
                faceJson(output, *game.reaction->tile);
            } else {
                output << "null";
            }
            output << '}';
        } else {
            output << "null";
        }
        output << "},\"resultPending\":"
               << (match_.awaitingAdvance() ? "true" : "false")
               << ",\"resultConfirmed\":";
        arrayJson(output, resultConfirmed_, [](std::ostream& stream, bool confirmed) {
            stream << (confirmed ? "true" : "false");
        });
        output << ",\"actions\":";
        std::vector<Offer> offers = offersFor(seat);
        output << '[';
        for (size_t index = 0; index < offers.size(); ++index) {
            if (index > 0) {
                output << ',';
            }
            output << "{\"id\":" << index << ",\"kind\":";
            jsonString(output, offers[index].kind);
            output << ",\"label\":";
            jsonString(output, offers[index].label);
            output << ",\"tileIndex\":" << offers[index].tileIndex;
            if (offers[index].kind == "discard" || offers[index].kind == "riichi") {
                output << ",\"waits\":";
                arrayJson(output, offers[index].waits,
                          [](std::ostream& stream, const Offer::Wait& wait) {
                              stream << "{\"type\":" << wait.type
                                     << ",\"unseen\":" << wait.unseen
                                     << ",\"noYaku\":"
                                     << (wait.noYaku ? "true" : "false") << '}';
                          });
                output << ",\"furiten\":"
                       << (offers[index].furiten ? "true" : "false");
            }
            output << '}';
        }
        output << "],\"lastHand\":";
        if (match_.lastCompletedHand()) {
            const GameState& ended = *match_.lastCompletedHand();
            output << "{\"reason\":";
            jsonString(output, endName(ended.endReason));
            output << ",\"winners\":";
            output << '[';
            const ScoringRules scoringRules;
            for (size_t index = 0; index < ended.wins.size(); ++index) {
                if (index > 0) {
                    output << ',';
                }
                const WinOutcome& win = ended.wins[index];
                output << "{\"seat\":" << win.winner << ",\"source\":"
                       << win.source << ",\"tsumo\":" << (win.tsumo ? "true" : "false")
                       << ",\"han\":" << win.score.han << ",\"fu\":" << win.score.fu
                       << ",\"yakuman\":" << win.score.yakuman
                       << ",\"winningTile\":";
                const std::vector<TileId>& redFives = scoringRules.redFives;
                faceJson(output, {tileType(win.winningTile),
                                  std::find(redFives.begin(), redFives.end(), win.winningTile) !=
                                      redFives.end()});
                output << ",\"yaku\":";
                arrayJson(output, win.score.yaku, [](std::ostream& stream, const Yaku& yaku) {
                    stream << "{\"name\":";
                    jsonString(stream, yaku.name);
                    stream << ",\"han\":" << yaku.han << ",\"yakuman\":"
                           << yaku.yakuman << '}';
                });
                output << ",\"dora\":" << win.score.doraHan
                       << ",\"ura\":" << win.score.uraHan
                       << ",\"red\":" << win.score.redHan
                       << ",\"ability\":" << win.score.abilityHan
                       << ",\"riichiAward\":" << win.riichiPotAward
                       << ",\"cardAward\":" << win.cardBetPotAward << '}';
            }
            output << "],\"payments\":";
            arrayJson(output, ended.roundSettlement->payments,
                      [](std::ostream& stream, const Payment& payment) {
                          stream << "{\"from\":" << payment.from << ",\"to\":"
                                 << payment.to << ",\"points\":" << payment.points << '}';
                      });
            output << ",\"tenpai\":";
            if (ended.drawOutcome && ended.endReason == EndReason::ExhaustiveDraw) {
                arrayJson(output, ended.drawOutcome->tenpai,
                          [](std::ostream& stream, bool tenpai) {
                              stream << (tenpai ? "true" : "false");
                          });
            } else {
                output << "null";
            }
            output << ",\"waits\":";
            if (ended.drawOutcome && ended.endReason == EndReason::ExhaustiveDraw) {
                arrayJson(output, ended.drawOutcome->shownWaits,
                          [](std::ostream& stream, const std::vector<int>& waits) {
                              arrayJson(stream, waits,
                                        [](std::ostream& tileStream, int type) {
                                            tileStream << type;
                                        });
                          });
            } else {
                output << "null";
            }
            output << ",\"scoreChanges\":";
            std::array<int, 4> previousScores{};
            if (match_.settlements().size() > 1) {
                previousScores = match_.settlements()[match_.settlements().size() - 2].finalScores;
            } else {
                previousScores.fill(match_.rules().startingScore);
            }
            std::array<int, 4> displayedScores = ended.roundSettlement->finalScores;
            if (match_.finished()) {
                for (const MatchStanding& standing : match_.standings()) {
                    displayedScores[standing.player] = standing.rawScore;
                }
            }
            output << '[';
            for (int player = 0; player < 4; ++player) {
                if (player > 0) output << ',';
                output << displayedScores[player] - previousScores[player];
            }
            output << "],\"scores\":";
            arrayJson(output, displayedScores,
                      [](std::ostream& stream, int score) { stream << score; });
            output << ",\"finalRiichiPotAward\":" << match_.finalRiichiPotAward();
            output << '}';
        } else {
            output << "null";
        }
        output << ",\"standings\":";
        arrayJson(output, match_.standings(), [](std::ostream& stream,
                                                 const MatchStanding& standing) {
            stream << "{\"seat\":" << standing.player << ",\"rank\":"
                   << standing.rank << ",\"score\":" << standing.rawScore << '}';
        });
        output << '}';
        return output.str();
    }

    Response Service::snapshot(const std::string& code) const {
        int seat = seatFor(code);
        if (seat < 0) {
            return {401, responseJson("Invalid seat code")};
        }
        return {200, snapshotFor(seat)};
    }

    Response Service::setAutomation(const std::string& code, bool autoWin,
                                    bool autoDeclineCalls) {
        int seat = seatFor(code);
        if (seat < 0) {
            return {401, responseJson("Invalid seat code")};
        }
        if (autoWin_[seat] != autoWin || autoDeclineCalls_[seat] != autoDeclineCalls) {
            autoWin_[seat] = autoWin;
            autoDeclineCalls_[seat] = autoDeclineCalls;
            ++version_;
            advanceForcedActions();
        }
        return {200, snapshotFor(seat)};
    }

    Response Service::submit(const std::string& code, std::uint64_t version,
                             const std::string& requestId, size_t offerId) {
        int seat = seatFor(code);
        if (seat < 0) {
            return {401, responseJson("Invalid seat code")};
        }
        if (requestId.empty() || requestId.size() > 100 ||
            !std::all_of(requestId.begin(), requestId.end(), [](unsigned char character) {
                return (character >= 'a' && character <= 'z') ||
                       (character >= 'A' && character <= 'Z') ||
                       (character >= '0' && character <= '9') || character == '-';
            })) {
            return {400, responseJson("Invalid request ID")};
        }
        for (const std::pair<std::string, Response>& request : requests_[seat]) {
            if (request.first == requestId) {
                return request.second;
            }
        }
        if (version != version_) {
            return {409, responseJson("State changed; refresh and try again")};
        }
        std::vector<Offer> offers = offersFor(seat);
        if (offerId >= offers.size()) {
            return {400, responseJson("Action is unavailable")};
        }
        try {
            if (offers[offerId].confirmResult) {
                resultConfirmed_[seat] = true;
                if (std::all_of(resultConfirmed_.begin(), resultConfirmed_.end(),
                                [](bool confirmed) { return confirmed; })) {
                    match_.advanceAfterHand();
                    resultConfirmed_.fill(false);
                    autoWin_.fill(false);
                    autoDeclineCalls_.fill(false);
                }
            } else {
                match_.apply(offers[offerId].command);
            }
        } catch (const std::exception& error) {
            return {400, responseJson(error.what())};
        }
        ++version_;
        advanceForcedActions();
        Response response{200, snapshotFor(seat)};
        requests_[seat].push_back({requestId, response});
        if (requests_[seat].size() > 100) {
            requests_[seat].erase(requests_[seat].begin());
        }
        return response;
    }

    std::pair<TableRegistry::Table*, int> TableRegistry::findToken(
        const std::string& token) {
        for (std::pair<const std::string, Table>& entry : tables_) {
            Table& table = entry.second;
            for (size_t index = 0; index < table.count; ++index) {
                if (table.tokens[index] == token) {
                    return {&table, static_cast<int>(index)};
                }
            }
        }
        return {nullptr, -1};
    }

    Response TableRegistry::join(std::string tableCode, std::string name) {
        if (tableCode.size() < 4 || tableCode.size() > 16 ||
            !std::all_of(tableCode.begin(), tableCode.end(), [](unsigned char character) {
                return (character >= 'a' && character <= 'z') ||
                       (character >= 'A' && character <= 'Z') ||
                       (character >= '0' && character <= '9') || character == '-';
            })) {
            return {400, responseJson("Table code must be 4–16 letters, numbers, or hyphens")};
        }
        std::transform(tableCode.begin(), tableCode.end(), tableCode.begin(),
                       [](unsigned char character) {
                           return static_cast<char>(std::tolower(character));
                       });
        size_t first = name.find_first_not_of(' ');
        size_t last = name.find_last_not_of(' ');
        name = first == std::string::npos ? "" : name.substr(first, last - first + 1);
        if (name.empty() || name.size() > 48 ||
            std::any_of(name.begin(), name.end(), [](unsigned char character) {
                return character < 32 || character == 127;
            })) {
            return {400, responseJson("Name must be 1–48 bytes without control characters")};
        }
        Table& table = tables_[tableCode];
        if (table.service || table.count == 4) {
            return {409, responseJson("This table is full or already started")};
        }
        std::string folded = name;
        std::transform(folded.begin(), folded.end(), folded.begin(),
                       [](unsigned char character) {
                           return static_cast<char>(std::tolower(character));
                       });
        for (size_t index = 0; index < table.count; ++index) {
            std::string existing = table.names[index];
            std::transform(existing.begin(), existing.end(), existing.begin(),
                           [](unsigned char character) {
                               return static_cast<char>(std::tolower(character));
                           });
            if (existing == folded) {
                return {409, responseJson("This name is already reserved at the table")};
            }
        }
        size_t index = table.count++;
        table.names[index] = std::move(name);
        table.tokens[index] = randomCode();
        std::ostringstream output;
        output << "{\"token\":";
        jsonString(output, table.tokens[index]);
        output << '}';
        return {200, output.str()};
    }

    Response TableRegistry::reconnect(const std::string& token) {
        std::pair<Table*, int> found = findToken(token);
        if (!found.first) {
            return {401, responseJson("Invalid player token")};
        }
        Table& table = *found.first;
        if (table.service) {
            return table.service->setAutomation(table.seatCodes[found.second], false, false);
        }
        return snapshot(token);
    }

    Response TableRegistry::snapshot(const std::string& token) {
        std::pair<Table*, int> found = findToken(token);
        if (!found.first) {
            return {401, responseJson("Invalid player token")};
        }
        Table& table = *found.first;
        if (table.service) {
            return table.service->snapshot(table.seatCodes[found.second]);
        }
        std::ostringstream output;
        output << "{\"protocolVersion\":1,\"stage\":\"lobby\",\"host\":"
               << (found.second == 0 ? "true" : "false")
               << ",\"canStart\":" << (found.second == 0 && table.count == 4 ? "true" : "false")
               << ",\"players\":[";
        for (size_t index = 0; index < table.count; ++index) {
            if (index > 0) output << ',';
            jsonString(output, table.names[index]);
        }
        output << "]}";
        return {200, output.str()};
    }

    Response TableRegistry::start(const std::string& token) {
        std::pair<Table*, int> found = findToken(token);
        if (!found.first) {
            return {401, responseJson("Invalid player token")};
        }
        Table& table = *found.first;
        if (found.second != 0) {
            return {403, responseJson("Only the first player can start the table")};
        }
        if (table.service || table.count != 4) {
            return {409, responseJson("Four players must join before starting")};
        }
        std::array<int, 4> order{0, 1, 2, 3};
        std::uint32_t seed;
        randomBytes(&seed, sizeof(seed));
        std::mt19937 rng(seed);
        std::shuffle(order.begin(), order.end(), rng);
        std::array<std::string, 4> namesBySeat;
        for (int seat = 0; seat < 4; ++seat) {
            namesBySeat[seat] = table.names[order[seat]];
        }
        table.service = std::make_unique<Service>(std::move(namesBySeat));
        for (int seat = 0; seat < 4; ++seat) {
            table.seatCodes[order[seat]] = table.service->codes()[seat];
        }
        return table.service->snapshot(table.seatCodes[found.second]);
    }

    Response TableRegistry::submit(const std::string& token, std::uint64_t version,
                                   const std::string& requestId, size_t offerId) {
        std::pair<Table*, int> found = findToken(token);
        if (!found.first) {
            return {401, responseJson("Invalid player token")};
        }
        Table& table = *found.first;
        if (!table.service) {
            return {409, responseJson("The match has not started")};
        }
        return table.service->submit(table.seatCodes[found.second], version,
                                     requestId, offerId);
    }

    Response TableRegistry::setAutomation(const std::string& token, bool autoWin,
                                          bool autoDeclineCalls) {
        std::pair<Table*, int> found = findToken(token);
        if (!found.first) {
            return {401, responseJson("Invalid player token")};
        }
        Table& table = *found.first;
        if (!table.service) {
            return {409, responseJson("The match has not started")};
        }
        return table.service->setAutomation(table.seatCodes[found.second], autoWin,
                                            autoDeclineCalls);
    }
} // namespace riichi::local
