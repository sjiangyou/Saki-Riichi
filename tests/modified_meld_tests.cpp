#include "Game.h"
#include "TileSwap.h"
#include "View.h"
#include <algorithm>
#include <array>
#include <iostream>
#include <numeric>
#include <stdexcept>

using namespace riichi;

void check(bool condition, int line) {
    if (!condition) {
        throw std::runtime_error("Modified meld test failed at line " + std::to_string(line));
    }
}
#define check(condition) check((condition), __LINE__)

template <class Function> void rejects(Function function) {
    bool rejected = false;
    try { function(); } catch (const std::exception&) { rejected = true; }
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

struct SpecialRules : HandRules {
    bool canOwnMeld(const GameState& state, int owner, const Meld& meld) const override {
        if ((meld.kind == MeldKind::Pair && owner == 1) ||
            (meld.kind == MeldKind::SequenceQuad && (owner == 0 || owner == 1))) {
            try {
                validateOrdinaryHand({}, {meld});
                return true;
            } catch (const std::exception&) {
                return false;
            }
        }
        return HandRules::canOwnMeld(state, owner, meld);
    }
};

struct WindRules : HandRules {
    bool canOwnMeld(const GameState& state, int owner, const Meld& meld) const override {
        if (owner == 0 && meld.kind == MeldKind::Triplet && meld.tiles.size() == 3 &&
            std::all_of(meld.tiles.begin(), meld.tiles.end(), [](TileId tile) {
                return tileType(tile) >= 27 && tileType(tile) <= 30;
            })) {
            return true;
        }
        return HandRules::canOwnMeld(state, owner, meld);
    }
};

struct SpecialReactions : ReactionPolicy {
    bool permitsSpecialCall(const GameState&, const Command& command) const override {
        return command.player == 1 &&
               (command.action == Action::Po || command.action == Action::Chan);
    }
};

struct MayaReactions : ReactionPolicy {
    bool eligible(const GameState& state, const Command& command) const override {
        if (command.player == 3 && (command.action == Action::Chii ||
                                    command.action == Action::ClosedChii)) {
            if (!state.reaction || state.reaction->kind != ReactionKind::Discard ||
                state.wall.empty() || command.consumed.size() != 2) {
                return false;
            }
            std::array<int, 3> types = {tileType(state.reaction->tile),
                                        tileType(command.consumed[0]),
                                        tileType(command.consumed[1])};
            std::sort(types.begin(), types.end());
            return types[0] < 27 && types[0] / 9 == types[2] / 9 &&
                   types[1] == types[0] + 1 && types[2] == types[1] + 1;
        }
        return ReactionPolicy::eligible(state, command);
    }
    int priority(const GameState& state, const Command& command) const override {
        if (command.player == 3 && (command.action == Action::Chii ||
                                    command.action == Action::ClosedChii)) {
            return 110;
        }
        return ReactionPolicy::priority(state, command);
    }
};

std::optional<Command> findAction(const std::vector<Command>& choices, Action action) {
    auto found = std::find_if(choices.begin(), choices.end(),
                              [&](const Command& command) { return command.action == action; });
    return found == choices.end() ? std::nullopt : std::optional<Command>(*found);
}

void passRemaining(Game& game) {
    int source = game.state().reaction->discarder;
    for (int player = 0; player < 4; ++player) {
        if (player != source && !game.state().reaction->responses[player]) {
            game.apply({Action::Pass, player, {}});
        }
    }
}

Hand handFromTypes(const std::vector<int>& concealed,
                   const std::vector<std::pair<MeldKind, std::vector<int>>>& fixed,
                   bool fixedConcealed = false) {
    std::array<int, 34> copies{};
    Hand hand;
    for (const auto& [kind, types] : fixed) {
        Meld meld;
        meld.kind = kind;
        meld.concealed = fixedConcealed;
        for (int type : types) {
            check(copies[type] < 4);
            meld.tiles.push_back(static_cast<TileId>(4 * type + copies[type]++));
        }
        hand.melds.push_back(std::move(meld));
    }
    for (int type : concealed) {
        check(copies[type] < 4);
        hand.concealed.push_back(static_cast<TileId>(4 * type + copies[type]++));
    }
    return hand;
}

ScoreResult score(Hand hand, int winningType) {
    WinContext context;
    auto found = std::find_if(hand.concealed.begin(), hand.concealed.end(),
                              [&](TileId tile) { return tileType(tile) == winningType; });
    check(found != hand.concealed.end());
    context.winningTile = *found;
    return ScoringPolicy().score(hand, context);
}

bool hasYaku(const ScoreResult& result, const std::string& name, int han = -1) {
    return std::any_of(result.yaku.begin(), result.yaku.end(), [&](const Yaku& yaku) {
        return yaku.name == name && (han < 0 || yaku.han == han);
    });
}

int main() {
    try {
        Hand poSeven = handFromTypes({27, 27, 28, 28, 29, 29, 30, 30, 31, 31, 32, 32},
                                     {{MeldKind::Pair, {0, 0}}});
        ScoreResult seven = score(poSeven, 32);
        check(hasYaku(seven, "chiitoitsu", 1) && seven.fu == 25);
        check(seven.decomposition.shape == HandShape::SevenPairs);
        GameState kurumiScore{0};
        kurumiScore.mode = GameMode::Saki;
        kurumiScore.players[0].hand = poSeven;
        kurumiScore.activeCards[0] = kakuraKurumiCard;
        WinContext kurumiContext;
        kurumiContext.winner = 0;
        kurumiContext.source = 0;
        kurumiContext.tsumo = true;
        kurumiContext.winningTile = poSeven.concealed.back();
        ScoreResult kurumiSeven = ScoringPolicy().score(kurumiScore, kurumiContext);
        check(hasYaku(kurumiSeven, "chiitoitsu", 2));
        kurumiScore.activeCards[1] = meganDavinCard;
        kurumiScore.duel = DuelState{1, 0};
        check(hasYaku(ScoringPolicy().score(kurumiScore, kurumiContext), "chiitoitsu", 1));

        Hand poStandard = handFromTypes(
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 4, 5, 6},
            {{MeldKind::Pair, {27, 27}}});
        ScoreResult standard = score(poStandard, 4);
        check(standard.decomposition.shape == HandShape::Standard);
        check(standard.decomposition.pair == 27 && standard.decomposition.pairFixed);
        Hand preWin = poStandard;
        preWin.concealed.erase(std::find_if(preWin.concealed.begin(), preWin.concealed.end(),
                                           [](TileId tile) { return tileType(tile) == 4; }));
        HandRules rules;
        std::vector<int> waits = rules.waits(preWin);
        check(std::find(waits.begin(), waits.end(), 4) != waits.end());
        check(rules.distance(preWin) == 0);
        Hand fixedPoWait = handFromTypes(
            {9, 10, 11, 18, 19, 20, 6, 7, 8, 27, 27},
            {{MeldKind::Pair, {0, 0}}});
        waits = rules.waits(fixedPoWait);
        check(std::find(waits.begin(), waits.end(), 0) == waits.end());

        Hand pinfu = handFromTypes(
            {12, 13, 14, 21, 22, 23, 5, 6, 7, 25, 25},
            {{MeldKind::SequenceQuad, {0, 1, 2, 3}}}, true);
        ScoreResult pinfuScore = score(pinfu, 5);
        check(hasYaku(pinfuScore, "pinfu"));
        check(std::none_of(pinfuScore.fuBreakdown.begin(), pinfuScore.fuBreakdown.end(),
                           [](const FuItem& item) { return item.reason == "quad"; }));

        Hand matchingChans = handFromTypes(
            {12, 13, 14, 24, 25, 26, 31, 31},
            {{MeldKind::SequenceQuad, {0, 1, 2, 3}},
             {MeldKind::SequenceQuad, {0, 1, 2, 3}}}, true);
        check(hasYaku(score(matchingChans, 12), "iipeikou"));
        Hand twoSequencePairs = handFromTypes(
            {12, 13, 14, 12, 13, 14, 31, 31},
            {{MeldKind::SequenceQuad, {0, 1, 2, 3}},
             {MeldKind::SequenceQuad, {0, 1, 2, 3}}}, true);
        check(hasYaku(score(twoSequencePairs, 12), "ryanpeikou", 3));

        Hand sanshoku = handFromTypes(
            {27, 27, 27, 31, 31},
            {{MeldKind::SequenceQuad, {0, 1, 2, 3}},
             {MeldKind::SequenceQuad, {9, 10, 11, 12}},
             {MeldKind::SequenceQuad, {18, 19, 20, 21}}});
        ScoreResult sanshokuScore = score(sanshoku, 27);
        check(hasYaku(sanshokuScore, "sanshoku doujun", 1));
        check(hasYaku(sanshokuScore, "sankantsu", 2));

        Hand noMixedSanshoku = handFromTypes(
            {27, 27, 27, 31, 31},
            {{MeldKind::SequenceQuad, {0, 1, 2, 3}},
             {MeldKind::Sequence, {9, 10, 11}},
             {MeldKind::Sequence, {18, 19, 20}}});
        check(!hasYaku(score(noMixedSanshoku, 27), "sanshoku doujun"));
        Hand noIttsuu = handFromTypes(
            {27, 27, 27, 31, 31},
            {{MeldKind::SequenceQuad, {0, 1, 2, 3}},
             {MeldKind::Sequence, {3, 4, 5}},
             {MeldKind::Sequence, {6, 7, 8}}});
        check(!hasYaku(score(noIttsuu, 27), "ittsuu"));

        std::array<int, 13> ronHand =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 3};
        Game maya(dealt({range(0), ronHand, range(13), range(0)}, 3), {},
                  std::make_shared<MayaReactions>());
        maya.apply({Action::Draw, 0, {}});
        TileId offered = *maya.state().players[0].hand.drawn;
        maya.apply({Action::Discard, 0, offered});
        check(findAction(maya.legalReactions(1), Action::Win).has_value());
        std::optional<Command> highChii = findAction(maya.legalReactions(3), Action::Chii);
        check(highChii.has_value());
        maya.apply({Action::Win, 1, offered});
        maya.apply({Action::Pass, 2, {}});
        maya.apply(*highChii);
        check(maya.state().phase == Phase::Discard && maya.state().currentPlayer == 3);
        check(maya.state().players[1].temporaryFuriten);
        check(maya.state().wins.empty());
        GameState movedChii = maya.state();
        std::vector<TileId> eastTriplet;
        for (int index = 0; index < 3; ++index) {
            std::vector<TileId>& concealed = movedChii.players[1].hand.concealed;
            auto found = std::find_if(concealed.begin(), concealed.end(),
                                      [](TileId tile) { return tileType(tile) == 27; });
            check(found != concealed.end());
            eastTriplet.push_back(*found);
            concealed.erase(found);
        }
        movedChii.players[1].hand.melds.push_back(
            {MeldKind::Triplet, eastTriplet, false, 3, eastTriplet.front()});
        HandRules ordinaryOwnership;
        swapMelds(movedChii, 3, 0, 1, 0, ordinaryOwnership);
        check(movedChii.players[1].hand.melds[0].kind == MeldKind::Sequence);
        check(viewFor(movedChii, 2).seats[1].melds[0].sourceOffset == 3);
        check(movedChii.claims.back().tile == offered);
        check(std::find(movedChii.players[0].furitenTiles.begin(),
                        movedChii.players[0].furitenTiles.end(), offered) !=
              movedChii.players[0].furitenTiles.end());

        Game closed(dealt({range(0), ronHand, range(13), range(0)}, 3), {},
                    std::make_shared<MayaReactions>());
        closed.apply({Action::Draw, 0, {}});
        offered = *closed.state().players[0].hand.drawn;
        closed.apply({Action::Discard, 0, offered});
        std::optional<Command> closedChoice =
            findAction(closed.legalReactions(3), Action::ClosedChii);
        check(closedChoice.has_value());
        closed.apply({Action::Pass, 1, {}});
        closed.apply({Action::Pass, 2, {}});
        closed.apply(*closedChoice);
        check(closed.state().players[3].hand.melds.empty());
        check(closed.state().players[3].hand.concealed.size() == 14);
        check(closed.state().claims.back().tile == offered);
        check(std::any_of(closed.state().players[0].furitenTiles.begin(),
                          closed.state().players[0].furitenTiles.end(),
                          [&](TileId tile) { return tile == offered; }));
        GameView closedView = viewFor(closed.state(), 2);
        check(std::any_of(closedView.seats[3].hand.begin(),
                          closedView.seats[3].hand.end(),
                          [&](const TileView& tile) {
                              return tile.face && tile.face->type == tileType(offered);
                          }));

        std::array<int, 13> poHand = {3, 3, 14, 15, 16, 17, 18,
                                      19, 20, 21, 22, 23, 24};
        std::array<int, 13> other = range(13);
        std::array<int, 13> tripleHand = {27, 27, 27, 13, 14, 15, 16,
                                          17, 18, 19, 20, 21, 22};
        GameState poInitial = dealt({range(0), poHand, tripleHand, other}, 3);
        poInitial.activeCards[1] = kakuraKurumiCard;
        Game po(std::move(poInitial), {},
                std::make_shared<SpecialReactions>(), std::make_shared<SpecialRules>());
        po.apply({Action::Draw, 0, {}});
        offered = *po.state().players[0].hand.drawn;
        po.apply({Action::Discard, 0, offered});
        std::optional<Command> poChoice = findAction(po.legalReactions(1), Action::Po);
        check(poChoice.has_value());
        po.apply(*poChoice);
        passRemaining(po);
        check(po.state().players[1].hand.melds.back().kind == MeldKind::Pair);
        check(po.state().players[1].hand.melds.back().sourcePlayer == 0);
        check(!po.legalShouminpons(1).empty());
        GameState poState = po.state();
        TileId upgrade = *std::find_if(
            po.state().players[1].hand.concealed.begin(),
            po.state().players[1].hand.concealed.end(),
            [](TileId tile) { return tileType(tile) == 3; });
        po.apply({Action::Shouminpon, 1, upgrade});
        check(po.state().players[1].hand.melds.back().kind == MeldKind::Triplet);
        check(po.state().phase == Phase::Discard);

        GameState suppressedUpgradeState = poState;
        suppressedUpgradeState.activeCards[2] = meganDavinCard;
        suppressedUpgradeState.duel = DuelState{2, 1};
        suppressedUpgradeState.duelDecided[2] = true;
        Game suppressedUpgrade(suppressedUpgradeState);
        check(suppressedUpgrade.legalShouminpons(1).empty());
        rejects([&] { suppressedUpgrade.apply({Action::Shouminpon, 1, upgrade}); });

        GameState naturalPoState = dealt({range(0), poHand, tripleHand, other}, 3);
        naturalPoState.activeCards[1] = kakuraKurumiCard;
        Game naturalPo(naturalPoState);
        naturalPo.apply({Action::Draw, 0, {}});
        naturalPo.apply({Action::Discard, 0, naturalPo.state().players[0].hand.drawn});
        check(findAction(naturalPo.legalReactions(1), Action::Po).has_value());
        check(!findAction(naturalPo.legalReactions(2), Action::Po));
        naturalPoState.activeCards[1].reset();
        Game unavailablePo(naturalPoState);
        unavailablePo.apply({Action::Draw, 0, {}});
        unavailablePo.apply({Action::Discard, 0, unavailablePo.state().players[0].hand.drawn});
        check(!findAction(unavailablePo.legalReactions(1), Action::Po));
        naturalPoState.activeCards[1] = kakuraKurumiCard;
        naturalPoState.activeCards[2] = meganDavinCard;
        naturalPoState.duel = DuelState{2, 1};
        naturalPoState.duelDecided[2] = true;
        Game suppressedPo(naturalPoState);
        suppressedPo.apply({Action::Draw, 0, {}});
        suppressedPo.apply({Action::Discard, 0, suppressedPo.state().players[0].hand.drawn});
        check(!findAction(suppressedPo.legalReactions(1), Action::Po));
        GameState distantPoState = dealt({range(0), other, poHand, other}, 3);
        distantPoState.activeCards[2] = kakuraKurumiCard;
        Game distantPo(distantPoState);
        distantPo.apply({Action::Draw, 0, {}});
        distantPo.apply({Action::Discard, 0, distantPo.state().players[0].hand.drawn});
        check(!findAction(distantPo.legalReactions(2), Action::Po));

        std::array<int, 13> chanHand = {0, 1, 2, 14, 15, 16, 17,
                                        18, 19, 20, 21, 22, 23};
        Game chan(dealt({range(0), chanHand, other, other}, 3), {},
                  std::make_shared<SpecialReactions>(), std::make_shared<SpecialRules>());
        chan.apply({Action::Draw, 0, {}});
        chan.apply({Action::Discard, 0, chan.state().players[0].hand.drawn});
        std::optional<Command> chanChoice = findAction(chan.legalReactions(1), Action::Chan);
        check(chanChoice.has_value());
        chan.apply(*chanChoice);
        passRemaining(chan);
        check(chan.state().players[1].hand.melds.back().kind == MeldKind::SequenceQuad);
        check(chan.state().players[1].hand.drawn.has_value());
        check(chan.state().kansByPlayer[1] == 1);
        check(chan.state().pendingIndicators == 1);
        check(chan.state().wall.zoneSize(WallZone::Filler) == 1);

        GameState naturalChanState = dealt({range(0), chanHand, other, other}, 3);
        naturalChanState.activeCards[1] = shiratsukiShinoCard;
        Game naturalChan(naturalChanState);
        naturalChan.apply({Action::Draw, 0, {}});
        naturalChan.apply({Action::Discard, 0, naturalChan.state().players[0].hand.drawn});
        std::optional<Command> daiminchan = findAction(naturalChan.legalReactions(1), Action::Chan);
        check(daiminchan.has_value());
        check(ReactionPolicy().priority(naturalChan.state(), *daiminchan) ==
              ReactionPolicy().priority(naturalChan.state(),
                                        {Action::Chii, 1, daiminchan->tile}));
        check(!findAction(naturalChan.legalReactions(2), Action::Chan));
        naturalChanState.activeCards[1].reset();
        Game unavailableChan(naturalChanState);
        unavailableChan.apply({Action::Draw, 0, {}});
        unavailableChan.apply({Action::Discard, 0, unavailableChan.state().players[0].hand.drawn});
        check(!findAction(unavailableChan.legalReactions(1), Action::Chan));
        naturalChanState.activeCards[1] = shiratsukiShinoCard;
        naturalChanState.activeCards[2] = meganDavinCard;
        naturalChanState.duel = DuelState{2, 1};
        naturalChanState.duelDecided[2] = true;
        Game suppressedChan(naturalChanState);
        suppressedChan.apply({Action::Draw, 0, {}});
        suppressedChan.apply({Action::Discard, 0, suppressedChan.state().players[0].hand.drawn});
        check(!findAction(suppressedChan.legalReactions(1), Action::Chan));
        GameState distantChanState = dealt({range(0), other, chanHand, other}, 3);
        distantChanState.activeCards[2] = shiratsukiShinoCard;
        Game distantChan(distantChanState);
        distantChan.apply({Action::Draw, 0, {}});
        distantChan.apply({Action::Discard, 0, distantChan.state().players[0].hand.drawn});
        check(!findAction(distantChan.legalReactions(2), Action::Chan));

        std::array<int, 13> shouminRonWait = {1, 2, 9, 10, 11, 18, 19,
                                              20, 31, 31, 31, 27, 27};
        GameState shouminState =
            dealt({range(0), shouminRonWait, range(13), range(13)}, 4);
        shouminState.activeCards[0] = shiratsukiShinoCard;
        std::vector<TileId> originalChii;
        for (int type : {0, 1, 2}) {
            std::vector<TileId>& concealed = shouminState.players[0].hand.concealed;
            auto found = std::find_if(concealed.begin(), concealed.end(),
                                      [&](TileId tile) { return tileType(tile) == type; });
            check(found != concealed.end());
            originalChii.push_back(*found);
            concealed.erase(found);
        }
        shouminState.players[0].hand.melds.push_back(
            {MeldKind::Sequence, originalChii, false, 3, originalChii.front()});
        GameState unavailableShouminState = shouminState;
        unavailableShouminState.activeCards[0].reset();
        Game unavailableShoumin(unavailableShouminState);
        unavailableShoumin.apply({Action::Draw, 0, {}});
        check(!findAction(unavailableShoumin.legalKans(0), Action::Shouminchan));
        Game shoumin(shouminState);
        shoumin.apply({Action::Draw, 0, {}});
        std::optional<Command> shouminChoice =
            findAction(shoumin.legalKans(0), Action::Shouminchan);
        check(shouminChoice.has_value());
        check(shouminChoice->consumed == originalChii);
        shoumin.apply(*shouminChoice);
        check(shoumin.state().reaction->kind == ReactionKind::Shouminkan);
        std::optional<Command> shouminRon = findAction(shoumin.legalReactions(1), Action::Win);
        check(shouminRon.has_value());
        Game shouminRobbed = shoumin;
        shouminRobbed.apply(*shouminRon);
        passRemaining(shouminRobbed);
        check(shouminRobbed.state().endReason == EndReason::Win);
        check(shouminRobbed.state().kansByPlayer[0] == 0);
        check(shouminRobbed.state().players[0].hand.melds.front().kind == MeldKind::Sequence);
        shoumin.apply({Action::Pass, 1, {}});
        passRemaining(shoumin);
        check(shoumin.state().players[0].hand.melds.front().kind ==
              MeldKind::SequenceQuad);
        check(shoumin.state().players[0].hand.melds.front().sourcePlayer == 3);
        check(shoumin.state().players[0].hand.melds.front().calledTile ==
              originalChii.front());
        check(shoumin.state().kansByPlayer[0] == 1);
        check(shoumin.state().pendingIndicators == 1);
        check(shoumin.state().players[0].hand.drawn.has_value());
        Game::validateIntegrity(shoumin.state());

        GameState anchanInitial = dealt({range(0), chanHand, other, other}, 3);
        anchanInitial.activeCards[0] = shiratsukiShinoCard;
        Game anchan(std::move(anchanInitial), {},
                    std::make_shared<ReactionPolicy>(), std::make_shared<SpecialRules>());
        anchan.apply({Action::Draw, 0, {}});
        std::optional<Command> anchanChoice = findAction(anchan.legalKans(0), Action::Anchan);
        check(anchanChoice.has_value());
        anchan.apply(*anchanChoice);
        check(anchan.state().phase == Phase::Reaction);
        check(anchan.state().reaction->kind == ReactionKind::Anchan);
        check(anchan.state().activeIndicators == 1);
        GameView declaredView = viewFor(anchan.state(), 1);
        check(declaredView.reaction->offeredTiles.size() == 4);
        check(!declaredView.reaction->tile->red.has_value());
        for (int index = 0; index < 4; ++index) {
            check(declaredView.reaction->offeredTiles[index].type == index);
            check(!declaredView.reaction->offeredTiles[index].red.has_value());
            check(viewFor(anchan.state(), 2).reaction->offeredTiles[index].type == index);
        }
        passRemaining(anchan);
        check(anchan.state().phase == Phase::Discard);
        check(!anchan.state().reaction);
        check(anchan.state().activeIndicators == 2);
        check(viewFor(anchan.state(), 1).seats[0].melds.back().tiles.size() == 4);

        const std::array<int, 13> kokushiWait =
            {0, 8, 9, 18, 26, 27, 28, 29, 30, 31, 32, 33, 33};
        const std::array<int, 13> ordinaryWait =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 17};
        GameState robbedInitial = dealt({chanHand, ordinaryWait, kokushiWait, range(0)}, 4);
        robbedInitial.activeCards[0] = shiratsukiShinoCard;
        Game robbed(std::move(robbedInitial), {},
                    std::make_shared<ReactionPolicy>(), std::make_shared<SpecialRules>());
        robbed.apply({Action::Draw, 0, {}});
        std::optional<Command> robbedChoice = findAction(robbed.legalKans(0), Action::Anchan);
        check(robbedChoice.has_value());
        robbed.apply(*robbedChoice);
        Hand ordinaryCompletion = robbed.state().players[1].hand;
        ordinaryCompletion.concealed.push_back(robbed.state().reaction->kanCommand->consumed.back());
        check(!winningDecompositions(ordinaryCompletion.counts(),
                                     ordinaryCompletion.melds, 17).empty());
        check(!findAction(robbed.legalReactions(1), Action::Win));
        check(!findAction(robbed.legalReactions(3), Action::Win));
        std::optional<Command> kokushiRon = findAction(robbed.legalReactions(2), Action::Win);
        check(kokushiRon.has_value());
        check(kokushiRon->tile != robbed.state().reaction->tile);
        check(tileType(*kokushiRon->tile) == 17);
        rejects([&] {
            robbed.apply({Action::Win, 2, robbed.state().reaction->tile});
        });
        robbed.apply({Action::Pass, 1, {}});
        check(!robbed.state().players[1].temporaryFuriten);
        robbed.apply(*kokushiRon);
        robbed.apply({Action::Pass, 3, {}});
        check(robbed.state().endReason == EndReason::Win);
        check(robbed.state().wins.size() == 1);
        check(robbed.state().wins.front().score.yakuman >= 1);
        check(robbed.state().kansByPlayer[0] == 0);
        check(robbed.state().activeIndicators == 1);
        check(robbed.state().players[0].hand.melds.empty());
        Game::validateIntegrity(robbed.state());

        GameState declinedInitial = dealt({chanHand, ordinaryWait, kokushiWait, range(0)}, 4);
        declinedInitial.activeCards[0] = shiratsukiShinoCard;
        Game declined(std::move(declinedInitial), {},
                      std::make_shared<ReactionPolicy>(), std::make_shared<SpecialRules>());
        declined.apply({Action::Draw, 0, {}});
        declined.apply(*findAction(declined.legalKans(0), Action::Anchan));
        declined.apply({Action::Pass, 2, {}});
        check(declined.state().players[2].temporaryFuriten);
        passRemaining(declined);
        check(declined.state().activeIndicators == 2);

        GameState furitenState = dealt({chanHand, ordinaryWait, kokushiWait, range(0)}, 4);
        furitenState.activeCards[0] = shiratsukiShinoCard;
        furitenState.players[2].temporaryFuriten = true;
        Game furiten(furitenState, {}, std::make_shared<ReactionPolicy>(),
                     std::make_shared<SpecialRules>());
        furiten.apply({Action::Draw, 0, {}});
        furiten.apply(*findAction(furiten.legalKans(0), Action::Anchan));
        check(!findAction(furiten.legalReactions(2), Action::Win));

        GameState exchanged = poState;
        std::vector<TileId>& p2 = exchanged.players[2].hand.concealed;
        std::vector<TileId> triplet;
        for (int index = 0; index < 3; ++index) {
            auto tile = std::find_if(p2.begin(), p2.end(),
                                      [](TileId id) { return tileType(id) == 27; });
            check(tile != p2.end());
            triplet.push_back(*tile);
            p2.erase(tile);
        }
        check(triplet.size() == 3);
        exchanged.players[2].hand.melds.push_back(
            {MeldKind::Triplet, triplet, false, 1, triplet.front()});
        Game::validateIntegrity(exchanged);
        SpecialRules ownership;
        swapMelds(exchanged, 1, 0, 2, 0, ownership);
        check(exchanged.meldLegal[1] && !exchanged.meldLegal[2]);
        check(exchanged.players[2].hand.melds[0].calledTile == offered);
        check(exchanged.claims.back().tile == offered);
        GameView swappedView = viewFor(exchanged, 0);
        check(swappedView.seats[1].melds[0].sourceOffset == 0);
        check(swappedView.seats[2].melds[0].sourceOffset == 2);
        check(swappedView.seats[2].deadHand);
        GameState repaired = exchanged;
        swapMelds(repaired, 1, 0, 2, 0, ownership);
        check(repaired.meldLegal[1] && repaired.meldLegal[2]);
        check(!repaired.chomboCharged[2]);
        while (exchanged.wall.live().size() > 1) {
            exchanged.players[3].pond.push_back({exchanged.wall.draw(), false, true});
        }
        exchanged.phase = Phase::Draw;
        exchanged.currentPlayer = 0;
        Game chombo(std::move(exchanged), {}, std::make_shared<ReactionPolicy>(),
                    std::make_shared<SpecialRules>());
        chombo.apply({Action::Draw, 0, {}});
        chombo.apply({Action::Discard, 0, chombo.state().players[0].hand.drawn});
        passRemaining(chombo);
        while (chombo.state().phase == Phase::DrawReveal) {
            for (int player = 0; player < 4; ++player) {
                if (chombo.state().phase == Phase::DrawReveal &&
                    !chombo.state().drawReveal->responded[player]) {
                    chombo.apply({Action::Pass, player, {}});
                }
            }
        }
        check(chombo.state().phase == Phase::Ended);
        check(chombo.state().drawOutcome->chombo[2]);
        check(!chombo.state().drawOutcome->chombo[1]);
        check(!chombo.state().drawOutcome->tenpai[2]);
        check(chombo.state().cardBetPot == 8000);
        check(chombo.state().chomboCharged[2]);
        Game::validateIntegrity(chombo.state());
        while (repaired.wall.live().size() > 1) {
            repaired.players[3].pond.push_back({repaired.wall.draw(), false, true});
        }
        repaired.phase = Phase::Draw;
        repaired.currentPlayer = 0;
        Game noChombo(std::move(repaired), {}, std::make_shared<ReactionPolicy>(),
                      std::make_shared<SpecialRules>());
        noChombo.apply({Action::Draw, 0, {}});
        noChombo.apply({Action::Discard, 0, noChombo.state().players[0].hand.drawn});
        passRemaining(noChombo);
        while (noChombo.state().phase == Phase::DrawReveal) {
            for (int player = 0; player < 4; ++player) {
                if (noChombo.state().phase == Phase::DrawReveal &&
                    !noChombo.state().drawReveal->responded[player]) {
                    noChombo.apply({Action::Pass, player, {}});
                }
            }
        }
        check(noChombo.state().phase == Phase::Ended);
        check(!noChombo.state().drawOutcome->chombo[2]);
        check(noChombo.state().cardBetPot == 0);

        std::array<int, 13> winds = {27, 29, 30, 0, 1, 2, 3,
                                     4, 5, 6, 7, 8, 9};
        std::array<int, 13> dragons = {31, 31, 31, 10, 11, 12, 13,
                                       14, 15, 16, 17, 18, 19};
        GameState interpreted = dealt({winds, dragons, range(0), range(13)}, 26);
        std::vector<TileId> windTiles;
        for (int type : {27, 29, 30}) {
            std::vector<TileId>& concealed = interpreted.players[0].hand.concealed;
            auto found = std::find_if(concealed.begin(), concealed.end(),
                                      [&](TileId tile) { return tileType(tile) == type; });
            check(found != concealed.end());
            windTiles.push_back(*found);
            concealed.erase(found);
        }
        interpreted.players[0].hand.melds.push_back(
            {MeldKind::Triplet, windTiles, false, 1, windTiles.front()});
        std::vector<TileId> dragonTiles;
        for (int index = 0; index < 3; ++index) {
            std::vector<TileId>& concealed = interpreted.players[1].hand.concealed;
            auto found = std::find_if(concealed.begin(), concealed.end(),
                                      [](TileId tile) { return tileType(tile) == 31; });
            check(found != concealed.end());
            dragonTiles.push_back(*found);
            concealed.erase(found);
        }
        interpreted.players[1].hand.melds.push_back(
            {MeldKind::Triplet, dragonTiles, false, 0, dragonTiles.front()});
        WindRules windRules;
        Game windGame(interpreted, {}, std::make_shared<ReactionPolicy>(),
                      std::make_shared<WindRules>());
        check(windGame.state().meldLegal[0] && windGame.state().meldLegal[1]);
        swapMelds(interpreted, 0, 0, 1, 0, windRules);
        check(interpreted.meldLegal[0] && !interpreted.meldLegal[1]);
        swapMelds(interpreted, 0, 0, 1, 0, windRules);
        check(interpreted.meldLegal[0] && interpreted.meldLegal[1]);

        std::cout << "Modified meld tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
