#include "Match.h"
#include "TileSwap.h"
#include <algorithm>
#include <array>
#include <iostream>
#include <numeric>
#include <stdexcept>

using namespace riichi;

namespace {
    void check(bool ok, int line) {
        if (!ok) {
            throw std::runtime_error("Visibility card test failed at line " +
                                     std::to_string(line));
        }
    }
#define check(value) check((value), __LINE__)

    GameState readyHand() {
        const std::array<int, 13> winner =
            {0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 27, 27, 31};
        std::array<int, 13> first{};
        std::array<int, 13> second{};
        std::iota(first.begin(), first.end(), 0);
        std::iota(second.begin(), second.end(), 13);
        std::array<std::array<int, 13>, 4> hands = {winner, first, second, first};
        std::array<int, 34> copies{};
        std::vector<TileId> order;
        for (int index = 0; index < 13; ++index) {
            for (int player = 0; player < 4; ++player) {
                int type = hands[player][index];
                check(copies[type] < 4);
                order.push_back(static_cast<TileId>(4 * type + copies[type]++));
            }
        }
        order.push_back(static_cast<TileId>(4 * 31 + copies[31]++));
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

    void testKasumiAndMairuViews() {
        GameState state = readyHand();
        state.activeCards[0] = iwatoKasumiCard;
        state.activeCards[1] = shirouzuMairuCard;
        state.mairuFaceDown[1] = true;
        state.mairuHiddenTiles[1] = state.players[1].hand.concealed;
        Game game(state);
        game.apply({Action::Draw, 0, {}});
        check(game.state().choice && game.state().choice->player == 0);
        game.apply({Action::Choose, 0, {}, {}, "kasumi:manzu"});
        check(game.state().kasumiSuit[0] == 0);
        GameView other = viewFor(game.state(), 2);
        GameView mairu = viewFor(game.state(), 1);
        int publicMan = 0;
        for (size_t index = 0; index < game.state().players[1].hand.concealed.size(); ++index) {
            TileId tile = game.state().players[1].hand.concealed[index];
            if (tileType(tile) < 9) {
                check(other.seats[1].hand[index].face.has_value());
                check(!mairu.seats[1].hand[index].face.has_value());
                ++publicMan;
            }
        }
        check(publicMan >= 5);
        TileId drawn = *game.state().players[0].hand.drawn;
        game.apply({Action::Win, 0, drawn});
        check(game.state().wins[0].score.abilityHan >= 1);
    }

    void testKokajiAndMairuPeek() {
        GameState state = readyHand();
        state.activeCards[0] = kokajiSukoyaCard;
        state.activeCards[1] = shirouzuMairuCard;
        const std::vector<TileId>& live = state.wall.live();
        std::vector<TileId>::const_iterator extra =
            std::find_if(live.begin(), live.end(), [](TileId tile) {
                return tileType(tile) == 0;
            });
        check(extra != live.end());
        swapTiles(state, {TileZone::ConcealedHand, 1, 1},
                  {TileZone::LiveWall, static_cast<size_t>(extra - live.begin())});
        Game game(state);
        GameView publicView = viewFor(game.state(), 2);
        int knownCopies = 0;
        for (size_t index = 0; index < game.state().players[1].hand.concealed.size(); ++index) {
            if (tileType(game.state().players[1].hand.concealed[index]) == 0 &&
                publicView.seats[1].hand[index].face) {
                ++knownCopies;
            }
        }
        check(knownCopies == 1);

        GameState repeatState = readyHand();
        repeatState.activeCards[0] = kokajiSukoyaCard;
        const std::vector<TileId>& repeatLive = repeatState.wall.live();
        std::vector<TileId>::const_iterator earlier =
            std::find_if(repeatLive.begin(), repeatLive.end(), [](TileId tile) {
                return tileType(tile) == 0;
            });
        check(earlier != repeatLive.end());
        TileId earlierTile = repeatState.wall.takeLive(
            static_cast<size_t>(earlier - repeatLive.begin()));
        repeatState.players[0].pond.push_back({earlierTile, false, true});
        repeatState.players[0].discardHistory.push_back({earlierTile, false, true});
        repeatState.players[0].discardedTypes.push_back(0);
        Game repeat(repeatState);
        repeat.apply({Action::Draw, 0, {}});
        TileId repeatTile = *std::find_if(
            repeat.state().players[0].hand.concealed.begin(),
            repeat.state().players[0].hand.concealed.end(),
            [](TileId tile) { return tileType(tile) == 0; });
        std::vector<TileId> faceDown = repeat.legalFaceDownDiscards(0);
        check(std::find(faceDown.begin(), faceDown.end(), repeatTile) != faceDown.end());
        repeat.apply({Action::DiscardFaceDown, 0, repeatTile});
        check(!repeat.state().players[0].pond.back().faceUp);

        state = readyHand();
        state.activeCards[0] = shirouzuMairuCard;
        Game mairu(state);
        mairu.apply({Action::Draw, 0, {}});
        mairu.apply({Action::Choose, 0, {}, {}, "mairu:face-down-hand"});
        GameView self = viewFor(mairu.state(), 0);
        check(!self.seats[0].hand[0].face);
        check(self.seats[0].hand.back().face.has_value());
        mairu.apply({Action::Discard, 0, *mairu.state().players[0].hand.drawn});
        for (int player = 1; player < 4; ++player) {
            mairu.apply({Action::Pass, player, {}});
        }
        check(mairu.state().choice &&
              mairu.state().choice->options.front() == "mairu:extra-turn");
        mairu.apply({Action::Choose, 0, {}, {}, "mairu:extra-turn"});
        check(mairu.state().turnIsExtra);
        mairu.apply({Action::Draw, 0, {}});
        check(mairu.state().choice &&
              mairu.state().choice->options.front().starts_with("mairu:peek:"));
        mairu.apply({Action::Choose, 0, {}, {}, "mairu:peek:0"});
        TileId peeked = *mairu.state().mairuPeekedTile[0];
        check(viewFor(mairu.state(), 0).seats[0].hand[0].face.has_value());
        bool rejected = false;
        try {
            mairu.apply({Action::Discard, 0, *mairu.state().players[0].hand.drawn});
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        check(rejected);
        mairu.apply({Action::Discard, 0, peeked});
        check(!mairu.state().mairuPeekedTile[0]);
    }

    void testHimekoOffer() {
        GameState state = readyHand();
        Game initial(state);
        MatchRules rules;
        rules.mode = GameMode::Saki;
        std::optional<Match> found;
        for (int seed = 0; seed < 300 && !found; ++seed) {
            Match candidate(initial, seed, rules);
            const std::vector<CardId>& cards = candidate.viewFor(0).yourCards;
            if (std::find(cards.begin(), cards.end(), shirouzuMairuCard) != cards.end()) {
                found = std::move(candidate);
            }
        }
        check(found.has_value());
        Match& match = *found;
        match.chooseCard(0, shirouzuMairuCard);
        for (int player = 1; player < 4; ++player) {
            match.chooseCard(player, match.viewFor(player).yourCards.front());
        }
        match.apply({Action::Draw, 0, {}});
        if (match.game().state().phase == Phase::Choice) {
            match.apply({Action::Pass, 0, {}});
        }
        match.apply({Action::Win, 0, *match.game().state().players[0].hand.drawn});
        int doubledHan = 2 * match.lastCompletedHand()->wins[0].score.han;
        for (int player = 1; player < 4; ++player) {
            match.decideMulligan(player, false);
        }
        check(match.cardPhase() == CardPhase::Select);
        std::vector<CardId> choices = match.viewFor(0).yourCards;
        check(std::find(choices.begin(), choices.end(), tsurutaHimekoCard) != choices.end());
        match.chooseCard(0, tsurutaHimekoCard);
        for (int player = 1; player < 4; ++player) {
            match.chooseCard(player, match.viewFor(player).yourCards.front());
        }
        check(match.game().state().himekoMinimumHan[0] == doubledHan);
        check(match.cardDeckSize() + match.cardDiscardSize() + 24 ==
              cardNames.size() - (murohashiHirokoEnabled ? 0 : 1)
              - (fujishiroNanamiEnabled ? 0 : 1));

        GameState himekoState = readyHand();
        himekoState.openingInterrupted = true;
        himekoState.activeCards[0] = tsurutaHimekoCard;
        himekoState.himekoMinimumHan[0] = 20;
        Game himeko(himekoState);
        himeko.apply({Action::Draw, 0, {}});
        himeko.apply({Action::Win, 0, *himeko.state().players[0].hand.drawn});
        check(himeko.state().wins[0].score.han >= 20);
        check(himeko.state().wins[0].score.limit == Limit::CountedYakuman);
        check(himeko.state().wins[0].score.basePoints == 8000);

        GameState blockedState = readyHand();
        blockedState.activeCards[0] = shirouzuMairuCard;
        blockedState.mairuExtraTurns[0] = 20;
        Game blocked(blockedState);
        blocked.apply({Action::Draw, 0, {}});
        if (blocked.state().phase == Phase::Choice) {
            blocked.apply({Action::Pass, 0, {}});
        }
        check(!blocked.canTsumo(0));
    }
}

int main() {
    try {
        testKasumiAndMairuViews();
        testKokajiAndMairuPeek();
        testHimekoOffer();
        std::cout << "Visibility card tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
