#include "Match.h"
#include "View.h"
#include <algorithm>
#include <array>
#include <numeric>
#include <source_location>
#include <stdexcept>

using namespace riichi;

void check(bool condition, std::source_location location = std::source_location::current()) {
    if (!condition) {
        throw std::runtime_error("Match check failed at line " + std::to_string(location.line()));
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

GameState settledHand(int wind, int dealer, EndReason reason,
                      std::array<int, 4> scores = {25000, 25000, 25000, 25000}) {
    GameState state(0);
    state.phase = Phase::Ended;
    state.roundWind = wind;
    state.dealer = dealer;
    state.endReason = reason;
    for (int player = 0; player < 4; ++player) {
        state.players[player].score = scores[player];
    }
    RoundSettlement result{};
    result.reason = reason;
    result.roundWind = wind;
    result.dealer = dealer;
    result.finalScores = scores;
    state.roundSettlement = result;
    if (reason == EndReason::Win) {
        WinOutcome win{};
        win.winner = (dealer + 1) % 4;
        state.wins.push_back(win);
    } else {
        DrawOutcome draw{};
        draw.reason = reason;
        state.drawOutcome = draw;
    }
    return state;
}

void discardOnlyStep(Match& match) {
    const GameState& state = match.game().state();
    if (state.phase == Phase::DrawReveal) {
        for (int player = 0; player < 4; ++player) {
            if (!state.drawReveal->responded[player]) {
                match.apply({Action::ShowTenpai, player, {}});
                break;
            }
        }
    } else if (state.phase == Phase::Draw) {
        match.apply({Action::Draw, state.currentPlayer, {}});
    } else if (state.phase == Phase::Discard) {
        match.apply({Action::Discard, state.currentPlayer,
                     state.players[state.currentPlayer].hand.concealed.front()});
    } else {
        check(state.phase == Phase::Reaction);
        for (int player = 0; player < 4; ++player) {
            if (player != state.reaction->discarder && !state.reaction->responses[player]) {
                match.apply({Action::Pass, player, {}});
                break;
            }
        }
    }
}

void playDiscardOnly(Match& match) {
    int commands = 0;
    while (!match.finished()) {
        check(++commands < 30000);
        discardOnlyStep(match);
    }
}

int main() {
    MatchRules rules;
    GameState win = settledHand(27, 1, EndReason::Win);
    win.honbaCount = 2;
    win.roundSettlement->honbaCount = 2;
    MatchAdvance nondealer = decideMatchAdvance(rules, win);
    check(!nondealer.finished && nondealer.nextDealer == 2 && nondealer.nextRoundWind == 27 &&
          nondealer.nextHonba == 0);

    win.wins[0].winner = 1;
    MatchAdvance dealer = decideMatchAdvance(rules, win);
    check(!dealer.finished && dealer.nextDealer == 1 && dealer.nextHonba == 3);

    // A later winning group cannot make the dealer repeat.
    win.wins[0].winner = 2;
    win.wins[0].winningGroup = 0;
    WinOutcome late{};
    late.winner = 1;
    late.winningGroup = 1;
    win.wins.push_back(late);
    check(decideMatchAdvance(rules, win).nextDealer == 2);
    win.wins[1].winningGroup = 0;
    check(decideMatchAdvance(rules, win).nextDealer == 1);

    GameState draw = settledHand(27, 3, EndReason::ExhaustiveDraw);
    draw.honbaCount = 4;
    draw.roundSettlement->honbaCount = 4;
    draw.drawOutcome->tenpai[3] = true;
    check(decideMatchAdvance(rules, draw).nextDealer == 3);
    check(decideMatchAdvance(rules, draw).nextHonba == 5);
    draw.drawOutcome->tenpai[3] = false;
    MatchAdvance rotation = decideMatchAdvance(rules, draw);
    check(rotation.nextDealer == 0 && rotation.nextRoundWind == 28 && rotation.nextHonba == 5);

    GameState abort = settledHand(28, 2, EndReason::FourWinds);
    check(decideMatchAdvance(rules, abort).nextDealer == 2);
    check(decideMatchAdvance(rules, abort).nextHonba == 1);

    std::array<int, 4> belowTarget = {26000, 26000, 26000, 22000};
    GameState southFour = settledHand(28, 3, EndReason::Win, belowTarget);
    MatchAdvance west = decideMatchAdvance(rules, southFour);
    check(!west.finished && west.nextDealer == 0 && west.nextRoundWind == 29);
    southFour.players[0].score = 30000;
    southFour.roundSettlement->finalScores[0] = 30000;
    check(decideMatchAdvance(rules, southFour).finished);

    // Extension checks every hand, including repeats, and agariyame applies
    // to each extension dealer, not just the South 4 dealer.
    GameState westOne = settledHand(29, 0, EndReason::Win, {29000, 24000, 24000, 23000});
    westOne.wins[0].winner = 0;
    check(decideMatchAdvance(rules, westOne).finished);
    rules.agariyame = false;
    check(!decideMatchAdvance(rules, westOne).finished);
    westOne.players[0].score = 30000;
    westOne.roundSettlement->finalScores[0] = 30000;
    check(decideMatchAdvance(rules, westOne).finished);

    rules.agariyame = true;
    GameState westDraw =
        settledHand(29, 1, EndReason::ExhaustiveDraw, {24000, 29000, 24000, 23000});
    westDraw.drawOutcome->tenpai[1] = true;
    check(decideMatchAdvance(rules, westDraw).finished);
    rules.agariyame = false;
    check(!decideMatchAdvance(rules, westDraw).finished);

    rules.agariyame = true;
    GameState tiedDealer = settledHand(29, 1, EndReason::FourWinds, {29000, 29000, 21000, 21000});
    check(!decideMatchAdvance(rules, tiedDealer).finished);
    rules.agariyame = false;

    GameState northFour = settledHand(30, 3, EndReason::FourKans, belowTarget);
    check(decideMatchAdvance(rules, northFour).finished);

    rules.extension = false;
    rules.agariyame = false;
    southFour.players[0].score = 26000;
    southFour.roundSettlement->finalScores[0] = 26000;
    check(decideMatchAdvance(rules, southFour).finished);
    southFour.wins[0].winner = 3;
    check(!decideMatchAdvance(rules, southFour).finished);

    GameState bankruptcy = settledHand(27, 0, EndReason::Win, {-1, 34000, 33000, 33001});
    check(decideMatchAdvance(rules, bankruptcy).finished);
    bankruptcy.players[0].score = 0;
    bankruptcy.roundSettlement->finalScores[0] = 0;
    check(!decideMatchAdvance(rules, bankruptcy).finished);
    rules.bankruptcy = false;
    bankruptcy.players[0].score = -1;
    bankruptcy.roundSettlement->finalScores[0] = -1;
    check(!decideMatchAdvance(rules, bankruptcy).finished);

    rejects([&] {
        MatchRules invalid;
        invalid.extensionTarget = -1;
        Match match(0, invalid);
    });

    // Start at North 4 to verify real round settlement, pot award, and standings.
    Game original(41);
    GameState finalHand = original.state();
    finalHand.dealer = 3;
    finalHand.currentPlayer = 3;
    finalHand.roundWind = 30;
    finalHand.players[3].score -= 3500;
    finalHand.riichiPot = 2000;
    finalHand.cardBetPot = 1500;
    MatchRules placement;
    placement.uma = {3000, 1000, -1000, -3000};
    placement.oka = 5000;
    Match potMatch(Game(finalHand), 41, placement);
    playDiscardOnly(potMatch);
    check(potMatch.settlements().size() == 1);
    check(potMatch.finalRiichiPotAward() == 2000);
    check(potMatch.finalCardBetPotAward() == 1500);
    check(potMatch.standings().size() == 4);
    const RoundSettlement& finalSettlement = potMatch.settlements().back();
    int first = potMatch.standings()[0].player;
    for (const MatchStanding& standing : potMatch.standings()) {
        int expected =
            finalSettlement.finalScores[standing.player] + (standing.player == first ? 3500 : 0);
        check(standing.rawScore == expected);
        check(standing.placementScore == expected + placement.uma[standing.rank - 1] +
                                             (standing.rank == 1 ? placement.oka : 0));
    }
    check(std::accumulate(potMatch.standings().begin(), potMatch.standings().end(), 0,
                          [](int sum, const MatchStanding& standing) {
                              return sum + standing.rawScore;
                          }) == 100000);

    Game carrySource(19);
    GameState carryHand = carrySource.state();
    carryHand.players[0].score -= 1000;
    carryHand.riichiPot = 1000;
    Match carry(Game(carryHand), 19);
    int carryCommands = 0;
    while (carry.settlements().empty()) {
        check(++carryCommands < 10000);
        discardOnlyStep(carry);
    }
    check(!carry.finished());
    check(carry.lastCompletedHand().has_value());
    check(carry.lastCompletedHand()->phase == Phase::Ended);
    check(viewFor(*carry.lastCompletedHand(), 0).phase == Phase::Ended);
    const RoundSettlement& previous = carry.settlements().back();
    const GameState& newHand = carry.game().state();
    check(newHand.roundWind == previous.roundWind);
    check(newHand.riichiPot == previous.riichiPotRemaining);
    check(newHand.cardBetPot == previous.cardBetPotRemaining);
    check(newHand.honbaCount == previous.honbaCount + 1);
    check(newHand.currentPlayer == newHand.dealer);
    check(newHand.history.empty() && newHand.wins.empty() && !newHand.roundSettlement);
    for (int player = 0; player < 4; ++player) {
        check(newHand.players[player].score == previous.finalScores[player]);
        check(newHand.players[player].hand.concealed.size() == 13);
        check(newHand.players[player].discardHistory.empty());
    }
    Game::validateIntegrity(newHand);

    MatchRules fullRules;
    fullRules.extension = false;
    fullRules.agariyame = false;
    Match full(5, fullRules);
    playDiscardOnly(full);
    check(full.settlements().size() >= 8);
    check(full.standings().size() == 4);
    check(full.settlements().front().roundWind == 27);
    check(full.settlements().back().roundWind == 28);
    check(full.settlements().back().dealer == 3);
    check(std::accumulate(full.standings().begin(), full.standings().end(), 0,
                          [](int sum, const MatchStanding& standing) {
                              return sum + standing.rawScore;
                          }) == 100000);
    rejects([&] {
        full.apply({Action::Draw, 0, {}});
    });
}
