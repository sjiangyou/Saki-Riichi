#include "Game.h"
#include "Match.h"
#include "View.h"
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
            throw std::runtime_error("Shape/call card test failed at line " +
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

    std::array<int, 13> range(int start) {
        std::array<int, 13> result{};
        std::iota(result.begin(), result.end(), start);
        return result;
    }

    GameState dealt(const std::array<std::array<int, 13>, 4>& hands, int firstDraw) {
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
        GameState state{Wall(order)};
        state.mode = GameMode::Saki;
        for (int index = 0; index < 13; ++index) {
            for (Player& player : state.players) {
                player.hand.concealed.push_back(state.wall.draw());
            }
        }
        return state;
    }

    Hand handFromTypes(const std::vector<int>& types) {
        Hand hand;
        std::array<int, 34> copies{};
        for (int type : types) {
            int firstCopy = type == 4 || type == 13 || type == 22 ? 1 : 0;
            hand.concealed.push_back(
                static_cast<TileId>(4 * type + firstCopy + copies[type]++));
        }
        hand.drawn = hand.concealed.back();
        return hand;
    }

    bool hasYaku(const ScoreResult& result, const std::string& name) {
        return std::any_of(result.yaku.begin(), result.yaku.end(),
                           [&](const Yaku& yaku) { return yaku.name == name; });
    }

    std::optional<Command> findAction(const std::vector<Command>& commands, Action action) {
        std::vector<Command>::const_iterator found =
            std::find_if(commands.begin(), commands.end(),
                         [&](const Command& command) { return command.action == action; });
        return found == commands.end() ? std::nullopt : std::optional<Command>(*found);
    }

    Game offeredTo(int mayaSeat, bool ronOpponent = false) {
        std::array<std::array<int, 13>, 4> hands =
            {range(13), range(0), range(13), range(0)};
        if (ronOpponent) {
            hands[1] = {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 3};
        }
        if (mayaSeat == 2) {
            hands[2] = range(0);
            hands[1] = range(13);
        }
        GameState state = dealt(hands, 3);
        state.activeCards[mayaSeat] = mayaYukikoCard;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        TileId tile = *game.state().players[0].hand.drawn;
        game.apply({Action::Discard, 0, tile});
        check(game.state().phase == Phase::Reaction);
        return game;
    }
}

int main() {
    try {
        for (std::array<int, 3> sequence :
             {std::array<int, 3>{27, 28, 29}, {28, 29, 30}, {31, 32, 33}}) {
            check(isSequence(sequence, true));
            check(!isSequence(sequence));
        }
        check(!isSequence({27, 29, 30}, true));
        check(!isSequence({29, 30, 27}, true));

        Hand kaoriHand = handFromTypes(
            {0, 1, 2, 12, 13, 14, 21, 22, 23, 31, 32, 33, 30, 30});
        WinContext context;
        context.winner = 0;
        context.source = 1;
        context.dealer = 0;
        context.seatWind = 27;
        context.roundWind = 27;
        context.tsumo = false;
        context.winningTile = kaoriHand.drawn;
        GameState scoreState{1};
        scoreState.mode = GameMode::Saki;
        scoreState.activeCards[0] = senooKaoriCard;
        scoreState.players[0].hand = kaoriHand;
        ScoringPolicy scoring;
        ScoreResult noDora = scoring.score(scoreState, context);
        check(noDora.eligible && noDora.han == 1 && noDora.abilityHan == 1);
        context.doraIndicators = {static_cast<TileId>(29 * 4)};
        ScoreResult withDora = scoring.score(scoreState, context);
        check(withDora.eligible && withDora.doraHan == 2 &&
              withDora.abilityHan == 0 && withDora.han == 2);
        scoreState.activeCards[0].reset();
        rejects([&] { scoring.score(scoreState, context); });

        Hand pinfuHand = handFromTypes(
            {28, 29, 9, 10, 11, 18, 19, 20, 0, 1, 2, 4, 4, 27});
        scoreState.activeCards[0] = senooKaoriCard;
        scoreState.players[0].hand = pinfuHand;
        context.winningTile = pinfuHand.drawn;
        context.doraIndicators.clear();
        ScoreResult pinfu = scoring.score(scoreState, context);
        check(pinfu.eligible && hasYaku(pinfu, "pinfu") &&
              pinfu.decomposition.wait == WaitShape::Ryanmen);
        pinfuHand.concealed.back() = static_cast<TileId>(30 * 4);
        pinfuHand.drawn = pinfuHand.concealed.back();
        scoreState.players[0].hand = pinfuHand;
        context.winningTile = pinfuHand.drawn;
        ScoreResult northPinfu = scoring.score(scoreState, context);
        check(northPinfu.eligible && hasYaku(northPinfu, "pinfu") &&
              northPinfu.decomposition.wait == WaitShape::Ryanmen);

        std::array<std::array<int, 13>, 4> honorHands =
            {range(13), range(0), range(0), range(13)};
        honorHands[1][0] = 28;
        honorHands[1][1] = 29;
        GameState honorState = dealt(honorHands, 27);
        honorState.activeCards[1] = senooKaoriCard;
        Game honorCall(honorState);
        honorCall.apply({Action::Draw, 0, {}});
        TileId east = *honorCall.state().players[0].hand.drawn;
        honorCall.apply({Action::Discard, 0, east});
        std::optional<Command> honorChii =
            findAction(honorCall.legalReactions(1), Action::Chii);
        check(honorChii.has_value());
        honorCall.apply(*honorChii);
        honorCall.apply({Action::Pass, 2, {}});
        honorCall.apply({Action::Pass, 3, {}});
        check(honorCall.state().players[1].hand.melds.size() == 1);
        check(honorCall.state().players[1].hand.melds[0].kind == MeldKind::Sequence);
        check(honorCall.state().meldLegal[1]);

        ReactionPolicy priority;
        Game priorityGame = offeredTo(3);
        std::optional<Command> ordinaryChii =
            findAction(priorityGame.legalReactions(3), Action::Chii);
        check(ordinaryChii.has_value());
        check(priority.priority(priorityGame.state(), *ordinaryChii) >
              priority.priority(priorityGame.state(), {Action::Win, 1,
                                                        priorityGame.state().reaction->tile}));
        priorityGame.apply({Action::DeclareLeftHand, 3, {}});
        check(priorityGame.state().mayaLeftHandActive[3]);
        check(findAction(priorityGame.legalReactions(3), Action::ClosedChii).has_value());
        Game ordinary(1, GameMode::Ordinary);
        rejects([&] { ordinary.apply({Action::DeclareLeftHand, 0, {}}); });

        Game maya = offeredTo(3, true);
        TileId offered = maya.state().reaction->tile;
        check(findAction(maya.legalReactions(1), Action::Win).has_value());
        std::optional<Command> closed = findAction(maya.legalReactions(3), Action::ClosedChii);
        check(closed.has_value());
        maya.apply({Action::Win, 1, offered});
        maya.apply({Action::Pass, 2, {}});
        maya.apply(*closed);
        check(maya.state().phase == Phase::Discard && maya.state().currentPlayer == 3);
        check(maya.state().players[1].temporaryFuriten && maya.state().wins.empty());
        check(maya.state().mayaLeftHandActive[3] && maya.state().mayaLeftHandUsed[3]);
        check(maya.state().mayaChiiSources[3] & 1u);
        GameView rightView = viewFor(maya.state(), 1);
        check(rightView.seats[3].leftHandPlay);
        check(rightView.seats[3].hand.back().face.has_value());
        check(rightView.seats[3].hand.back().face->type == tileType(offered));
        check(rightView.seats[3].hand.back().closedChiiSourceOffset == 1);
        rejects([&] { maya.apply({Action::DeclareLeftHand, 3, {}}); });

        Game riichiRon = offeredTo(3, true);
        GameState riichiState = riichiRon.state();
        riichiState.players[1].riichi = true;
        riichiRon = riichiRon.withState(riichiState);
        TileId riichiOffer = riichiRon.state().reaction->tile;
        check(findAction(riichiRon.legalReactions(1), Action::Win).has_value());
        std::optional<Command> riichiChii =
            findAction(riichiRon.legalReactions(3), Action::Chii);
        check(riichiChii.has_value());
        riichiRon.apply({Action::Win, 1, riichiOffer});
        riichiRon.apply({Action::Pass, 2, {}});
        riichiRon.apply(*riichiChii);
        check(riichiRon.state().players[1].riichiFuriten);

        for (int seat : {1, 2}) {
            Game side = offeredTo(seat);
            std::optional<Command> option =
                findAction(side.legalReactions(seat), Action::ClosedChii);
            check(option.has_value());
            for (int player = 1; player < 4; ++player) {
                if (player == seat) {
                    side.apply(*option);
                } else {
                    side.apply({Action::Pass, player, {}});
                }
            }
            GameView view = viewFor(side.state(), 0);
            const SeatView& shown = view.seats[seat];
            size_t position = 0;
            while (position < shown.hand.size() &&
                   !shown.hand[position].closedChiiSourceOffset) {
                ++position;
            }
            check(position < shown.hand.size() && shown.hand[position].face.has_value());
            if (seat == 1) {
                check(position == 0 && shown.hand[position].closedChiiSourceOffset == 3);
            } else {
                check(position > 0 && position + 1 < shown.hand.size() &&
                      shown.hand[position].closedChiiSourceOffset == 2);
            }
        }

        Game used = offeredTo(3);
        GameState usedState = used.state();
        usedState.mayaLeftHandUsed[3] = true;
        used = used.withState(usedState);
        check(!findAction(used.legalReactions(3), Action::ClosedChii));
        check(findAction(used.legalReactions(3), Action::Chii).has_value());
        rejects([&] { used.apply({Action::DeclareLeftHand, 3, {}}); });
        Game another = offeredTo(1);
        GameState anotherState = another.state();
        anotherState.mayaLeftHandUsed[3] = true;
        another = another.withState(anotherState);
        check(findAction(another.legalReactions(1), Action::ClosedChii).has_value());

        GameState paymentState{1};
        paymentState.mode = GameMode::Saki;
        paymentState.activeCards[0] = mayaYukikoCard;
        paymentState.mayaChiiSources[0] = (1u << 1) | (1u << 3);
        ScoreResult score;
        score.eligible = true;
        score.basePoints = 1000;
        WinContext tsumo;
        tsumo.winner = 0;
        tsumo.source = 0;
        tsumo.dealer = 0;
        tsumo.tsumo = true;
        std::vector<Payment> payments = scoring.settle(paymentState, tsumo, score);
        check(payments.size() == 3);
        check(payments[0].points == 2000 && payments[1].points == 2000 &&
              payments[2].points == 2000);

        const std::array<int, 13> winningHand =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
        GameState mayaPaymentState =
            dealt({winningHand, range(0), range(13), range(13)}, 31);
        mayaPaymentState.activeCards[0] = mayaYukikoCard;
        mayaPaymentState.mayaChiiSources[0] = (1u << 1) | (1u << 3);
        mayaPaymentState.honbaCount = 1;
        Game mayaPayment(mayaPaymentState);
        mayaPayment.apply({Action::Draw, 0, {}});
        mayaPayment.apply({Action::Win, 0, mayaPayment.state().players[0].hand.drawn});
        mayaPaymentState.activeCards[0].reset();
        Game basePayment(mayaPaymentState);
        basePayment.apply({Action::Draw, 0, {}});
        basePayment.apply({Action::Win, 0, basePayment.state().players[0].hand.drawn});
        check(mayaPayment.state().wins[0].payments.size() == 3);
        for (size_t index = 0; index < 3; ++index) {
            const Payment& maya = mayaPayment.state().wins[0].payments[index];
            const Payment& base = basePayment.state().wins[0].payments[index];
            check(maya.points == base.points * (maya.from == 1 || maya.from == 3 ? 2 : 1));
        }

        Game matchHand = offeredTo(3, true);
        GameState matchState = matchHand.state();
        matchState.mayaLeftHandUsed[3] = true;
        matchHand = matchHand.withState(matchState);
        MatchRules rules;
        rules.mode = GameMode::Saki;
        Match match(matchHand, 177, rules);
        for (int player = 0; player < 4; ++player) {
            match.chooseCard(player, match.viewFor(player).yourCards.front());
        }
        TileId matchOffer = match.game().state().reaction->tile;
        match.apply({Action::Win, 1, matchOffer});
        match.apply({Action::Pass, 2, {}});
        match.apply({Action::Pass, 3, {}});
        check(match.cardPhase() == CardPhase::Mulligan);
        for (int player : {0, 2, 3}) {
            match.decideMulligan(player, false);
        }
        check(match.cardPhase() == CardPhase::Select);
        check(match.game().state().mayaLeftHandUsed[3] &&
              !match.game().state().mayaLeftHandActive[3] &&
              !match.game().state().mayaLeftHandUsed[1]);

        std::cout << "shape_call_cards_tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
