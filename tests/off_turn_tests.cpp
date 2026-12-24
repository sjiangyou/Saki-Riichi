#include "Game.h"
#include "TileSwap.h"
#include "View.h"
#include <iostream>
#include <source_location>
#include <stdexcept>

using namespace riichi;

void check(bool condition, std::source_location location = std::source_location::current()) {
    if (!condition) {
        throw std::runtime_error("Off-turn check failed at line " +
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

struct FirstPolicy : TimingPolicy {
    std::vector<std::string> options(const GameState& state, TimingPoint point,
                                     int player) const override {
        if (point != TimingPoint::AfterDiscard ||
            player == state.reaction->discarder) {
            return {};
        }
        return {"mark"};
    }
    void resolve(GameState& state, TimingPoint, int player,
                 const std::string&) const override {
        state.players[player].abilityState["marked"] = 1;
    }
};

struct SecondPolicy : TimingPolicy {
    std::vector<std::string> options(const GameState& state, TimingPoint point,
                                     int player) const override {
        return point == TimingPoint::AfterDiscard &&
                       state.players[player].abilityState.contains("marked")
                   ? std::vector<std::string>{"follow"} : std::vector<std::string>{};
    }
    void resolve(GameState& state, TimingPoint, int player,
                 const std::string&) const override {
        state.players[player].abilityState["followed"] = 1;
    }
};

struct OfferedSwap : TimingPolicy {
    size_t handIndex;
    explicit OfferedSwap(size_t index) : handIndex(index) {
    }
    std::vector<std::string> options(const GameState&, TimingPoint point,
                                     int player) const override {
        return point == TimingPoint::AfterDiscard && player == 1
                   ? std::vector<std::string>{"swap"} : std::vector<std::string>{};
    }
    void resolve(GameState& state, TimingPoint, int, const std::string&) const override {
        int source = state.reaction->discarder;
        swapTiles(state, {TileZone::Pond, state.players[source].pond.size() - 1,
                          source},
                  {TileZone::ConcealedHand, handIndex, 2});
    }
};

struct BrokenPolicy : TimingPolicy {
    std::vector<std::string> options(const GameState&, TimingPoint point,
                                     int player) const override {
        return point == TimingPoint::AfterDiscard && player == 1
                   ? std::vector<std::string>{"break"} : std::vector<std::string>{};
    }
    void resolve(GameState& state, TimingPoint, int, const std::string&) const override {
        state.players[1].hand.concealed.push_back(state.players[0].pond.back().tile);
    }
};

int main() {
    try {
        Game ordinary(71);
        ordinary.apply({Action::Draw, 0, {}});
        ordinary.apply({Action::Discard, 0, ordinary.state().players[0].hand.drawn});
        check(ordinary.state().phase == Phase::Reaction);

        Game ordered(71, {}, std::make_shared<ReactionPolicy>(),
                     std::make_shared<HandRules>(), nullptr,
                     {std::make_shared<FirstPolicy>(),
                      std::make_shared<SecondPolicy>()}, GameMode::Saki);
        ordered.apply({Action::Draw, 0, {}});
        TileId discarded = *ordered.state().players[0].hand.drawn;
        ordered.apply({Action::Discard, 0, discarded});
        check(ordered.state().phase == Phase::Choice);
        check(ordered.state().choice->point == TimingPoint::AfterDiscard);
        check(ordered.state().choice->player == 1);
        check(ordered.state().choice->options == std::vector<std::string>{"mark"});
        check(ordered.state().reaction->tile == discarded);
        rejects([&] { ordered.apply({Action::Pass, 2, {}}); });
        rejects([&] { ordered.apply({Action::Draw, 0, {}}); });
        rejects([&] { ordered.apply({Action::Choose, 1, {}, {}, "follow"}); });
        check(ordered.state().history.size() == 2);
        ordered.apply({Action::Choose, 1, {}, {}, "mark"});
        check(ordered.state().choice->player == 1);
        check(ordered.state().choice->options == std::vector<std::string>{"follow"});
        ordered.apply({Action::Choose, 1, {}, {}, "follow"});
        check(ordered.state().choice->player == 2);
        check(ordered.state().choice->options == std::vector<std::string>{"mark"});
        ordered.apply({Action::Pass, 2, {}});
        check(ordered.state().choice->player == 3);
        ordered.apply({Action::Choose, 3, {}, {}, "mark"});
        check(ordered.state().choice->player == 3);
        ordered.apply({Action::Pass, 3, {}});
        check(ordered.state().phase == Phase::Reaction);
        check(ordered.state().players[0].abilityState.empty());
        check(!ordered.state().players[2].abilityState.contains("followed"));
        check(ordered.state().players[1].abilityState.contains("followed"));
        for (int player = 1; player < 4; ++player) {
            ordered.apply({Action::Pass, player, {}});
        }
        check(ordered.state().phase == Phase::Draw);
        check(ordered.state().currentPlayer == 1);
        Game::validateIntegrity(ordered.state());

        std::uint32_t swapSeed = 0;
        size_t swapIndex = 0;
        bool found = false;
        for (std::uint32_t seed = 0; seed < 1000 && !found; ++seed) {
            Game candidate(seed);
            for (size_t index = 0; index < candidate.state().players[2].hand.concealed.size();
                 ++index) {
                int type = tileType(candidate.state().players[2].hand.concealed[index]);
                int copies = 0;
                for (TileId tile : candidate.state().players[1].hand.concealed) {
                    copies += tileType(tile) == type;
                }
                if (copies >= 2) {
                    swapSeed = seed;
                    swapIndex = index;
                    found = true;
                    break;
                }
            }
        }
        check(found);
        Game swapped(swapSeed, {}, std::make_shared<ReactionPolicy>(),
                     std::make_shared<HandRules>(), nullptr,
                     {std::make_shared<OfferedSwap>(swapIndex)}, GameMode::Saki);
        swapped.apply({Action::Draw, 0, {}});
        TileId original = *swapped.state().players[0].hand.drawn;
        TileId replacement = swapped.state().players[2].hand.concealed[swapIndex];
        swapped.apply({Action::Discard, 0, original});
        check(swapped.state().phase == Phase::Choice);
        check(viewFor(swapped.state(), 1).choice->point == TimingPoint::AfterDiscard);
        check(!viewFor(swapped.state(), 2).choice);
        swapped.apply({Action::Choose, 1, {}, {}, "swap"});
        check(swapped.state().phase == Phase::Reaction);
        check(swapped.state().players[0].pond.back().tile == replacement);
        check(swapped.state().players[0].discardHistory.back().tile == original);
        check(swapped.state().reaction->tile == replacement);
        check(viewFor(swapped.state(), 1).reaction->tile->type == tileType(replacement));
        std::optional<Command> pon;
        for (const Command& reaction : swapped.legalReactions(1)) {
            if (reaction.action == Action::Pon) {
                pon = reaction;
            }
        }
        check(pon && pon->tile == replacement);
        swapped.apply(*pon);
        swapped.apply({Action::Pass, 2, {}});
        swapped.apply({Action::Pass, 3, {}});
        check(swapped.state().phase == Phase::Discard);
        check(swapped.state().currentPlayer == 1);
        check(swapped.state().players[1].hand.melds.back().calledTile == replacement);
        Game::validateIntegrity(swapped.state());

        Game broken(71, {}, std::make_shared<ReactionPolicy>(),
                    std::make_shared<HandRules>(), nullptr,
                    {std::make_shared<BrokenPolicy>()}, GameMode::Saki);
        broken.apply({Action::Draw, 0, {}});
        broken.apply({Action::Discard, 0, broken.state().players[0].hand.drawn});
        size_t historySize = broken.state().history.size();
        rejects([&] { broken.apply({Action::Choose, 1, {}, {}, "break"}); });
        check(broken.state().phase == Phase::Choice);
        check(broken.state().history.size() == historySize);
        broken.apply({Action::Pass, 1, {}});
        check(broken.state().phase == Phase::Reaction);

        std::cout << "Off-turn tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
