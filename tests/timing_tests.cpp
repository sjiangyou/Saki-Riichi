#include "Match.h"
#include <iostream>
#include <stdexcept>
#include <string>

using namespace riichi;

void check(bool condition, int line) {
    if (!condition) {
        throw std::runtime_error("Timing test failed at line " + std::to_string(line));
    }
}
#define check(condition) check((condition), __LINE__)

template <class Function> void rejects(Function function) {
    bool rejected = false;
    try {
        function();
    } catch (const std::exception&) {
        rejected = true;
    }
    check(rejected);
}

std::string key(TimingPoint point, const std::string& name) {
    return name + std::to_string(static_cast<int>(point));
}

struct MarkerPolicy : TimingPolicy {
    std::string name;
    explicit MarkerPolicy(std::string policyName) : name(std::move(policyName)) {
    }
    std::vector<std::string> options(const GameState& state, TimingPoint point,
                                     int player) const override {
        if (point == TimingPoint::AfterDiscard) {
            return {};
        }
        if (name == "second" && point == TimingPoint::BeforeDraw &&
            !state.players[player].abilityState.contains(key(point, "first"))) {
            return {};
        }
        if (state.players[player].abilityState.contains(key(point, name))) {
            return {};
        }
        return {name};
    }
    void resolve(GameState& state, TimingPoint point, int player,
                 const std::string&) const override {
        state.players[player].abilityState[key(point, name)] = 1;
    }
};

struct BrokenPolicy : TimingPolicy {
    std::vector<std::string> options(const GameState&, TimingPoint point,
                                     int player) const override {
        return point == TimingPoint::BeforeDraw && player == 0
                   ? std::vector<std::string>{"break"} : std::vector<std::string>{};
    }
    void resolve(GameState& state, TimingPoint, int, const std::string&) const override {
        state.players[1].hand.concealed.push_back(state.players[0].hand.concealed.front());
    }
};

int main() {
    try {
        std::vector<std::shared_ptr<const TimingPolicy>> policies = {
            std::make_shared<MarkerPolicy>("first"),
            std::make_shared<MarkerPolicy>("second")};
        Game game(123, {}, std::make_shared<ReactionPolicy>(),
                  std::make_shared<HandRules>(), nullptr, policies, GameMode::Saki);
        check(game.state().phase == Phase::Choice);
        check(game.state().choice->point == TimingPoint::BeforeDraw);
        rejects([&] { game.apply({Action::Draw, 0, {}}); });
        rejects([&] { game.apply({Action::Choose, 1, {}, {}, "first"}); });
        rejects([&] { game.apply({Action::Choose, 0, {}, {}, "unknown"}); });
        check(game.state().history.empty());
        for (int player = 0; player < 4; ++player) {
            for (const std::string& name : {"first", "second"}) {
                check(game.state().choice->player == player);
                check(game.state().choice->options == std::vector<std::string>{name});
                game.apply({Action::Choose, player, {}, {}, name});
            }
        }
        check(game.state().phase == Phase::Draw);
        check(game.state().history.size() == 8);
        game.apply({Action::Draw, 0, {}});
        check(game.state().phase == Phase::Choice);
        check(game.state().choice->point == TimingPoint::BeforeDiscard);
        for (int player = 0; player < 4; ++player) {
            for (int policy = 0; policy < 2; ++policy) {
                check(game.state().choice->player == player);
                game.apply({Action::Pass, player, {}});
            }
        }
        check(game.state().phase == Phase::Discard);
        check(game.state().players[0].abilityState.contains(key(TimingPoint::BeforeDiscard,
                                                                "first")) == false);
        game.apply({Action::Discard, 0, game.state().players[0].hand.drawn});
        check(game.state().phase == Phase::Reaction);
        for (int player = 1; player < 4; ++player) {
            game.apply({Action::Pass, player, {}});
        }
        check(game.state().phase == Phase::Choice);
        check(game.state().choice->point == TimingPoint::AfterReaction);
        for (int offset = 0; offset < 4; ++offset) {
            int player = (1 + offset) % 4;
            for (const std::string& name : {"first", "second"}) {
                check(game.state().choice->player == player);
                game.apply({Action::Choose, player, {}, {}, name});
            }
        }
        check(game.state().phase == Phase::Draw);
        check(game.state().currentPlayer == 1);
        game.apply({Action::Draw, 1, {}});
        for (int offset = 0; offset < 4; ++offset) {
            int player = (1 + offset) % 4;
            for (int policy = 0; policy < 2; ++policy) {
                check(game.state().choice->player == player);
                game.apply({Action::Pass, player, {}});
            }
        }
        check(game.state().phase == Phase::Discard);
        Game::validateIntegrity(game.state());

        Game bad(123, {}, std::make_shared<ReactionPolicy>(),
                 std::make_shared<HandRules>(), nullptr,
                 {std::make_shared<BrokenPolicy>()}, GameMode::Saki);
        check(bad.state().phase == Phase::Choice);
        rejects([&] { bad.apply({Action::Choose, 0, {}, {}, "break"}); });
        check(bad.state().history.empty());
        check(bad.state().phase == Phase::Choice);
        bad.apply({Action::Pass, 0, {}});
        check(bad.state().phase == Phase::Draw);

        Game fresh(456, GameMode::Saki);
        Game nextHand = game.withState(fresh.state());
        check(nextHand.state().phase == Phase::Choice);
        check(nextHand.state().choice->point == TimingPoint::BeforeDraw);
        check(nextHand.state().choice->player == 0);

        Game opening(789, {}, std::make_shared<ReactionPolicy>(),
                     std::make_shared<HandRules>(), nullptr,
                     {std::make_shared<MarkerPolicy>("first")}, GameMode::Saki);
        MatchRules sakiRules;
        sakiRules.mode = GameMode::Saki;
        Match match(std::move(opening), 789, sakiRules);
        for (int player = 0; player < 4; ++player) {
            const std::vector<CardId>& cards = match.viewFor(player).yourCards;
            std::vector<CardId>::const_iterator choice = std::find_if(
                cards.begin(), cards.end(), [](CardId card) {
                    return card != yumenoMahoCard &&
                           card != oohoshiAwaiCard &&
                           card != shimizudaniRyuukaCard;
                });
            check(choice != cards.end());
            match.chooseCard(player, *choice);
        }
        int commands = 0;
        while (match.settlements().empty()) {
            check(++commands < 5000);
            const GameState& state = match.game().state();
            if (state.phase == Phase::Choice) {
                match.apply({Action::Pass, state.choice->player, {}});
            } else if (state.phase == Phase::Draw) {
                match.apply({Action::Draw, state.currentPlayer, {}});
            } else if (state.phase == Phase::Discard) {
                match.apply({Action::Discard, state.currentPlayer,
                             state.players[state.currentPlayer].hand.concealed.front()});
            } else {
                check(state.phase == Phase::Reaction);
                for (int player = 0; player < 4; ++player) {
                    if (player != state.reaction->discarder &&
                        !state.reaction->responses[player]) {
                        match.apply({Action::Pass, player, {}});
                        break;
                    }
                }
            }
        }
        check(!match.finished());
        for (int player = 0; player < 4; ++player) {
            match.decideMulligan(player, false);
        }
        for (int player = 0; player < 4; ++player) {
            match.chooseCard(player, match.viewFor(player).yourCards.front());
        }
        check(match.game().state().phase == Phase::Choice);
        check(match.game().state().choice->point == TimingPoint::BeforeDraw);

        std::cout << "Timing tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
