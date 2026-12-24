#include "Match.h"
#include "TileSwap.h"
#include <iostream>
#include <source_location>
#include <stdexcept>

using namespace riichi;

void check(bool condition, std::source_location location = std::source_location::current()) {
    if (!condition) {
        throw std::runtime_error("Mode boundary check failed at line " +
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

struct InertActionPolicy : ActionPolicy {};
struct InertReactionPolicy : ReactionPolicy {};

int main() {
    try {
        Game ordinary(42);
        check(ordinary.mode() == GameMode::Ordinary);
        check(ordinary.state().activeCards ==
              (std::array<std::optional<CardId>, 4>{}));
        check(ordinary.state().phase == Phase::Draw);
        check(ordinary.legalKans(0).empty());
        size_t eventCount = ordinary.state().history.size();
        for (Action action : {Action::Po, Action::Chan, Action::ClosedChii,
                              Action::Anchan, Action::Shouminchan,
                              Action::Shouminpon, Action::Choose,
                              Action::DiscardFaceDown, Action::Prevent}) {
            rejects([&] { ordinary.apply({action, 0, {}}); });
            check(ordinary.state().history.size() == eventCount);
            check(ordinary.state().phase == Phase::Draw);
        }

        rejects([&] {
            Game blocked(42, {std::make_shared<InertActionPolicy>()});
        });
        rejects([&] {
            Game blocked(42, {}, std::make_shared<InertReactionPolicy>());
        });
        Game saki(42, GameMode::Saki);
        check(saki.mode() == GameMode::Saki);
        Game configuredSaki(42, {std::make_shared<InertActionPolicy>()},
                            std::make_shared<InertReactionPolicy>(),
                            std::make_shared<HandRules>(), nullptr, {}, GameMode::Saki);
        check(configuredSaki.mode() == GameMode::Saki);

        GameState state = ordinary.state();
        state.activeCards[0] = 0;
        rejects([&] { Game blocked(state); });
        state = ordinary.state();
        state.duel = DuelState{0, 1};
        rejects([&] { Game blocked(state); });
        state = ordinary.state();
        state.players[0].abilityState["effect"] = 1;
        rejects([&] { Game blocked(state); });
        state = ordinary.state();
        state.mode = GameMode::Saki;
        rejects([&] { ordinary.withState(state); });

        state = ordinary.state();
        TileId first = state.players[0].hand.concealed.front();
        TileId second = state.players[1].hand.concealed.front();
        rejects([&] {
            swapTiles(state, {TileZone::ConcealedHand, 0, 0},
                      {TileZone::ConcealedHand, 0, 1});
        });
        check(state.players[0].hand.concealed.front() == first);
        check(state.players[1].hand.concealed.front() == second);
        rejects([&] { setAsideTile(state, {TileZone::LiveWall, 0}, 0); });
        rejects([&] { selectDrawSource(state, 0, {TileZone::LiveWall, 0}); });
        rejects([&] { requestExtraTurn(state, 0); });
        rejects([&] { revealTileTo(state, first, 1); });
        check(state.setAside.empty());
        check(!state.pendingDrawSource);
        check(!state.pendingExtraTurnPlayer);
        check(state.visibility.tileRevealTo[first] == 0);

        Match ordinaryMatch(42);
        check(ordinaryMatch.rules().mode == GameMode::Ordinary);
        check(ordinaryMatch.game().mode() == GameMode::Ordinary);
        check(ordinaryMatch.cardPhase() == CardPhase::None);
        check(ordinaryMatch.viewFor(0).yourCards.empty());
        rejects([&] { ordinaryMatch.chooseCard(0, 0); });
        MatchRules sakiRules;
        sakiRules.mode = GameMode::Saki;
        Match sakiMatch(42, sakiRules);
        check(sakiMatch.game().mode() == GameMode::Saki);
        check(sakiMatch.cardPhase() == CardPhase::Select);
        check(sakiMatch.viewFor(0).yourCards.size() == 6);
        rejects([&] { Match mismatch(Game(42), 42, sakiRules); });
        rejects([&] { Match mismatch(Game(42, GameMode::Saki), 42); });

        std::cout << "Mode boundary tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
