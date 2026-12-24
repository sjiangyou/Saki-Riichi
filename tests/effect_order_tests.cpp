#include "Match.h"
#include "TileSwap.h"
#include <algorithm>
#include <array>
#include <iostream>
#include <numeric>
#include <source_location>
#include <stdexcept>

using namespace riichi;

void check(bool condition, std::source_location location = std::source_location::current()) {
    if (!condition) {
        throw std::runtime_error("Effect order check failed at line " +
                                 std::to_string(location.line()));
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

struct FaceDownPermission : ActionPolicy {
    bool permitsFaceDownDiscard(const GameState&, int player) const override {
        return player == 0;
    }
};

struct WinRule : ActionPolicy {
    CardId card = 40;
    bool guarantee = false;
    bool prohibit = false;
    bool overrideProhibition = false;
    std::optional<CardId> sourceCard() const override {
        return card;
    }
    bool guaranteesWinningTile(const GameState&, int,
                               const WinContext&) const override {
        return guarantee;
    }
    bool prohibitsWin(const GameState&, int,
                      const WinContext&) const override {
        return prohibit;
    }
    bool overridesWinProhibition(const GameState&, int,
                                 const WinContext&) const override {
        return overrideProhibition;
    }
};

struct NarukaMarker : TimingPolicy {
    std::optional<CardId> sourceCard() const override {
        return motouchiNarukaCard;
    }
    std::vector<std::string> options(const GameState& state, TimingPoint point,
                                     int player) const override {
        if (point == TimingPoint::BeforeDiscard && player == 1 &&
            !state.players[1].abilityState.contains("marked")) {
            return {"mark"};
        }
        return {};
    }
    void resolve(GameState& state, TimingPoint, int player,
                 const std::string&) const override {
        state.players[player].abilityState["marked"] = 1;
    }
};

struct OfferedSwap : TimingPolicy {
    std::vector<std::string> options(const GameState&, TimingPoint point,
                                     int player) const override {
        return point == TimingPoint::BeforeDiscard && player == 0
                   ? std::vector<std::string>{"swap"} : std::vector<std::string>{};
    }
    bool proposesTileSwap(const GameState&, TimingPoint, int,
                          const std::string&) const override {
        return true;
    }
    void resolve(GameState& state, TimingPoint, int,
                 const std::string&) const override {
        swapTiles(state, {TileZone::ConcealedHand, 0, 0},
                  {TileZone::ConcealedHand, 0, 1});
    }
};

struct OffTurnRecorder : TimingPolicy {
    bool interrupt = false;

    std::vector<std::string> options(const GameState&, TimingPoint, int) const override {
        return {};
    }

    void resolve(GameState&, TimingPoint, int, const std::string&) const override {
    }

    std::vector<std::string> eventOptions(const GameState&, const OffTurnEvent& event,
                                          int player) const override {
        if (event.kind != OffTurnEventKind::Discard) {
            return {};
        }
        if (interrupt) {
            return player == 2 ? std::vector<std::string>{"interrupt"}
                               : std::vector<std::string>{};
        }
        return {"record"};
    }

    void resolveEvent(GameState& state, const OffTurnEvent&, int player,
                      const std::string& option) const override {
        if (option == "interrupt") {
            requestTurnInterruption(state, player);
        } else {
            state.players[player].abilityState["event-order"] = player + 1;
        }
    }
};

void testOffTurnEventOrderAndInterruption() {
    auto recorder = std::make_shared<OffTurnRecorder>();
    Game ordered(91, {}, std::make_shared<ReactionPolicy>(), std::make_shared<HandRules>(),
                 nullptr, {recorder}, GameMode::Saki);
    ordered.apply({Action::Draw, 0, {}});
    TileId discard = ordered.state().players[0].hand.drawn.value();
    ordered.apply({Action::Discard, 0, discard});
    for (int player = 0; player < 4; ++player) {
        check(ordered.state().phase == Phase::Choice);
        check(ordered.state().choice->point == TimingPoint::OffTurnEvent);
        check(ordered.state().choice->player == player);
        ordered.apply({Action::Choose, player, {}, {}, "record"});
    }
    for (int player = 0; player < 4; ++player) {
        check(ordered.state().players[player].abilityState.at("event-order") == player + 1);
    }
    check(ordered.state().phase == Phase::Reaction);
    for (int player = 1; player < 4; ++player) {
        ordered.apply({Action::Pass, player, {}});
    }
    check(ordered.state().currentPlayer == 1);

    recorder->interrupt = true;
    Game interrupted(92, {}, std::make_shared<ReactionPolicy>(),
                     std::make_shared<HandRules>(), nullptr, {recorder}, GameMode::Saki);
    interrupted.apply({Action::Draw, 0, {}});
    TileId offered = interrupted.state().players[0].hand.drawn.value();
    interrupted.apply({Action::Discard, 0, offered});
    check(interrupted.state().phase == Phase::Choice);
    check(interrupted.state().choice->player == 2);
    interrupted.apply({Action::Choose, 2, {}, {}, "interrupt"});
    check(interrupted.state().pendingTurnInterruption.has_value());
    for (int player = 1; player < 4; ++player) {
        interrupted.apply({Action::Pass, player, {}});
    }
    check(interrupted.state().currentPlayer == 2);
    check(interrupted.state().phase == Phase::Discard);
    check(interrupted.state().players[2].hand.drawn == offered);
    check(interrupted.state().players[0].pond.empty());
    check(interrupted.state().players[0].discardHistory.back().claimed);
    check(!interrupted.state().pendingTurnInterruption);

    bool callCanceledInterruption = false;
    for (std::uint32_t seed = 1; seed < 2000 && !callCanceledInterruption; ++seed) {
        auto callRecorder = std::make_shared<OffTurnRecorder>();
        callRecorder->interrupt = true;
        Game candidate(seed, {}, std::make_shared<ReactionPolicy>(),
                       std::make_shared<HandRules>(), nullptr, {callRecorder},
                       GameMode::Saki);
        candidate.apply({Action::Draw, 0, {}});
        TileId offeredTile = candidate.state().players[0].hand.drawn.value();
        candidate.apply({Action::Discard, 0, offeredTile});
        candidate.apply({Action::Choose, 2, {}, {}, "interrupt"});
        std::optional<Command> pon;
        int caller = -1;
        for (int player = 1; player < 4 && !pon; ++player) {
            for (const Command& reaction : candidate.legalReactions(player)) {
                if (reaction.action == Action::Pon) {
                    pon = reaction;
                    caller = player;
                    break;
                }
            }
        }
        if (!pon) {
            continue;
        }
        candidate.apply(*pon);
        for (int player = 1; player < 4; ++player) {
            if (player != caller) {
                candidate.apply({Action::Pass, player, {}});
            }
        }
        check(candidate.state().currentPlayer == caller);
        check(!candidate.state().pendingTurnInterruption);
        check(candidate.state().players[caller].hand.melds.size() == 1);
        callCanceledInterruption = true;
    }
    check(callCanceledInterruption);
}

GameState readyTsumo(int drawType = 31) {
    const std::array<int, 13> winner =
        {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
    std::array<int, 13> fillerA{};
    std::array<int, 13> fillerB{};
    std::iota(fillerA.begin(), fillerA.end(), 0);
    std::iota(fillerB.begin(), fillerB.end(), 13);
    std::array<std::array<int, 13>, 4> hands = {winner, fillerA, fillerB, fillerA};
    std::array<int, 34> copies{};
    std::vector<TileId> order;
    for (int index = 0; index < 13; ++index) {
        for (int player = 0; player < 4; ++player) {
            int type = hands[player][index];
            check(copies[type] < 4);
            order.push_back(static_cast<TileId>(4 * type + copies[type]++));
        }
    }
    order.push_back(static_cast<TileId>(4 * drawType + copies[drawType]++));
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

void testWinGuaranteeAndProhibition() {
    auto guarantee = std::make_shared<WinRule>();
    guarantee->guarantee = true;
    Game initial(readyTsumo(32), {guarantee});
    GameState state = initial.state();
    state.activeCards[0] = guarantee->card;
    Game game = initial.withState(state);
    game.apply({Action::Draw, 0, {}});
    check(game.canTsumo(0));
    game.apply({Action::Win, 0, game.state().players[0].hand.drawn});

    auto prohibition = std::make_shared<WinRule>();
    prohibition->card = 41;
    prohibition->prohibit = true;
    auto guaranteeAgain = std::make_shared<WinRule>();
    guaranteeAgain->guarantee = true;
    Game blockedBase(readyTsumo(32), {guaranteeAgain, prohibition});
    state = blockedBase.state();
    state.activeCards[0] = guaranteeAgain->card;
    state.activeCards[1] = prohibition->card;
    Game blocked = blockedBase.withState(state);
    blocked.apply({Action::Draw, 0, {}});
    check(!blocked.canTsumo(0));

    guaranteeAgain->overrideProhibition = true;
    Game overrideBase(readyTsumo(32), {guaranteeAgain, prohibition});
    state = overrideBase.state();
    state.activeCards[0] = guaranteeAgain->card;
    state.activeCards[1] = prohibition->card;
    Game overridden = overrideBase.withState(state);
    overridden.apply({Action::Draw, 0, {}});
    check(overridden.canTsumo(0));

    state = overrideBase.state();
    state.activeCards[0] = guaranteeAgain->card;
    state.activeCards[1] = meganDavinCard;
    state.duelDecided[1] = true;
    state.duel = DuelState{1, 0};
    Game suppressed = overrideBase.withState(state);
    suppressed.apply({Action::Draw, 0, {}});
    check(!suppressed.canTsumo(0));
}

Game withCards(std::uint32_t seed, int naruka) {
    Game initial(seed, {std::make_shared<FaceDownPermission>()},
                 std::make_shared<ReactionPolicy>(), std::make_shared<HandRules>(),
                 nullptr, {}, GameMode::Saki);
    GameState state = initial.state();
    state.activeCards[naruka] = motouchiNarukaCard;
    return initial.withState(std::move(state));
}

void testMeganAndSuppression() {
    bool selectedInMatch = false;
    MatchRules sakiRules;
    sakiRules.mode = GameMode::Saki;
    for (std::uint32_t seed = 1; seed < 200 && !selectedInMatch; ++seed) {
        Match match(seed, sakiRules);
        const std::vector<CardId>& dealerCards = match.viewFor(0).yourCards;
        if (std::find(dealerCards.begin(), dealerCards.end(), meganDavinCard) ==
            dealerCards.end()) {
            continue;
        }
        match.chooseCard(0, meganDavinCard);
        for (int player = 1; player < 4; ++player) {
            match.chooseCard(player, match.viewFor(player).yourCards.front());
        }
        match.apply({Action::Draw, 0, {}});
        check(match.game().state().phase == Phase::Choice);
        match.apply({Action::Choose, 0, {}, {}, "duel:1"});
        check(cardSuppressed(match.game().state(), 1));
        selectedInMatch = true;
    }
    check(selectedInMatch);

    Game remote(10, GameMode::Saki);
    GameState remoteState = remote.state();
    remoteState.activeCards[1] = meganDavinCard;
    remote = remote.withState(std::move(remoteState));
    remote.apply({Action::Draw, 0, {}});
    check(remote.state().phase == Phase::Discard);

    Game initial(10, {}, std::make_shared<ReactionPolicy>(),
                 std::make_shared<HandRules>(), nullptr,
                 {std::make_shared<NarukaMarker>()}, GameMode::Saki);
    GameState state = initial.state();
    state.activeCards[0] = meganDavinCard;
    state.activeCards[1] = motouchiNarukaCard;
    Game game = initial.withState(state);
    game.apply({Action::Draw, 0, {}});
    check(game.state().phase == Phase::Choice);
    check(game.state().choice->player == 0);
    check(game.state().choice->options ==
          (std::vector<std::string>{"duel:1", "duel:2", "duel:3"}));
    game.apply({Action::Choose, 0, {}, {}, "duel:1"});
    check(game.state().duel && game.state().duel->rival == 1);
    check(cardSuppressed(game.state(), 1));
    check(viewFor(game.state(), 2).duel->rival == 1);
    check(game.state().phase == Phase::Discard);
    check(!game.state().players[1].abilityState.contains("marked"));

    Game declined = initial.withState(state);
    declined.apply({Action::Draw, 0, {}});
    declined.apply({Action::Pass, 0, {}});
    check(declined.state().choice->player == 1);
    declined.apply({Action::Choose, 1, {}, {}, "mark"});
    check(declined.state().players[1].abilityState.contains("marked"));
}

void testNarukaPrevention() {
    Game suppressedBase(42, {std::make_shared<FaceDownPermission>()},
                        std::make_shared<ReactionPolicy>(),
                        std::make_shared<HandRules>(), nullptr, {}, GameMode::Saki);
    GameState suppressedState = suppressedBase.state();
    suppressedState.activeCards[1] = yumenoMahoCard;
    suppressedState.borrowedCards[1] = motouchiNarukaCard;
    suppressedState.activeCards[2] = meganDavinCard;
    suppressedState.duelDecided[2] = true;
    suppressedState.duel = DuelState{2, 1};
    Game suppressed = suppressedBase.withState(suppressedState);
    suppressed.apply({Action::Draw, 0, {}});
    check(suppressed.state().phase == Phase::Discard);
    suppressed.apply({Action::DiscardFaceDown, 0,
                      suppressed.state().players[0].hand.drawn});
    check(suppressed.state().phase == Phase::Reaction);
    check(!suppressed.state().players[0].pond.back().faceUp);
    check(suppressed.state().cardBetPot == 0);

    Game faceDown = withCards(42, 1);
    faceDown.apply({Action::Draw, 0, {}});
    TileId discarded = *faceDown.state().players[0].hand.drawn;
    rejects([&] {
        faceDown.apply({Action::DiscardFaceDown, 0,
                        faceDown.state().players[1].hand.concealed.front()});
    });
    check(faceDown.state().phase == Phase::Discard);
    check(faceDown.state().cardBetPot == 0);
    faceDown.apply({Action::DiscardFaceDown, 0, discarded});
    check(faceDown.state().phase == Phase::Prevention);
    check(faceDown.state().prevention->kind == PreventionKind::FaceDownDiscard);
    check(!viewFor(faceDown.state(), 2).prevention);
    check(viewFor(faceDown.state(), 1).prevention.has_value());
    rejects([&] { faceDown.apply({Action::Prevent, 2, {}}); });
    check(faceDown.state().cardBetPot == 0);
    faceDown.apply({Action::Prevent, 1, {}});
    check(faceDown.state().phase == Phase::Reaction);
    check(faceDown.state().players[0].pond.back().faceUp);
    check(faceDown.state().players[1].score == 24000);
    check(faceDown.state().cardBetPot == 1000);
    check(faceDown.state().history[1].proposed->action == Action::DiscardFaceDown);

    Game declined = withCards(42, 1);
    declined.apply({Action::Draw, 0, {}});
    declined.apply({Action::DiscardFaceDown, 0,
                    declined.state().players[0].hand.drawn});
    declined.apply({Action::Pass, 1, {}});
    check(!declined.state().players[0].pond.back().faceUp);
    check(!declined.state().players[1].temporaryFuriten &&
          !declined.state().players[1].riichiFuriten);
    check(!viewFor(declined.state(), 2).reaction->tile);
    std::vector<Command> faceDownReactions = declined.legalReactions(2);
    check(faceDownReactions.size() == 1 &&
          faceDownReactions.front().action == Action::Pass);
    check(std::none_of(faceDownReactions.begin(), faceDownReactions.end(), [](const Command& command) {
                           return command.action == Action::Win;
                       }));
    check(declined.state().cardBetPot == 0);

    Game swapBase(42, {}, std::make_shared<ReactionPolicy>(),
                  std::make_shared<HandRules>(), nullptr,
                  {std::make_shared<OfferedSwap>()}, GameMode::Saki);
    GameState swapState = swapBase.state();
    swapState.activeCards[2] = motouchiNarukaCard;
    Game swap = swapBase.withState(swapState);
    TileId first = swap.state().players[0].hand.concealed.front();
    TileId second = swap.state().players[1].hand.concealed.front();
    swap.apply({Action::Draw, 0, {}});
    swap.apply({Action::Choose, 0, {}, {}, "swap"});
    check(swap.state().phase == Phase::Prevention);
    check(swap.state().prevention->kind == PreventionKind::TileSwap);
    swap.apply({Action::Prevent, 2, {}});
    check(swap.state().players[0].hand.concealed.front() == first);
    check(swap.state().players[1].hand.concealed.front() == second);
    check(swap.state().cardBetPot == 1000);

    Game allowed = swapBase.withState(swapState);
    allowed.apply({Action::Draw, 0, {}});
    allowed.apply({Action::Choose, 0, {}, {}, "swap"});
    allowed.apply({Action::Pass, 2, {}});
    check(allowed.state().players[0].hand.concealed.front() == second);
    check(allowed.state().players[1].hand.concealed.front() == first);

    bool found = false;
    for (std::uint32_t seed = 1; seed < 200 && !found; ++seed) {
        Game candidate(seed, GameMode::Saki);
        GameState cardState = candidate.state();
        cardState.activeCards[0] = motouchiNarukaCard;
        candidate = candidate.withState(std::move(cardState));
        for (TileId tile : candidate.state().players[0].hand.concealed) {
            int count = std::count_if(candidate.state().players[1].hand.concealed.begin(),
                                      candidate.state().players[1].hand.concealed.end(),
                                      [&](TileId held) {
                                          return tileType(held) == tileType(tile);
                                      });
            if (count < 2) {
                continue;
            }
            candidate.apply({Action::Draw, 0, {}});
            candidate.apply({Action::Discard, 0, tile});
            std::vector<Command> options = candidate.legalReactions(1);
            std::vector<Command>::const_iterator pon = std::find_if(
                options.begin(), options.end(), [](const Command& command) {
                    return command.action == Action::Pon;
                });
            if (pon == options.end()) {
                break;
            }
            candidate.apply(*pon);
            candidate.apply({Action::Pass, 2, {}});
            candidate.apply({Action::Pass, 3, {}});
            check(candidate.state().phase == Phase::Prevention);
            Game allowedCall = candidate;
            allowedCall.apply({Action::Pass, 0, {}});
            check(allowedCall.state().players[1].hand.melds.size() == 1);
            check(allowedCall.state().cardBetPot == 0);
            candidate.apply({Action::Prevent, 0, {}});
            check(candidate.state().phase == Phase::Draw);
            check(candidate.state().players[1].hand.melds.empty());
            check(candidate.state().cardBetPot == 1000);
            found = true;
            break;
        }
    }
    check(found);
}

void testDuelPaymentsAndRiichi() {
    GameState state = readyTsumo();
    state.activeCards[0] = meganDavinCard;
    state.activeCards[1] = motouchiNarukaCard;
    state.duelDecided[0] = true;
    state.honbaCount = 1;
    Game ordinaryPayments(state);
    ordinaryPayments.apply({Action::Draw, 0, {}});
    TileId winner = *ordinaryPayments.state().players[0].hand.drawn;
    ordinaryPayments.apply({Action::Win, 0, winner});

    state.duel = DuelState{0, 1};
    Game duelPayments(state);
    duelPayments.apply({Action::Draw, 0, {}});
    duelPayments.apply({Action::Win, 0, duelPayments.state().players[0].hand.drawn});
    const WinOutcome& ordinary = ordinaryPayments.state().wins.front();
    const WinOutcome& duel = duelPayments.state().wins.front();
    check(ordinary.payments.size() == duel.payments.size());
    for (size_t index = 0; index < ordinary.payments.size(); ++index) {
        const Payment& before = ordinary.payments[index];
        const Payment& after = duel.payments[index];
        check(after.points == before.points * (before.from == 1 ? 2 : 1));
    }

    GameState riichiState = readyTsumo();
    riichiState.activeCards[1] = meganDavinCard;
    riichiState.activeCards[2] = motouchiNarukaCard;
    riichiState.duelDecided[1] = true;
    riichiState.duel = DuelState{1, 2};
    Game outsider(riichiState);
    outsider.apply({Action::Draw, 0, {}});
    std::vector<TileId> riichiDiscards = outsider.legalRiichiDiscards(0);
    check(!riichiDiscards.empty());
    outsider.apply({Action::Riichi, 0, riichiDiscards.front()});
    check(!outsider.state().duel);
    check(!cardSuppressed(outsider.state(), 2));
}

void testNotenPairing() {
    GameState state = readyTsumo();
    state.activeCards[0] = meganDavinCard;
    state.activeCards[1] = motouchiNarukaCard;
    state.duelDecided[0] = true;
    state.duel = DuelState{0, 1};
    for (int player = 0; player < 4; ++player) {
        size_t simple = 0;
        while (simple < state.wall.live().size()) {
            int type = tileType(state.wall.live()[simple]);
            if (type < 27 && type % 9 != 0 && type % 9 != 8) {
                break;
            }
            ++simple;
        }
        check(simple < state.wall.live().size());
        TileId discard = state.wall.takeLive(simple);
        state.players[player].pond.push_back({discard, false, true});
        state.players[player].discardHistory.push_back({discard, false, true});
    }
    rebuildFuritenTiles(state);
    state.phase = Phase::DrawReveal;
    DrawRevealWindow reveal;
    reveal.structuralTenpai = {false, true, false, true};
    reveal.show = {false, true, false, true};
    reveal.responded = {true, true, true, false};
    state.drawReveal = reveal;
    Game game(state);
    game.apply({Action::ShowTenpai, 3, {}});
    check(game.state().phase == Phase::Ended);
    check(game.state().drawOutcome->payments.size() == 2);
    check(game.state().drawOutcome->payments[0].from == 0);
    check(game.state().drawOutcome->payments[0].to == 1);
    check(game.state().drawOutcome->payments[0].points == 3000);
    check(game.state().drawOutcome->payments[1].from == 2);
    check(game.state().drawOutcome->payments[1].to == 3);
    check(game.state().drawOutcome->payments[1].points == 1500);
}

int main() {
    try {
        testMeganAndSuppression();
        testWinGuaranteeAndProhibition();
        testNarukaPrevention();
        testDuelPaymentsAndRiichi();
        testNotenPairing();
        testOffTurnEventOrderAndInterruption();
        std::cout << "Effect order tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
