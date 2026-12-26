#include "Game.h"
#include "TileSwap.h"
#include "View.h"
#include <algorithm>
#include <functional>
#include <limits>
#include <numeric>
#include <set>
#include <tuple>
#include <typeinfo>
namespace riichi {
    namespace {
        bool cardAvailable(const GameState& state, int player, CardId card) {
            return state.mode == GameMode::Saki && player >= 0 && player < 4 &&
                   (murohashiHirokoEnabled || card != murohashiHirokoCard) &&
                   effectiveCard(state, player) == card &&
                   !cardSuppressed(state, player);
        }
        bool hasFlower(const Hand& hand) {
            return std::find(hand.concealed.begin(), hand.concealed.end(),
                             flowerTileId) != hand.concealed.end();
        }
        void assignFlower(Hand& hand, int identity) {
            std::vector<TileId>::iterator tile =
                std::find(hand.concealed.begin(), hand.concealed.end(), flowerTileId);
            if (tile == hand.concealed.end() || identity < 0 || identity >= 34) {
                throw std::invalid_argument("Flower assignment unavailable");
            }
            *tile = static_cast<TileId>(assignedFlowerStart + identity);
            if (hand.drawn == flowerTileId) {
                hand.drawn = *tile;
            }
        }
        int activeCount(const GameState& state) {
            return 4 - static_cast<int>(std::count(state.retired.begin(),
                                                   state.retired.end(), true));
        }
        int nextActive(const GameState& state, int after) {
            for (int distance = 1; distance <= 4; ++distance) {
                int player = (after + distance) % 4;
                if (!state.retired[player]) {
                    return player;
                }
            }
            throw std::logic_error("No active player remains");
        }
        void retireReactionSeats(GameState& state) {
            if (!state.reaction) {
                return;
            }
            for (int player = 0; player < 4; ++player) {
                if (state.retired[player] &&
                    player != state.reaction->discarder) {
                    state.reaction->responses[player] =
                        Command{Action::Pass, player, {}};
                }
            }
        }
        std::optional<int> activeWallOwner(const GameState& state) {
            std::optional<std::uint8_t> side = state.wall.activeSide();
            return side ? std::optional<int>((state.dealer + *side) % 4) : std::nullopt;
        }
        void applyKanbaraPayments(const GameState& state,
                                  std::vector<Payment>& payments, size_t count,
                                  std::optional<int> winner) {
            std::optional<int> owner = activeWallOwner(state);
            if (!owner) {
                return;
            }
            bool kanbaraInPlay = false;
            for (int player = 0; player < 4; ++player) {
                kanbaraInPlay |= player != *owner &&
                    cardAvailable(state, player, kanbaraSatomiCard);
            }
            if (!kanbaraInPlay) {
                return;
            }
            for (size_t index = 0; index < count; ++index) {
                Payment& payment = payments[index];
                if (payment.from == *owner && !state.players[*owner].riichi) {
                    if (payment.points > std::numeric_limits<int>::max() / 2) {
                        throw std::overflow_error("Kanbara doubled payment overflow");
                    }
                    payment.points *= 2;
                } else if (winner == *owner && payment.to == *owner) {
                    payment.points = static_cast<int>(
                        ((static_cast<long long>(payment.points) + 199) / 200) * 100);
                }
            }
        }
        std::vector<std::pair<TileId, TileId>> kanbaraIndicatorPairs(
            const GameState& state, int winner) {
            std::vector<std::pair<TileId, TileId>> result;
            if (!cardAvailable(state, winner, kanbaraSatomiCard) ||
                activeWallOwner(state) != winner) {
                return result;
            }
            for (int extra = 0; extra < 2; ++extra) {
                int index = state.activeIndicators + extra;
                if (index < 5) {
                    if (static_cast<size_t>(index) >=
                            state.wall.zoneSize(WallZone::Indicator) ||
                        static_cast<size_t>(index) >=
                            state.wall.zoneSize(WallZone::UraIndicator)) {
                        break;
                    }
                    result.push_back({state.wall.indicator(index),
                                      state.wall.uraIndicator(index)});
                } else {
                    size_t fromEnd = 2 * static_cast<size_t>(index - 5) + 2;
                    const std::vector<TileId>& live = state.wall.live();
                    if (fromEnd > live.size()) {
                        break;
                    }
                    result.push_back({live[live.size() - fromEnd],
                                      live[live.size() - fromEnd + 1]});
                }
            }
            return result;
        }
        int cardTileType(const GameState& state, int player, TileId tile) {
            int type = tileType(tile);
            return cardAvailable(state, player, miyanagaSakiCard) &&
                           type >= 27 && type <= 30 ? 29 : type;
        }
        Counts cardCounts(const GameState& state, int player, const Hand& hand) {
            Counts counts{};
            for (TileId tile : hand.concealed) {
                ++counts[cardTileType(state, player, tile)];
            }
            return counts;
        }
        bool mokoComplete(const GameState& state, int player, TileId tile,
                          bool tsumo) {
            if (!cardAvailable(state, player, tsuikiMokoCard) ||
                !state.players[player].hand.melds.empty()) {
                return false;
            }
            Counts counts = state.players[player].hand.counts();
            if (!tsumo) {
                ++counts[tileType(tile)];
            }
            return isShiisuupuutaa(counts);
        }
        bool yaeCanClaim(const GameState& state, int player, TileId tile) {
            if (!cardAvailable(state, player, yaeKobashiriCard) ||
                !state.yaeIishantenDeclared[player] ||
                state.yaeMustRiichi[player] || state.players[player].riichi ||
                state.players[player].score < 1000 ||
                state.wall.live().size() < 4 ||
                std::any_of(state.players[player].hand.melds.begin(),
                            state.players[player].hand.melds.end(),
                            [](const Meld& meld) { return !meld.concealed; })) {
                return false;
            }
            Hand drawn = state.players[player].hand;
            drawn.concealed.push_back(tile);
            drawn.drawn = tile;
            HandRules rules;
            for (TileId discard : drawn.concealed) {
                Hand after = drawn;
                after.concealed.erase(std::find(after.concealed.begin(),
                                                after.concealed.end(), discard));
                after.drawn.reset();
                try {
                    if (!rules.waits(after).empty()) {
                        return true;
                    }
                } catch (const std::invalid_argument&) {
                }
            }
            return false;
        }
        bool haoOwnsDeclaredSuit(const GameState& state, int player) {
            if (!state.haoSuit[player]) {
                return false;
            }
            auto matches = [&](TileId tile) {
                int type = tileType(tile);
                return type < 27 && type / 9 == *state.haoSuit[player];
            };
            const Hand& hand = state.players[player].hand;
            if (std::any_of(hand.concealed.begin(), hand.concealed.end(), matches)) {
                return true;
            }
            return std::any_of(hand.melds.begin(), hand.melds.end(),
                               [&](const Meld& meld) {
                                   return std::any_of(meld.tiles.begin(),
                                                      meld.tiles.end(), matches);
                               });
        }
        void payHaoKan(GameState& state, int player, Action action, int source) {
            if (!cardAvailable(state, player, haoHuiyuCard)) {
                return;
            }
            int amount = action == Action::Ankan ? 2000 :
                         action == Action::Shouminkan ? 1000 :
                         action == Action::Daiminkan ? 2000 : 0;
            if (amount == 0) {
                return;
            }
            for (int payer = 0; payer < 4; ++payer) {
                if (payer == player || (action == Action::Daiminkan && payer != source)) {
                    continue;
                }
                if (state.players[payer].score <
                        std::numeric_limits<int>::min() + amount ||
                    state.players[player].score >
                        std::numeric_limits<int>::max() - amount) {
                    throw std::overflow_error("Hao kan payment overflow");
                }
                state.players[payer].score -= amount;
                state.players[player].score += amount;
                state.haoKanPayments.push_back({payer, player, amount});
            }
        }
        std::optional<TileId> historicalScoringTile(const GameState& state,
                                                    int winner, TileId original) {
            const Hand& hand = state.players[winner].hand;
            auto owned = [&](TileId id) {
                if (std::find(hand.concealed.begin(), hand.concealed.end(), id) !=
                    hand.concealed.end()) {
                    return true;
                }
                return std::any_of(hand.melds.begin(), hand.melds.end(),
                                   [&](const Meld& meld) {
                    return std::find(meld.tiles.begin(), meld.tiles.end(), id) !=
                           meld.tiles.end();
                });
            };
            if (!owned(original)) {
                return original;
            }
            for (int copy = 0; copy < 4; ++copy) {
                TileId candidate = tileType(original) * 4 + copy;
                if (!owned(candidate)) {
                    return candidate;
                }
            }
            return std::nullopt;
        }
        std::array<size_t, 6> parseTokiOrder(const std::string& choice) {
            if (choice.size() != 6) {
                throw std::invalid_argument("Toki order needs six positions");
            }
            std::array<size_t, 6> order{};
            std::array<bool, 6> used{};
            for (size_t index = 0; index < 6; ++index) {
                char digit = choice[index];
                if (digit < '0' || digit > '5' || used[digit - '0']) {
                    throw std::invalid_argument("Invalid Toki wall order");
                }
                order[index] = static_cast<size_t>(digit - '0');
                used[order[index]] = true;
            }
            return order;
        }
        SequenceRule sequenceRuleFor(const GameState& state, int player,
                                     const Hand& hand) {
            bool hasSpecialMeld = std::any_of(hand.melds.begin(), hand.melds.end(),
                                             [](const Meld& meld) {
                if (meld.kind != MeldKind::Sequence || meld.tiles.size() != 3) {
                    return false;
                }
                std::array<int, 3> types = {tileType(meld.tiles[0]),
                                            tileType(meld.tiles[1]),
                                            tileType(meld.tiles[2])};
                std::sort(types.begin(), types.end());
                return !isSequence(types);
            });
            bool enabled = !cardSuppressed(state, player) || hasSpecialMeld;
            if (state.mode != GameMode::Saki || !enabled) {
                return SequenceRule::Ordinary;
            }
            std::optional<CardId> card = effectiveCard(state, player);
            if (card == senooKaoriCard) {
                return SequenceRule::Honor;
            }
            if (card == maseYuukoCard) {
                return SequenceRule::Wrapping;
            }
            if (card == eguchiSeraCard) {
                return SequenceRule::Arithmetic;
            }
            return SequenceRule::Ordinary;
        }
        void addTeruHonbaForEvent(GameState& state, const OffTurnEvent& event) {
            if (event.kind != OffTurnEventKind::RiichiDeclared &&
                event.kind != OffTurnEventKind::CallResolved &&
                event.kind != OffTurnEventKind::ExtraTurnStarted) {
                return;
            }
            for (int player = 0; player < 4; ++player) {
                if (cardAvailable(state, player, miyanagaTeruCard)) {
                    ++state.honbaCount;
                    break;
                }
            }
        }
        bool policyAvailable(const GameState& state, int player,
                             const ActionPolicy& policy) {
            return !policy.sourceCard() ||
                   (state.mode == GameMode::Saki &&
                   (murohashiHirokoEnabled ||
                    policy.sourceCard() != murohashiHirokoCard) &&
                   effectiveCard(state, player) == policy.sourceCard() &&
                    !cardSuppressed(state, player));
        }
        bool momokoFaceDownRequired(const GameState& state, int player) {
            if (!cardAvailable(state, player, toyoukoMomokoCard) ||
                state.players[player].pond.size() < 12 ||
                state.players[player].pond.size() >= 18) {
                return false;
            }
            for (int owner = 0; owner < 4; ++owner) {
                if (owner != player && cardAvailable(state, owner, haramuraNodokaCard)) {
                    return false;
                }
            }
            return true;
        }
        bool faceDownAllowed(const GameState& state, int player, TileId tile,
                             const std::vector<std::shared_ptr<const ActionPolicy>>& policies) {
            for (int owner = 0; owner < 4; ++owner) {
                if (owner != player && cardAvailable(state, owner, haramuraNodokaCard)) {
                    return false;
                }
            }
            bool permitted = cardAvailable(state, player, sawamuraTomokiCard);
            permitted |= momokoFaceDownRequired(state, player);
            permitted |= cardAvailable(state, player, takimiHaruCard) &&
                         state.currentPlayer == player &&
                         state.phase == Phase::Discard &&
                         state.callThisTurn == Action::Chii;
            permitted |= state.junFaceDownChoice && state.currentPlayer == player &&
                         state.phase == Phase::Discard;
            permitted |= state.shiromiFaceDownExtra[player] && state.turnIsExtra &&
                         cardAvailable(state, player, kosegawaShiromiCard) &&
                         state.currentPlayer == player && state.phase == Phase::Discard;
            if (cardAvailable(state, player, haramuraNodokaCard)) {
                const std::vector<Discard>& history = state.players[player].discardHistory;
                permitted |= std::none_of(history.begin(), history.end(),
                                          [](const Discard& discard) {
                                              return !discard.faceUp;
                                          });
            }
            if (cardAvailable(state, player, kokajiSukoyaCard)) {
                const std::vector<int>& history = state.players[player].discardedTypes;
                permitted |= std::find(history.begin(), history.end(), tileType(tile)) !=
                             history.end();
            }
            if (cardAvailable(state, player, fukujiMihokoCard)) {
                const std::vector<Discard>& own = state.players[player].pond;
                std::vector<Discard>::const_reverse_iterator last =
                    std::find_if(own.rbegin(), own.rend(), [](const Discard& discard) {
                        return discard.faceUp && !discard.claimed;
                    });
                if (last != own.rend()) {
                    for (int opponent = 0; opponent < 4; ++opponent) {
                        if (opponent == player) {
                            continue;
                        }
                        permitted |= std::any_of(state.players[opponent].pond.begin(),
                                                 state.players[opponent].pond.end(),
                                                 [&](const Discard& discard) {
                                                     return discard.faceUp && !discard.claimed &&
                                                            tileType(discard.tile) ==
                                                                tileType(last->tile);
                                                 });
                    }
                }
            }
            for (const std::shared_ptr<const ActionPolicy>& policy : policies) {
                permitted |= policyAvailable(state, player, *policy) &&
                             policy->permitsFaceDownDiscard(state, player);
            }
            return permitted;
        }
        bool faceDownBlockedFor(const GameState& state, int player) {
            for (int owner = 0; owner < 4; ++owner) {
                if (owner != player &&
                    cardAvailable(state, owner, haramuraNodokaCard)) {
                    return true;
                }
            }
            return false;
        }
        std::vector<int> optionNumbers(const std::string& option) {
            std::vector<int> values;
            size_t start = option.find(':') + 1;
            while (start <= option.size()) {
                size_t end = option.find(':', start);
                values.push_back(std::stoi(option.substr(start, end - start)));
                if (end == std::string::npos) {
                    break;
                }
                start = end + 1;
            }
            return values;
        }
        void validatePolicy(const GameState& state, const ActionPolicy& policy,
                            const Command& command) {
            if (policyAvailable(state, command.player, policy)) {
                policy.validate(state, command);
            }
        }
        std::optional<int> narukaSeat(const GameState& state) {
            for (int player = 0; player < 4; ++player) {
                if (cardAvailable(state, player, motouchiNarukaCard) &&
                    state.players[player].score >= 1000) {
                    return player;
                }
            }
            return std::nullopt;
        }
        bool isCall(Action action) {
            return action == Action::Chii || action == Action::ClosedChii ||
                   action == Action::Pon || action == Action::PastPon ||
                   action == Action::Po ||
                   action == Action::Daiminkan || action == Action::Chan;
        }
        bool closedHand(const Hand& hand) {
            return std::all_of(hand.melds.begin(), hand.melds.end(),
                               [](const Meld& meld) { return meld.concealed; });
        }
        bool strictlyLast(const GameState& state, int player) {
            int score = state.players[player].score;
            for (int other = 0; other < 4; ++other) {
                if (other != player && score >= state.players[other].score) {
                    return false;
                }
            }
            return true;
        }
        int hanadaIndicatorCount(const GameState& state, int player) {
            std::array<int, 4> scores{};
            for (int index = 0; index < 4; ++index) {
                scores[index] = state.players[index].score;
            }
            std::sort(scores.begin(), scores.end(), std::greater<int>{});
            long long gap = static_cast<long long>(scores[2]) -
                            state.players[player].score;
            return gap > 0 ? static_cast<int>((gap + 2999) / 3000) : 0;
        }
        int indicatedDora(TileId indicator) {
            int type = tileType(indicator);
            if (type < 27) {
                return type / 9 * 9 + (type + 1) % 9;
            }
            return type < 31 ? 27 + (type - 26) % 4 :
                   31 + (type - 30) % 3;
        }
        long long tableBets(const GameState& state) {
            return static_cast<long long>(state.riichiPot) + state.cardBetPot;
        }
        bool satohaTrigger(const OffTurnEvent& event, int player) {
            if (event.actor == player) {
                return false;
            }
            return event.kind == OffTurnEventKind::ExtraTurnStarted ||
                   event.kind == OffTurnEventKind::RiichiDeclared ||
                   (event.kind == OffTurnEventKind::Discard && event.faceDown) ||
                   (event.kind == OffTurnEventKind::CallResolved && event.action &&
                    (*event.action == Action::Chii ||
                     *event.action == Action::ClosedChii));
        }
        class MihokoTiming final : public TimingPolicy {
        public:
            std::optional<CardId> sourceCard() const override {
                return fukujiMihokoCard;
            }
            std::vector<std::string> options(const GameState& state, TimingPoint point,
                                             int player) const override {
                bool beforeTurn = point == TimingPoint::AfterDiscard && state.reaction &&
                                  (state.reaction->discarder + 1) % 4 == player;
                bool ownTurn = (point == TimingPoint::BeforeDraw ||
                                point == TimingPoint::BeforeReplacementDraw ||
                                point == TimingPoint::BeforeDiscard) &&
                               state.currentPlayer == player;
                if (!beforeTurn && !ownTurn) {
                    return {};
                }
                int cycle = static_cast<int>(state.players[player].discardHistory.size());
                std::vector<std::string> result;
                if (state.mihokoPeekUsedAtDiscardCount[player] != cycle) {
                    for (int zone = 0; zone < 5; ++zone) {
                        WallZone wallZone = static_cast<WallZone>(zone);
                        for (size_t index = 0; index < state.wall.zoneSize(wallZone); ++index) {
                            if (wallZone == WallZone::Indicator &&
                                index < static_cast<size_t>(state.activeIndicators)) {
                                continue;
                            }
                            result.push_back("mihoko:" + std::to_string(zone) + ":0:" +
                                             std::to_string(index));
                        }
                    }
                    for (int owner = 0; owner < 4; ++owner) {
                        for (size_t index = 0; index < state.players[owner].pond.size(); ++index) {
                            const Discard& discard = state.players[owner].pond[index];
                            if (!discard.faceUp && !discard.claimed) {
                                result.push_back("mihoko:5:" + std::to_string(owner) + ":" +
                                                 std::to_string(index));
                            }
                        }
                        if (owner != player && state.mairuFaceDown[owner]) {
                            const Hand& hand = state.players[owner].hand;
                            for (size_t index = 0; index < hand.concealed.size(); ++index) {
                                TileId tile = hand.concealed[index];
                                if (hand.drawn != tile &&
                                    std::find(state.mairuHiddenTiles[owner].begin(),
                                              state.mairuHiddenTiles[owner].end(), tile) !=
                                        state.mairuHiddenTiles[owner].end()) {
                                    result.push_back("mihoko:6:" + std::to_string(owner) +
                                                     ":" + std::to_string(index));
                                }
                            }
                        }
                    }
                    for (size_t index = 0; index < state.setAside.size(); ++index) {
                        if (!state.setAside[index].faceUp) {
                            result.push_back("mihoko:7:0:" + std::to_string(index));
                        }
                    }
                }
                return result;
            }
            void resolve(GameState& state, TimingPoint, int player,
                         const std::string& option) const override {
                int cycle = static_cast<int>(state.players[player].discardHistory.size());
                std::vector<int> numbers = optionNumbers(option);
                if (numbers.size() != 3) {
                    throw std::logic_error("Invalid Mihoko inspection");
                }
                int zone = numbers[0];
                int owner = numbers[1];
                size_t index = static_cast<size_t>(numbers[2]);
                TileId tile;
                if (zone >= 0 && zone < 5) {
                    tile = state.wall.slot(static_cast<WallZone>(zone), index);
                } else if (zone == 5) {
                    tile = state.players[owner].pond.at(index).tile;
                } else if (zone == 6) {
                    tile = state.players[owner].hand.concealed.at(index);
                } else if (zone == 7) {
                    tile = state.setAside.at(index).tile;
                } else {
                    throw std::logic_error("Invalid Mihoko inspection zone");
                }
                revealTileTo(state, tile, player);
                state.mihokoPeekUsedAtDiscardCount[player] = cycle;
            }
        };
        class MihokoHandsTiming final : public TimingPolicy {
        public:
            std::optional<CardId> sourceCard() const override {
                return fukujiMihokoCard;
            }
            std::vector<std::string> options(const GameState& state, TimingPoint point,
                                             int player) const override {
                bool beforeTurn = point == TimingPoint::AfterDiscard && state.reaction &&
                                  (state.reaction->discarder + 1) % 4 == player;
                bool ownTurn = (point == TimingPoint::BeforeDraw ||
                                point == TimingPoint::BeforeReplacementDraw ||
                                point == TimingPoint::BeforeDiscard) &&
                               state.currentPlayer == player;
                int cycle = static_cast<int>(state.players[player].discardHistory.size());
                if ((beforeTurn || ownTurn) && strictlyLast(state, player) &&
                    state.mihokoHandsSeenAtDiscardCount[player] != cycle) {
                    return {"mihoko:look-hands"};
                }
                return {};
            }
            void resolve(GameState& state, TimingPoint, int player,
                         const std::string&) const override {
                for (int owner = 0; owner < 4; ++owner) {
                    if (owner != player) {
                        for (TileId tile : state.players[owner].hand.concealed) {
                            revealTileTo(state, tile, player);
                        }
                    }
                }
                state.mihokoHandsSeenAtDiscardCount[player] =
                    static_cast<int>(state.players[player].discardHistory.size());
            }
        };
        class SatohaTiming final : public TimingPolicy {
        public:
            std::optional<CardId> sourceCard() const override {
                return tsujigaitoSatohaCard;
            }
            std::vector<std::string> options(const GameState&, TimingPoint,
                                             int) const override {
                return {};
            }
            void resolve(GameState&, TimingPoint, int,
                         const std::string&) const override {
            }
            std::vector<std::string> eventOptions(const GameState& state,
                                                   const OffTurnEvent& event,
                                                   int player) const override {
                if (!satohaTrigger(event, player) ||
                    !closedHand(state.players[player].hand) ||
                    state.players[player].riichi || state.wall.empty() ||
                    !state.satohaPeekedTile[player] ||
                    state.wall.live().front() != *state.satohaPeekedTile[player]) {
                    return {};
                }
                std::vector<std::string> result;
                for (size_t index = 0; index < state.players[player].hand.concealed.size();
                     ++index) {
                    result.push_back("satoha:" + std::to_string(index));
                }
                return result;
            }
            bool proposesTileSwap(const GameState&, TimingPoint point, int,
                                  const std::string& option) const override {
                return point == TimingPoint::OffTurnEvent &&
                       option.rfind("satoha:", 0) == 0;
            }
            void resolveEvent(GameState& state, const OffTurnEvent&, int player,
                              const std::string& option) const override {
                size_t index = std::stoul(option.substr(7));
                if (!state.satohaPeekedTile[player] || state.wall.empty() ||
                    state.wall.live().front() != *state.satohaPeekedTile[player]) {
                    throw std::logic_error("Satoha's peeked tile moved");
                }
                TileId outgoing = state.players[player].hand.concealed.at(index);
                swapTiles(state, {TileZone::ConcealedHand, index, player},
                          {TileZone::LiveWall, 0});
                revealTileTo(state, outgoing, player);
            }
        };
        class KinueTiming final : public TimingPolicy {
        public:
            std::optional<CardId> sourceCard() const override {
                return atagoKinueCard;
            }
            std::vector<std::string> options(const GameState& state, TimingPoint point,
                                             int player) const override {
                if ((point != TimingPoint::BeforeDraw &&
                     point != TimingPoint::BeforeReplacementDraw &&
                     point != TimingPoint::BeforeDiscard) ||
                    state.currentPlayer != player || state.kinueBetPlaced[player] ||
                    state.players[player].score < 1000 ||
                    state.cardBetPot > std::numeric_limits<int>::max() - 1000 ||
                    !state.meldLegal[player] ||
                    std::none_of(state.setAside.begin(), state.setAside.end(),
                                 [&](const SetAsideTile& tile) {
                                     return tile.owner == player;
                                 })) {
                    return {};
                }
                Hand before = state.players[player].hand;
                if (before.drawn) {
                    before.concealed.erase(std::find(before.concealed.begin(),
                                                     before.concealed.end(), *before.drawn));
                    before.drawn.reset();
                }
                try {
                    if (!HandRules{}.waits(before).empty()) {
                        return {"kinue:bet"};
                    }
                } catch (const std::invalid_argument&) {
                }
                return {};
            }
            void resolve(GameState& state, TimingPoint, int player,
                         const std::string&) const override {
                state.players[player].score -= 1000;
                state.cardBetPot += 1000;
                state.kinueBetPlaced[player] = true;
            }
        };
        class SawayaTiming final : public TimingPolicy {
        public:
            std::optional<CardId> sourceCard() const override {
                return shishiharaSawayaCard;
            }
            std::vector<std::string> options(const GameState& state, TimingPoint point,
                                             int player) const override {
                if (point == TimingPoint::AfterReaction) {
                    if (state.turnAdvanceDiscarder == player &&
                        state.sawayaExtraTurnTile[player] &&
                        !state.extraTurnCooldown[player] && !state.wall.empty() &&
                        state.wall.live().front() == *state.sawayaExtraTurnTile[player]) {
                        return {"sawaya:extra"};
                    }
                    return {};
                }
                if (point != TimingPoint::AfterDiscard || !state.reaction ||
                    state.reaction->discarder != player ||
                    state.players[player].riichi) {
                    return {};
                }
                size_t count = state.players[player].discardHistory.size();
                if (count != 1 && count != 7 && count != 13) {
                    return {};
                }
                int type = tileType(state.players[player].discardHistory.back().tile);
                bool dora = false;
                for (int indicator = 0; indicator < state.activeIndicators; ++indicator) {
                    dora |= type == indicatedDora(state.wall.indicator(indicator));
                }
                if (!dora) {
                    return {};
                }
                std::vector<std::string> result;
                for (size_t hand = 0; hand < state.players[player].hand.concealed.size(); ++hand) {
                    for (int indicator = 0; indicator < state.activeIndicators; ++indicator) {
                        result.push_back("sawaya:swap:" + std::to_string(hand) + ":" +
                                         std::to_string(indicator));
                    }
                }
                return result;
            }
            bool proposesTileSwap(const GameState&, TimingPoint point, int,
                                  const std::string& option) const override {
                return point == TimingPoint::AfterDiscard &&
                       option.rfind("sawaya:swap:", 0) == 0;
            }
            void resolve(GameState& state, TimingPoint point, int player,
                         const std::string& option) const override {
                if (point == TimingPoint::AfterReaction && option == "sawaya:extra") {
                    requestExtraTurn(state, player);
                    state.sawayaExtraTurnTile[player].reset();
                    return;
                }
                size_t separator = option.find(':', 12);
                if (option.rfind("sawaya:swap:", 0) != 0 ||
                    separator == std::string::npos) {
                    throw std::logic_error("Invalid Sawaya indicator swap");
                }
                size_t hand = std::stoul(option.substr(12, separator - 12));
                size_t indicator = std::stoul(option.substr(separator + 1));
                TileId incoming = state.wall.indicator(indicator);
                TileId outgoing = state.players[player].hand.concealed.at(hand);
                swapTiles(state, {TileZone::ConcealedHand, hand, player},
                          {TileZone::Indicator, indicator});
                state.visibility.tileRevealTo[incoming] = 0x0f;
                state.visibility.tileHideFrom[incoming] = 0;
                state.visibility.tileRevealTo[outgoing] = 0x0f;
                state.visibility.tileHideFrom[outgoing] = 0;
            }
        };
        void applySuccessfulCallEffects(GameState& state, const Command& call,
                                        int source, bool wasClosed,
                                        bool brokeIppatsu) {
            state.callThisTurn = call.action;
            state.junFaceDownChoice = false;
            state.junIppatsuChoicePending = false;
            if (wasClosed && !closedHand(state.players[call.player].hand)) {
                for (int owner = 0; owner < 4; ++owner) {
                    if (owner == call.player ||
                        !cardAvailable(state, owner, aislinnWishartCard)) {
                        continue;
                    }
                    if (state.cardBetPot > std::numeric_limits<int>::max() - 1500) {
                        throw std::overflow_error("Aislinn opening bet overflow");
                    }
                    state.players[call.player].score -= 1500;
                    state.cardBetPot += 1500;
                }
            }
            if (cardAvailable(state, call.player, inoueJunCard)) {
                state.players[source].score -= 700;
                state.players[call.player].score += 700;
                if (!state.wall.empty()) {
                    state.pendingExtraTurnPlayer = call.player;
                    state.junIppatsuChoicePending = brokeIppatsu;
                }
            }
            if (cardAvailable(state, call.player, someyaMakoCard) &&
                !state.wall.empty() &&
                std::any_of(state.players[call.player].hand.melds.begin(),
                            state.players[call.player].hand.melds.end(),
                            [&](const Meld& meld) {
                                return std::any_of(meld.tiles.begin(), meld.tiles.end(),
                                                   [&](TileId tile) {
                                    return tile == call.tile ||
                                           std::find(call.consumed.begin(),
                                                     call.consumed.end(), tile) !=
                                               call.consumed.end();
                                }) &&
                                       std::any_of(meld.tiles.begin(), meld.tiles.end(),
                                                   [](TileId tile) {
                                    int type = tileType(tile);
                                    return (type >= 18 && type < 27) || type == 32;
                                });
                            })) {
                state.pendingExtraTurnPlayer = call.player;
            }
        }
        bool duelPair(const GameState& state, int from, int to) {
            return state.duel &&
                   ((state.duel->initiator == from && state.duel->rival == to) ||
                    (state.duel->initiator == to && state.duel->rival == from));
        }
        void doubleDuelPayments(const GameState& state, std::vector<Payment>& payments) {
            for (Payment& payment : payments) {
                if (duelPair(state, payment.from, payment.to)) {
                    if (payment.points > std::numeric_limits<int>::max() / 2) {
                        throw std::overflow_error("Duel payment overflow");
                    }
                    payment.points *= 2;
                }
            }
        }
        std::vector<TileId> reactionWinTiles(const GameState& state,
                                             const ReactionWindow& window,
                                             int player) {
            if (window.kind == ReactionKind::Shouminkan && window.kanCommand &&
                window.kanCommand->action == Action::Shouminchan &&
                cardAvailable(state, player, miyanagaSakiCard)) {
                std::vector<TileId> tiles = window.kanCommand->consumed;
                tiles.push_back(window.tile);
                return tiles;
            }
            if (window.kind != ReactionKind::Anchan) {
                return {window.tile};
            }
            if (!window.kanCommand || window.kanCommand->action != Action::Anchan ||
                window.kanCommand->consumed.size() != 4) {
                throw std::logic_error("Anchan reaction lacks its declared tiles");
            }
            return window.kanCommand->consumed;
        }
        int tileCategory(TileId tile) {
            int type = tileType(tile);
            return type < 27 ? type / 9 : 3;
        }
        bool hasUumensai(const GameState& state, int player, TileId winningTile,
                          bool tsumo) {
            std::array<bool, 5> categories{};
            const Hand& hand = state.players[player].hand;
            auto mark = [&](TileId tile) {
                int type = tileType(tile);
                categories[type < 27 ? type / 9 : type < 31 ? 3 : 4] = true;
            };
            for (TileId tile : hand.concealed) {
                mark(tile);
            }
            for (const Meld& meld : hand.melds) {
                for (TileId tile : meld.tiles) {
                    mark(tile);
                }
            }
            if (!tsumo) {
                mark(winningTile);
            }
            return std::all_of(categories.begin(), categories.end(),
                               [](bool present) { return present; });
        }
        class KoromoTiming final : public TimingPolicy {
        public:
            std::optional<CardId> sourceCard() const override {
                return amaeKoromoCard;
            }
            std::vector<std::string> options(const GameState& state, TimingPoint point,
                                             int player) const override {
                if (point != TimingPoint::AfterDiscard || !state.reaction ||
                    state.reaction->discarder != player ||
                    !closedHand(state.players[player].hand) || state.wall.empty()) {
                    return {};
                }
                std::vector<std::string> result = {"koromo:1"};
                bool onlyRiichi = state.players[player].riichi;
                for (int other = 0; other < 4; ++other) {
                    if (other != player && state.players[other].riichi) {
                        onlyRiichi = false;
                    }
                }
                if (onlyRiichi && state.wall.live().size() >= 2) {
                    result.push_back("koromo:2");
                }
                return result;
            }
            void resolve(GameState& state, TimingPoint, int,
                         const std::string& option) const override {
                int count = option == "koromo:2" ? 2 : 1;
                for (int index = 0; index < count; ++index) {
                    state.wall.appendLiveEndToDeadEnd();
                }
            }
        };
        class TakamiTiming final : public TimingPolicy {
        public:
            std::optional<CardId> sourceCard() const override {
                return shibuyaTakamiCard;
            }
            std::vector<std::string> options(const GameState& state, TimingPoint point,
                                             int player) const override {
                std::vector<std::string> result;
                if (point != TimingPoint::BeforeDraw || player != state.currentPlayer ||
                    state.pendingDrawSource || !state.matanoDrawQueue[player].empty() ||
                    state.wall.empty() ||
                    state.players[player].riichi) {
                    return result;
                }
                const std::vector<Discard>& pond = state.players[player].pond;
                for (size_t index = 0; index < pond.size(); ++index) {
                    if (!pond[index].claimed) {
                        result.push_back("takami:" + std::to_string(index));
                    }
                }
                return result;
            }
            void resolve(GameState& state, TimingPoint, int player,
                         const std::string& option) const override {
                size_t index = std::stoul(option.substr(7));
                selectDrawSource(state, player, {TileZone::Pond, index, player});
                state.wall.appendLiveEndToDeadEnd();
            }
        };
        class PondSwapTiming : public TimingPolicy {
        protected:
            static std::vector<std::string> swaps(const GameState& state, int player,
                                                   bool sameCategory,
                                                   const std::string& prefix) {
                std::vector<std::string> result;
                const std::vector<TileId>& hand = state.players[player].hand.concealed;
                for (size_t handIndex = 0; handIndex < hand.size(); ++handIndex) {
                    for (int owner = 0; owner < 4; ++owner) {
                        const std::vector<Discard>& pond = state.players[owner].pond;
                        for (size_t pondIndex = 0; pondIndex < pond.size(); ++pondIndex) {
                            const Discard& discard = pond[pondIndex];
                            if (discard.claimed || !discard.faceUp) {
                                continue;
                            }
                            bool match = sameCategory
                                ? tileCategory(hand[handIndex]) == tileCategory(discard.tile)
                                : tileType(hand[handIndex]) < 27 &&
                                  tileType(discard.tile) < 27 &&
                                  tileType(hand[handIndex]) % 9 == tileType(discard.tile) % 9;
                            if (match) {
                                result.push_back(prefix + std::to_string(handIndex) + ":" +
                                                 std::to_string(owner) + ":" +
                                                 std::to_string(pondIndex));
                            }
                        }
                    }
                }
                return result;
            }
            static void exchange(GameState& state, int player, const std::string& option) {
                size_t first = option.find(':');
                size_t second = option.find(':', first + 1);
                size_t third = option.find(':', second + 1);
                size_t handIndex = std::stoul(option.substr(first + 1, second - first - 1));
                int owner = std::stoi(option.substr(second + 1, third - second - 1));
                size_t pondIndex = std::stoul(option.substr(third + 1));
                swapTiles(state, {TileZone::ConcealedHand, handIndex, player},
                          {TileZone::Pond, pondIndex, owner});
            }
        public:
            bool proposesTileSwap(const GameState&, TimingPoint, int,
                                  const std::string&) const override {
                return true;
            }
        };
        class AkoTiming final : public PondSwapTiming {
        public:
            std::optional<CardId> sourceCard() const override {
                return atarashiAkoCard;
            }
            std::vector<std::string> options(const GameState& state, TimingPoint point,
                                             int player) const override {
                if (point != TimingPoint::BeforeDiscard || player != state.currentPlayer ||
                    !state.callThisTurn || state.players[player].riichi) {
                    return {};
                }
                return swaps(state, player, true, "ako:");
            }
            void resolve(GameState& state, TimingPoint, int player,
                         const std::string& option) const override {
                exchange(state, player, option);
            }
        };
        class HajimeTiming final : public PondSwapTiming {
        public:
            std::optional<CardId> sourceCard() const override {
                return kunihiroHajimeCard;
            }
            std::vector<std::string> options(const GameState& state, TimingPoint point,
                                             int player) const override {
                size_t count = state.players[player].discardHistory.size();
                if (point != TimingPoint::BeforeDiscard || player != state.currentPlayer ||
                    (count != 6 && count != 12) || state.players[player].riichi) {
                    return {};
                }
                return swaps(state, player, false, "hajime:");
            }
            std::vector<std::string> eventOptions(const GameState& state,
                                                   const OffTurnEvent& event,
                                                   int player) const override {
                bool ownMilestone = event.kind == OffTurnEventKind::Discard &&
                    event.actor == player &&
                    (state.players[player].discardHistory.size() == 6 ||
                     state.players[player].discardHistory.size() == 12);
                bool opponentRiichi = event.kind == OffTurnEventKind::RiichiDeclared &&
                    event.actor != player;
                if (!ownMilestone && !opponentRiichi) {
                    return {};
                }
                if (state.players[player].riichi) {
                    return {};
                }
                return swaps(state, player, false, "hajime:");
            }
            void resolve(GameState& state, TimingPoint, int player,
                         const std::string& option) const override {
                exchange(state, player, option);
            }
            void resolveEvent(GameState& state, const OffTurnEvent&, int player,
                              const std::string& option) const override {
                exchange(state, player, option);
            }
        };
        class ArataTiming final : public PondSwapTiming {
        public:
            std::optional<CardId> sourceCard() const override {
                return sagimoriArataCard;
            }
            std::vector<std::string> options(const GameState& state, TimingPoint point,
                                             int player) const override {
                if ((point != TimingPoint::BeforeDraw &&
                     point != TimingPoint::BeforeReplacementDraw &&
                     point != TimingPoint::BeforeDiscard) ||
                    player != state.currentPlayer || state.roundWind != 28 ||
                    state.hasWonHand[player] || state.players[player].riichi ||
                    state.arataLastSwapDiscardCount[player] ==
                        static_cast<int>(state.players[player].discardHistory.size())) {
                    return {};
                }
                std::vector<std::string> result;
                const std::vector<TileId>& hand = state.players[player].hand.concealed;
                for (size_t handIndex = 0; handIndex < hand.size(); ++handIndex) {
                    int type = tileType(hand[handIndex]);
                    if (type >= 27) {
                        continue;
                    }
                    for (int owner = 0; owner < 4; ++owner) {
                        const std::vector<Discard>& pond = state.players[owner].pond;
                        for (size_t pondIndex = 0; pondIndex < pond.size(); ++pondIndex) {
                            int pondType = tileType(pond[pondIndex].tile);
                            if (pond[pondIndex].claimed || !pond[pondIndex].faceUp ||
                                pondType < 9 || pondType >= 18 ||
                                type % 9 != pondType % 9) {
                                continue;
                            }
                            result.push_back("arata:" + std::to_string(handIndex) + ":" +
                                             std::to_string(owner) + ":" +
                                             std::to_string(pondIndex));
                        }
                    }
                }
                return result;
            }
            void resolve(GameState& state, TimingPoint, int player,
                         const std::string& option) const override {
                exchange(state, player, option);
                state.arataLastSwapDiscardCount[player] =
                    static_cast<int>(state.players[player].discardHistory.size());
            }
        };
        class ChoeTiming final : public TimingPolicy {
        public:
            std::optional<CardId> sourceCard() const override {
                return choeMyeonghwaCard;
            }
            std::vector<std::string> options(const GameState& state, TimingPoint point,
                                             int player) const override {
                if (point != TimingPoint::AfterDiscard || !state.reaction ||
                    state.reaction->kind != ReactionKind::Discard ||
                    state.reaction->discarder == player ||
                    state.players[player].riichi ||
                    !state.players[state.reaction->discarder].pond.back().faceUp) {
                    return {};
                }
                int type = tileType(state.reaction->tile);
                int seatWind = 27 + (player - state.dealer + 4) % 4;
                if (type != seatWind && type != state.roundWind) {
                    return {};
                }
                std::vector<std::string> result;
                const Hand& hand = state.players[player].hand;
                for (size_t index = 0; index < hand.concealed.size(); ++index) {
                    int heldType = tileType(hand.concealed[index]);
                    if (heldType >= 27 || heldType % 9 == 0 || heldType % 9 == 8) {
                        result.push_back("choe:" + std::to_string(index));
                    }
                }
                return result;
            }
            void resolve(GameState& state, TimingPoint, int player,
                         const std::string& option) const override {
                size_t index = std::stoul(option.substr(5));
                int discarder = state.reaction->discarder;
                size_t pondIndex = state.players[discarder].pond.size() - 1;
                swapTiles(state, {TileZone::ConcealedHand, index, player},
                          {TileZone::Pond, pondIndex, discarder});
            }
            bool proposesTileSwap(const GameState&, TimingPoint, int,
                                  const std::string&) const override {
                return true;
            }
        };
        class SumireTiming final : public TimingPolicy {
        public:
            std::optional<CardId> sourceCard() const override {
                return hiroseSumireCard;
            }
            std::vector<std::string> options(const GameState& state, TimingPoint point,
                                             int player) const override {
                if ((point != TimingPoint::BeforeDraw &&
                     point != TimingPoint::BeforeDiscard) ||
                    player != state.currentPlayer ||
                    !state.players[player].discardHistory.empty() ||
                    state.sumireTarget[player]) {
                    return {};
                }
                std::vector<std::string> result;
                for (int opponent = 0; opponent < 4; ++opponent) {
                    if (opponent != player) {
                        result.push_back("sumire:" + std::to_string(opponent));
                    }
                }
                return result;
            }
            void resolve(GameState& state, TimingPoint, int player,
                         const std::string& option) const override {
                state.sumireTarget[player] = option.back() - '0';
            }
        };
        class YaeTiming final : public TimingPolicy {
        public:
            std::optional<CardId> sourceCard() const override {
                return yaeKobashiriCard;
            }
            std::vector<std::string> options(const GameState&, TimingPoint,
                                             int) const override {
                return {};
            }
            void resolve(GameState&, TimingPoint, int,
                         const std::string&) const override {
            }
            std::vector<std::string> eventOptions(const GameState& state,
                                                  const OffTurnEvent& event,
                                                  int player) const override {
                if (event.kind != OffTurnEventKind::Discard ||
                    !event.tile || event.actor == player || !state.reaction ||
                    state.reaction->kind != ReactionKind::Discard ||
                    state.reaction->discarder != event.actor ||
                    state.players[event.actor].pond.empty() ||
                    !state.players[event.actor].pond.back().faceUp ||
                    !yaeCanClaim(state, player, state.reaction->tile)) {
                    return {};
                }
                return {"yae:claim"};
            }
            void resolveEvent(GameState& state, const OffTurnEvent&, int player,
                              const std::string& option) const override {
                if (option != "yae:claim") {
                    throw std::invalid_argument("Unknown Yae claim");
                }
                requestTurnInterruption(state, player);
            }
        };
        class YumiTiming final : public TimingPolicy {
        public:
            std::optional<CardId> sourceCard() const override {
                return kajikiYumiCard;
            }
            std::vector<std::string> options(const GameState&, TimingPoint,
                                             int) const override {
                return {};
            }
            void resolve(GameState&, TimingPoint, int,
                         const std::string&) const override {
            }
            std::vector<std::string> eventOptions(const GameState& state,
                                                   const OffTurnEvent& event,
                                                   int player) const override {
                if (event.kind != OffTurnEventKind::CallResolved ||
                    event.actor != player) {
                    return {};
                }
                std::vector<std::string> result;
                bool blocked = faceDownBlockedFor(state, player);
                const std::vector<Meld>& own = state.players[player].hand.melds;
                for (size_t source = 0; source < own.size(); ++source) {
                    for (int owner = 0; owner < 4; ++owner) {
                        const std::vector<Meld>& targets =
                            state.players[owner].hand.melds;
                        for (size_t target = 0; target < targets.size(); ++target) {
                            if ((owner == player && source == target) ||
                                (owner != player && state.players[owner].riichi &&
                                 (targets[target].kind == MeldKind::Quad ||
                                  targets[target].kind == MeldKind::SequenceQuad) &&
                                 targets[target].concealed)) {
                                continue;
                            }
                            std::string prefix = "yumi:" + std::to_string(source) + ":" +
                                std::to_string(owner) + ":" + std::to_string(target);
                            if (blocked) {
                                result.push_back(prefix + ":-1:-1");
                                continue;
                            }
                            for (int pondOwner = 0; pondOwner < 4; ++pondOwner) {
                                const std::vector<Discard>& pond =
                                    state.players[pondOwner].pond;
                                for (size_t index = 0; index < pond.size(); ++index) {
                                    if (!pond[index].claimed && pond[index].faceUp) {
                                        result.push_back(prefix + ":" +
                                            std::to_string(pondOwner) + ":" +
                                            std::to_string(index));
                                    }
                                }
                            }
                        }
                    }
                }
                return result;
            }
            void resolveEvent(GameState& state, const OffTurnEvent&, int player,
                              const std::string& option) const override {
                std::vector<int> numbers = optionNumbers(option);
                if (numbers.size() != 5) {
                    throw std::logic_error("Invalid Yumi meld swap choice");
                }
                swapMelds(state, player, static_cast<size_t>(numbers[0]),
                          numbers[1], static_cast<size_t>(numbers[2]), HandRules{});
                if (numbers[3] >= 0) {
                    int pondOwner = numbers[3];
                    size_t pondIndex = static_cast<size_t>(numbers[4]);
                    Discard& discard = state.players[pondOwner].pond.at(pondIndex);
                    if (discard.claimed || !discard.faceUp) {
                        throw std::invalid_argument("Yumi must flip an unclaimed face-up tile");
                    }
                    discard.faceUp = false;
                    rebuildFuritenTiles(state);
                    state.pendingOffTurnEvents.insert(
                        state.pendingOffTurnEvents.begin(),
                        {OffTurnEventKind::PondTileFlipped, player, pondOwner,
                         discard.tile, std::nullopt, true});
                }
            }
        };
        class MatanoTiming final : public TimingPolicy {
        public:
            std::optional<CardId> sourceCard() const override {
                return matanoSeikoCard;
            }
            std::vector<std::string> options(const GameState&, TimingPoint,
                                             int) const override {
                return {};
            }
            void resolve(GameState&, TimingPoint, int,
                         const std::string&) const override {
            }
            std::vector<std::string> eventOptions(const GameState& state,
                                                   const OffTurnEvent& event,
                                                   int player) const override {
                if (event.kind != OffTurnEventKind::CallResolved ||
                    event.actor != player || event.action != Action::Pon) {
                    return {};
                }
                std::vector<std::string> result;
                for (int owner = 0; owner < 4; ++owner) {
                    if (owner == player) {
                        continue;
                    }
                    const std::vector<Discard>& pond = state.players[owner].pond;
                    for (size_t index = 0; index < pond.size(); ++index) {
                        if (!pond[index].claimed && pond[index].faceUp) {
                            result.push_back("matano:" + std::to_string(owner) + ":" +
                                             std::to_string(index));
                        }
                    }
                }
                return result;
            }
            void resolveEvent(GameState& state, const OffTurnEvent&, int player,
                              const std::string& option) const override {
                std::vector<int> numbers = optionNumbers(option);
                if (numbers.size() != 2) {
                    throw std::invalid_argument("Invalid Matano pond selection");
                }
                int owner = numbers[0];
                size_t index = static_cast<size_t>(numbers[1]);
                TileId tile = state.players.at(owner).pond.at(index).tile;
                setAsideTile(state, {TileZone::Pond, index, owner}, player, true);
                state.matanoDrawQueue[player].push_back(tile);
            }
        };
        class NanpoTiming final : public TimingPolicy {
            static bool canDraw(const GameState& state, int player) {
                (void)player;
                return state.wall.live().size() >= 2;
            }
            static std::vector<std::string> returns(const GameState& state, int player) {
                const Hand& hand = state.players[player].hand;
                std::vector<std::string> result;
                const NanpoReturn& pending = *state.nanpoReturn;
                for (size_t first = 0; first < hand.concealed.size(); ++first) {
                    for (size_t second = first + 1; second < hand.concealed.size(); ++second) {
                        if (state.players[player].riichi &&
                            !((hand.concealed[first] == pending.extraTiles[0] &&
                               hand.concealed[second] == pending.extraTiles[1]) ||
                              (hand.concealed[first] == pending.extraTiles[1] &&
                               hand.concealed[second] == pending.extraTiles[0]))) {
                            continue;
                        }
                        result.push_back("nanpo:" + std::to_string(first) + ":" +
                                         std::to_string(second));
                    }
                }
                return result;
            }
            static void resolveChoice(GameState& state, int player,
                                      const std::string& option) {
                if (option == "nanpo:draw") {
                    std::optional<TileId> original = state.players[player].hand.drawn;
                    bool originalLastLive = state.lastLiveDraw;
                    bool originalReplacement = state.replacementDraw;
                    std::vector<TileLocation> sources = {{TileZone::LiveWall, 0}};
                    sources.push_back({TileZone::LiveWall, 1});
                    std::vector<TileId> drawn =
                        drawTilesFromSources(state, player, sources, 1);
                    state.nanpoReturn = NanpoReturn{player, original,
                                                    {drawn[0], drawn[1]},
                                                    originalLastLive,
                                                    originalReplacement,
                                                    {state.history[state.history.size() - 2].lastLiveDraw,
                                                     state.history.back().lastLiveDraw}};
                    return;
                }
                std::vector<int> indices = optionNumbers(option);
                if (indices.size() != 2 || !state.nanpoReturn ||
                    state.nanpoReturn->player != player) {
                    throw std::invalid_argument("Invalid Nanpo return choice");
                }
                Hand& hand = state.players[player].hand;
                size_t first = static_cast<size_t>(indices[0]);
                size_t second = static_cast<size_t>(indices[1]);
                TileId firstTile = hand.concealed.at(first);
                TileId secondTile = hand.concealed.at(second);
                NanpoReturn pending = *state.nanpoReturn;
                hand.concealed.erase(hand.concealed.begin() + second);
                hand.concealed.erase(hand.concealed.begin() + first);
                state.wall.appendDeadEnd({firstTile, secondTile});
                auto kept = [&](TileId tile) {
                    return std::find(hand.concealed.begin(), hand.concealed.end(), tile) !=
                           hand.concealed.end();
                };
                if (pending.originalDrawn && kept(*pending.originalDrawn)) {
                    hand.drawn = pending.originalDrawn;
                    state.lastLiveDraw = pending.originalLastLive;
                    state.replacementDraw = pending.originalReplacement;
                } else if (kept(pending.extraTiles[1])) {
                    hand.drawn = pending.extraTiles[1];
                    state.lastLiveDraw = pending.extraLastLive[1];
                    state.replacementDraw = false;
                } else if (kept(pending.extraTiles[0])) {
                    hand.drawn = pending.extraTiles[0];
                    state.lastLiveDraw = pending.extraLastLive[0];
                    state.replacementDraw = false;
                } else {
                    hand.drawn.reset();
                    state.lastLiveDraw = false;
                    state.replacementDraw = false;
                }
                state.nanpoReturn.reset();
            }
        public:
            std::optional<CardId> sourceCard() const override {
                return nanpoKazueCard;
            }
            std::vector<std::string> options(const GameState& state, TimingPoint point,
                                             int player) const override {
                if (state.nanpoReturn && state.nanpoReturn->player == player) {
                    return returns(state, player);
                }
                if (point == TimingPoint::BeforeDiscard &&
                    state.currentPlayer == player && state.roundWind == 28 &&
                    state.players[player].discardHistory.empty() && canDraw(state, player)) {
                    return {"nanpo:draw"};
                }
                return {};
            }
            void resolve(GameState& state, TimingPoint, int player,
                         const std::string& option) const override {
                resolveChoice(state, player, option);
            }
            std::vector<std::string> eventOptions(const GameState& state,
                                                   const OffTurnEvent& event,
                                                   int player) const override {
                if (state.nanpoReturn && state.nanpoReturn->player == player) {
                    return returns(state, player);
                }
                if (state.roundWind == 28 &&
                    event.kind == OffTurnEventKind::Discard &&
                    state.firstSecondRowTile == event.tile &&
                    canDraw(state, player)) {
                    return {"nanpo:draw"};
                }
                return {};
            }
            void resolveEvent(GameState& state, const OffTurnEvent&, int player,
                              const std::string& option) const override {
                resolveChoice(state, player, option);
            }
        };
        class FujitaTiming final : public PondSwapTiming {
        public:
            std::optional<CardId> sourceCard() const override {
                return fujitaYasukoCard;
            }
            std::vector<std::string> options(const GameState&, TimingPoint,
                                             int) const override {
                return {};
            }
            void resolve(GameState&, TimingPoint, int,
                         const std::string&) const override {
            }
            std::vector<std::string> eventOptions(const GameState& state,
                                                   const OffTurnEvent& event,
                                                   int player) const override {
                if (event.actor == player || state.players[player].riichi ||
                    state.players[event.actor].score <= state.players[player].score) {
                    return {};
                }
                bool trigger = event.kind == OffTurnEventKind::CallResolved ||
                    event.kind == OffTurnEventKind::RiichiAccepted ||
                    event.kind == OffTurnEventKind::ExtraTurnStarted ||
                    event.kind == OffTurnEventKind::PondTileFlipped ||
                    (event.kind == OffTurnEventKind::Discard && event.faceDown);
                if (!trigger) {
                    return {};
                }
                std::vector<std::string> result;
                const std::vector<TileId>& hand = state.players[player].hand.concealed;
                const std::vector<Discard>& pond = state.players[event.actor].pond;
                for (size_t handIndex = 0; handIndex < hand.size(); ++handIndex) {
                    for (size_t pondIndex = 0; pondIndex < pond.size(); ++pondIndex) {
                        if (!pond[pondIndex].faceUp || pond[pondIndex].claimed) {
                            continue;
                        }
                        int type = tileType(pond[pondIndex].tile);
                        if (type >= 27 || type % 9 == 0 || type % 9 == 8) {
                            result.push_back("fujita:" + std::to_string(handIndex) +
                                             ":" + std::to_string(pondIndex));
                        }
                    }
                }
                return result;
            }
            void resolveEvent(GameState& state, const OffTurnEvent& event, int player,
                              const std::string& option) const override {
                std::vector<int> numbers = optionNumbers(option);
                if (numbers.size() != 2) {
                    throw std::logic_error("Invalid Fujita tile swap choice");
                }
                swapTiles(state, {TileZone::ConcealedHand,
                                  static_cast<size_t>(numbers[0]), player},
                          {TileZone::Pond, static_cast<size_t>(numbers[1]), event.actor});
            }
        };
        class HitomiTiming final : public TimingPolicy {
        public:
            std::optional<CardId> sourceCard() const override {
                return ezakiHitomiCard;
            }
            std::vector<std::string> options(const GameState&, TimingPoint,
                                             int) const override {
                return {};
            }
            void resolve(GameState&, TimingPoint, int,
                         const std::string&) const override {
            }
            bool proposesTileSwap(const GameState&, TimingPoint, int,
                                  const std::string&) const override {
                return true;
            }
            std::vector<std::string> eventOptions(const GameState& state,
                                                   const OffTurnEvent& event,
                                                   int player) const override {
                if (event.kind != OffTurnEventKind::Discard || event.actor == player ||
                    !state.hasWonHand[event.actor] || state.hasWonHand[player] ||
                    state.hitomiSwappedFrom[player][event.actor] ||
                    state.players[player].riichi || !state.reaction ||
                    state.reaction->kind != ReactionKind::Discard ||
                    state.reaction->discarder != event.actor ||
                    state.players[event.actor].pond.empty() ||
                    !state.players[event.actor].pond.back().faceUp) {
                    return {};
                }
                std::vector<std::string> result;
                const std::vector<TileId>& hand = state.players[player].hand.concealed;
                for (size_t index = 0; index < hand.size(); ++index) {
                    result.push_back("hitomi:" + std::to_string(index));
                }
                return result;
            }
            void resolveEvent(GameState& state, const OffTurnEvent& event,
                              int player, const std::string& option) const override {
                size_t index = std::stoul(option.substr(7));
                swapTiles(state, {TileZone::ConcealedHand, index, player},
                          {TileZone::Pond,
                           state.players[event.actor].pond.size() - 1, event.actor});
                state.hitomiSwappedFrom[player][event.actor] = true;
            }
        };
        class KasumiTiming final : public TimingPolicy {
        public:
            std::optional<CardId> sourceCard() const override {
                return iwatoKasumiCard;
            }
            std::vector<std::string> options(const GameState& state, TimingPoint point,
                                             int player) const override {
                if (point != TimingPoint::BeforeDiscard || player != state.currentPlayer ||
                    state.kasumiSuit[player] ||
                    !state.players[player].discardHistory.empty()) {
                    return {};
                }
                return {"kasumi:manzu", "kasumi:pinzu", "kasumi:souzu",
                        "kasumi:honors"};
            }
            void resolve(GameState& state, TimingPoint, int player,
                         const std::string& option) const override {
                if (option == "kasumi:manzu") {
                    state.kasumiSuit[player] = 0;
                } else if (option == "kasumi:pinzu") {
                    state.kasumiSuit[player] = 1;
                } else if (option == "kasumi:souzu") {
                    state.kasumiSuit[player] = 2;
                } else {
                    state.kasumiSuit[player] = 3;
                }
                refreshCardVisibility(state);
            }
        };
        class HaoTiming final : public TimingPolicy {
        public:
            std::optional<CardId> sourceCard() const override {
                return haoHuiyuCard;
            }
            std::vector<std::string> options(const GameState& state, TimingPoint point,
                                             int player) const override {
                if (point != TimingPoint::BeforeDiscard ||
                    state.currentPlayer != player || state.haoSuit[player] ||
                    !state.players[player].discardHistory.empty()) {
                    return {};
                }
                return {"hao:manzu", "hao:pinzu", "hao:souzu"};
            }
            void resolve(GameState& state, TimingPoint, int player,
                         const std::string& option) const override {
                state.haoSuit[player] = option == "hao:manzu" ? 0 :
                                        option == "hao:pinzu" ? 1 : 2;
            }
        };
        class MiharuTiming final : public TimingPolicy {
        public:
            std::optional<CardId> sourceCard() const override {
                return yoshitomeMiharuCard;
            }
            std::vector<std::string> options(const GameState& state, TimingPoint point,
                                             int player) const override {
                if (point != TimingPoint::BeforeDiscard ||
                    state.currentPlayer != player || state.miharuSuit[player] ||
                    state.players[player].discardHistory.size() >= 7) {
                    return {};
                }
                return {"miharu:manzu", "miharu:pinzu", "miharu:souzu"};
            }
            void resolve(GameState& state, TimingPoint, int player,
                         const std::string& option) const override {
                state.miharuSuit[player] = option == "miharu:manzu" ? 0 :
                                           option == "miharu:pinzu" ? 1 : 2;
                state.miharuFirstDiscardChoice[player] =
                    state.players[player].discardHistory.empty();
            }
        };
        class MairuTiming final : public TimingPolicy {
        public:
            std::optional<CardId> sourceCard() const override {
                return shirouzuMairuCard;
            }
            std::vector<std::string> options(const GameState& state, TimingPoint point,
                                             int player) const override {
                if (point == TimingPoint::AfterReaction && state.choice &&
                    state.choice->resumePhase == Phase::Draw &&
                    state.turnAdvanceDiscarder == player &&
                    !state.extraTurnCooldown[player] &&
                    !state.pendingExtraTurnPlayer && !state.wall.empty()) {
                    return {"mairu:extra-turn"};
                }
                if (point != TimingPoint::BeforeDiscard || player != state.currentPlayer) {
                    return {};
                }
                if (!state.mairuFaceDown[player] &&
                    state.players[player].discardHistory.empty()) {
                    return {"mairu:face-down-hand"};
                }
                std::vector<std::string> result;
                if (state.mairuFaceDown[player] && !state.players[player].riichi &&
                    !state.mairuPeekedTile[player]) {
                    const Hand& hand = state.players[player].hand;
                    for (size_t index = 0; index < hand.concealed.size(); ++index) {
                        if (hand.drawn != hand.concealed[index]) {
                            result.push_back("mairu:peek:" + std::to_string(index));
                        }
                    }
                }
                return result;
            }
            void resolve(GameState& state, TimingPoint point, int player,
                         const std::string& option) const override {
                if (point == TimingPoint::AfterReaction) {
                    requestExtraTurn(state, player);
                } else if (option == "mairu:face-down-hand") {
                    state.mairuFaceDown[player] = true;
                    for (TileId tile : state.players[player].hand.concealed) {
                        if (state.players[player].hand.drawn != tile) {
                            state.mairuHiddenTiles[player].push_back(tile);
                        }
                    }
                } else {
                    size_t index = std::stoul(option.substr(11));
                    state.mairuPeekedTile[player] =
                        state.players[player].hand.concealed.at(index);
                }
            }
        };
        class ShiromiTiming final : public TimingPolicy {
        public:
            std::optional<CardId> sourceCard() const override {
                return kosegawaShiromiCard;
            }
            std::vector<std::string> options(const GameState& state, TimingPoint point,
                                             int player) const override {
                if (point == TimingPoint::AfterReaction && state.choice &&
                    state.choice->resumePhase == Phase::Draw &&
                    state.turnAdvanceDiscarder == player &&
                    state.shiromiSafeDiscard[player] &&
                    !state.extraTurnCooldown[player] &&
                    !state.pendingExtraTurnPlayer && !state.wall.empty()) {
                    return {"shiromi:extra"};
                }
                return {};
            }
            void resolve(GameState& state, TimingPoint, int player,
                         const std::string&) const override {
                requestExtraTurn(state, player);
                state.shiromiFaceDownExtra[player] = true;
            }
        };
        class KomakiTiming final : public TimingPolicy {
        public:
            std::optional<CardId> sourceCard() const override {
                return jindaiKomakiCard;
            }
            std::vector<std::string> options(const GameState&, TimingPoint,
                                             int) const override {
                return {};
            }
            void resolve(GameState&, TimingPoint, int,
                         const std::string&) const override {
            }
            std::vector<std::string> eventOptions(const GameState& state,
                                                   const OffTurnEvent& event,
                                                   int player) const override {
                if (event.kind == OffTurnEventKind::Discard && event.actor == player &&
                    !state.komakiRevealed[player]) {
                    return {"komaki:reveal"};
                }
                return {};
            }
            void resolveEvent(GameState& state, const OffTurnEvent&, int player,
                              const std::string&) const override {
                state.komakiRevealed[player] = true;
                for (int viewer = 0; viewer < 4; ++viewer) {
                    revealHandTo(state, player, viewer);
                }
            }
        };
        class MurohashiHirokoTiming final : public TimingPolicy {
        public:
            std::optional<CardId> sourceCard() const override {
                return murohashiHirokoCard;
            }
            std::vector<std::string> options(const GameState& state, TimingPoint point,
                                             int player) const override {
                (void)state;
                (void)point;
                (void)player;
                return {};
            }
            void resolve(GameState& state, TimingPoint, int,
                         const std::string&) const override {
                (void)state;
            }
            std::vector<std::string> eventOptions(const GameState& state,
                                                   const OffTurnEvent& event,
                                                   int) const override {
                if (!state.hirokoCardsPassed && event.kind == OffTurnEventKind::Discard &&
                    state.firstSecondRowTile == event.tile) {
                    return {"hiroko:cards"};
                }
                return {};
            }
            void resolveEvent(GameState& state, const OffTurnEvent&, int,
                              const std::string&) const override {
                GameState before = state;
                for (int source = 0; source < 4; ++source) {
                    int target = (source + 3) % 4;
                    state.activeCards[target] = before.activeCards[source];
                    state.borrowedCards[target] = before.borrowedCards[source];
                    state.kasumiSuit[target] = before.kasumiSuit[source];
                    state.mairuFaceDown[target] = before.mairuFaceDown[source];
                    state.mairuExtraTurns[target] = before.mairuExtraTurns[source];
                    state.komakiRevealed[target] = before.komakiRevealed[source];
                    state.miharuSuit[target] = before.miharuSuit[source];
                    state.miharuFirstDiscardChoice[target] = before.miharuFirstDiscardChoice[source];
                    state.mayaLeftHandActive[target] = before.mayaLeftHandActive[source];
                    state.himekoMinimumHan[target] = before.himekoMinimumHan[source];
                    state.duelDecided[target] = before.duelDecided[source];
                }
                if (before.duel) {
                    int newInitiator = (before.duel->initiator + 3) % 4;
                    state.duel = newInitiator == before.duel->rival
                                     ? std::nullopt
                                     : std::optional<DuelState>{DuelState{newInitiator,
                                                                          before.duel->rival}};
                }
                for (int player = 0; player < 4; ++player) {
                    if (state.komakiRevealed[player] &&
                        effectiveCard(state, player) == jindaiKomakiCard) {
                        for (int viewer = 0; viewer < 4; ++viewer) {
                            revealHandTo(state, player, viewer);
                        }
                    }
                }
                state.hirokoCardsPassed = true;
            }
        };
        void revealToTable(GameState& state, TileId tile) {
            for (int viewer = 0; viewer < 4; ++viewer) {
                revealTileTo(state, tile, viewer);
            }
        }
        class AwaiTiming final : public TimingPolicy {
        public:
            std::optional<CardId> sourceCard() const override {
                return oohoshiAwaiCard;
            }
            std::vector<std::string> options(const GameState& state, TimingPoint point,
                                             int player) const override {
                if (player != state.currentPlayer ||
                    (point != TimingPoint::BeforeDraw &&
                     point != TimingPoint::BeforeReplacementDraw)) {
                    return {};
                }
                const std::vector<TileId>& revealed = state.awaiRevealed[player];
                if (!revealed.empty()) {
                    std::vector<std::string> result;
                    for (size_t position = 0; position < revealed.size(); ++position) {
                        TileId tile = revealed[position];
                        result.push_back("awai:take:" + std::to_string(tile));
                        if (state.awaiSwappedPositions[player] & (1u << position)) {
                            continue;
                        }
                        for (size_t slot = 0; slot < state.wall.zoneSize(WallZone::Indicator);
                             ++slot) {
                            if (state.awaiSwappedIndicators[player] & (1u << slot)) {
                                continue;
                            }
                            result.push_back("awai:swap:" + std::to_string(tile) +
                                             ":" + std::to_string(slot));
                        }
                    }
                    return result;
                }
                if (!state.pendingDrawSource && !state.awaiPendingDraw[player] &&
                    !state.wall.empty() &&
                    (point == TimingPoint::BeforeReplacementDraw ||
                     state.players[player].ippatsu)) {
                    return {"awai:reveal"};
                }
                return {};
            }
            bool proposesTileSwap(const GameState&, TimingPoint, int,
                                  const std::string& option) const override {
                return option.rfind("awai:swap:", 0) == 0;
            }
            void resolve(GameState& state, TimingPoint, int player,
                         const std::string& option) const override {
                std::vector<TileId>& revealed = state.awaiRevealed[player];
                if (option == "awai:reveal") {
                    size_t count = std::min<size_t>(3, state.wall.live().size());
                    revealed = state.wall.takeLiveStart(count);
                    state.awaiSwappedPositions[player] = 0;
                    state.awaiSwappedIndicators[player] = 0;
                    for (TileId tile : revealed) {
                        state.setAside.push_back({tile, player, true});
                        revealToTable(state, tile);
                    }
                    return;
                }
                size_t separator = option.find(':', 10);
                bool swap = option.rfind("awai:swap:", 0) == 0;
                TileId tile = static_cast<TileId>(std::stoul(option.substr(
                    10, swap ? separator - 10 : std::string::npos)));
                std::vector<TileId>::iterator held =
                    std::find(revealed.begin(), revealed.end(), tile);
                if (held == revealed.end()) {
                    throw std::logic_error("Awai revealed tile moved");
                }
                auto location = [&](TileId target) {
                    for (size_t index = 0; index < state.setAside.size(); ++index) {
                        if (state.setAside[index].tile == target) {
                            return TileLocation{TileZone::SetAside, index, -1};
                        }
                    }
                    throw std::logic_error("Awai set-aside tile missing");
                };
                if (swap) {
                    size_t slot = std::stoul(option.substr(separator + 1));
                    TileId incoming = state.wall.indicator(slot);
                    size_t position = static_cast<size_t>(held - revealed.begin());
                    swapTiles(state, location(tile), {TileZone::Indicator, slot});
                    state.awaiRevealed[player][position] = incoming;
                    state.awaiSwappedPositions[player] |=
                        static_cast<std::uint8_t>(1u << position);
                    state.awaiSwappedIndicators[player] |=
                        static_cast<std::uint8_t>(1u << slot);
                    revealToTable(state, incoming);
                    return;
                }
                if (option.rfind("awai:take:", 0) != 0) {
                    throw std::logic_error("Invalid Awai choice");
                }
                std::vector<TileLocation> returned;
                for (TileId other : revealed) {
                    if (other != tile) {
                        returned.push_back(location(other));
                    }
                }
                if (!returned.empty()) {
                    returnTilesToLiveEnd(state, returned);
                }
                state.pendingDrawSource =
                    PendingDrawSource{location(tile), state.pendingReplacement};
                state.awaiPendingDraw[player] = true;
                state.awaiRevealed[player].clear();
                state.awaiSwappedPositions[player] = 0;
                state.awaiSwappedIndicators[player] = 0;
            }
        };
        class RyuukaTiming final : public TimingPolicy {
        public:
            std::optional<CardId> sourceCard() const override {
                return shimizudaniRyuukaCard;
            }
            std::vector<std::string> options(const GameState& state, TimingPoint point,
                                             int player) const override {
                if (player != state.currentPlayer) {
                    return {};
                }
                if (point == TimingPoint::BeforeDiscard &&
                    !state.ryuukaPrepared[player] &&
                    state.players[player].discardHistory.empty() &&
                    state.wall.live().size() >= 10) {
                    return {"ryuuka:declare"};
                }
                if ((point == TimingPoint::BeforeDraw ||
                     point == TimingPoint::BeforeReplacementDraw) &&
                    state.ryuukaPrepared[player] &&
                    !state.ryuukaReserve[player].empty() &&
                    !state.pendingDrawSource) {
                    std::vector<std::string> result;
                    for (TileId tile : state.ryuukaReserve[player]) {
                        result.push_back("ryuuka:draw:" + std::to_string(tile));
                    }
                    return result;
                }
                return {};
            }
            void resolve(GameState& state, TimingPoint, int player,
                         const std::string& option) const override {
                if (option.rfind("ryuuka:declare:", 0) == 0) {
                    std::string names = option.substr(15);
                    std::vector<std::string> declared;
                    size_t start = 0;
                    while (start <= names.size()) {
                        size_t end = names.find(';', start);
                        std::string name = names.substr(start, end - start);
                        if (name.empty() || name == "dora" || name == "ura dora" ||
                            std::find(declared.begin(), declared.end(), name) !=
                                declared.end()) {
                            throw std::invalid_argument("Invalid Ryuuka yaku declaration");
                        }
                        declared.push_back(name);
                        if (end == std::string::npos) {
                            break;
                        }
                        start = end + 1;
                    }
                    std::vector<TileId> tiles = state.wall.takeLiveStart(10);
                    for (TileId tile : tiles) {
                        state.setAside.push_back({tile, player, true});
                        revealToTable(state, tile);
                    }
                    state.ryuukaPrepared[player] = true;
                    state.ryuukaReserve[player] = std::move(tiles);
                    state.ryuukaDeclaredYaku[player] = std::move(declared);
                    return;
                }
                if (option.rfind("ryuuka:draw:", 0) != 0) {
                    throw std::logic_error("Invalid Ryuuka choice");
                }
                TileId tile = static_cast<TileId>(std::stoul(option.substr(12)));
                for (size_t index = 0; index < state.setAside.size(); ++index) {
                    if (state.setAside[index].tile == tile &&
                        state.setAside[index].owner == player) {
                        state.pendingDrawSource = PendingDrawSource{
                            TileLocation{TileZone::SetAside, index, -1},
                            state.pendingReplacement};
                        return;
                    }
                }
                throw std::logic_error("Ryuuka reserved tile moved");
            }
        };
        void installPondCardTiming(const GameState& state,
                                   std::vector<std::shared_ptr<const TimingPolicy>>& timing) {
            if (state.mode == GameMode::Saki) {
                auto active = [&](CardId card) {
                    for (int player = 0; player < 4; ++player) {
                        if (effectiveCard(state, player) == card) {
                            return true;
                        }
                    }
                    return false;
                };
                bool hasAwai = std::any_of(timing.begin(), timing.end(),
                    [](const std::shared_ptr<const TimingPolicy>& policy) {
                        return dynamic_cast<const AwaiTiming*>(policy.get()) != nullptr;
                    });
                if (active(oohoshiAwaiCard) && !hasAwai) {
                    timing.push_back(std::make_shared<AwaiTiming>());
                }
                bool hasRyuuka = std::any_of(timing.begin(), timing.end(),
                    [](const std::shared_ptr<const TimingPolicy>& policy) {
                        return dynamic_cast<const RyuukaTiming*>(policy.get()) != nullptr;
                    });
                if (active(shimizudaniRyuukaCard) && !hasRyuuka) {
                    timing.push_back(std::make_shared<RyuukaTiming>());
                }
                bool hasTakami = std::any_of(timing.begin(), timing.end(),
                    [](const auto& policy) {
                        return dynamic_cast<const TakamiTiming*>(policy.get()) != nullptr;
                    });
                bool hasAko = std::any_of(timing.begin(), timing.end(),
                    [](const auto& policy) {
                        return dynamic_cast<const AkoTiming*>(policy.get()) != nullptr;
                    });
                bool hasHajime = std::any_of(timing.begin(), timing.end(),
                    [](const auto& policy) {
                        return dynamic_cast<const HajimeTiming*>(policy.get()) != nullptr;
                    });
                if (active(shibuyaTakamiCard) && !hasTakami) {
                    timing.push_back(std::make_shared<TakamiTiming>());
                }
                bool hasKoromo = std::any_of(timing.begin(), timing.end(),
                    [](const std::shared_ptr<const TimingPolicy>& policy) {
                        return dynamic_cast<const KoromoTiming*>(policy.get()) != nullptr;
                    });
                if (active(amaeKoromoCard) && !hasKoromo) {
                    timing.push_back(std::make_shared<KoromoTiming>());
                }
                if (active(atarashiAkoCard) && !hasAko) {
                    timing.push_back(std::make_shared<AkoTiming>());
                }
                if (active(kunihiroHajimeCard) && !hasHajime) {
                    timing.push_back(std::make_shared<HajimeTiming>());
                }
                bool hasArata = std::any_of(timing.begin(), timing.end(),
                    [](const std::shared_ptr<const TimingPolicy>& policy) {
                        return dynamic_cast<const ArataTiming*>(policy.get()) != nullptr;
                    });
                if (active(sagimoriArataCard) && !hasArata) {
                    timing.push_back(std::make_shared<ArataTiming>());
                }
                bool hasChoe = std::any_of(timing.begin(), timing.end(),
                    [](const std::shared_ptr<const TimingPolicy>& policy) {
                        return dynamic_cast<const ChoeTiming*>(policy.get()) != nullptr;
                    });
                bool hasSumire = std::any_of(timing.begin(), timing.end(),
                    [](const std::shared_ptr<const TimingPolicy>& policy) {
                        return dynamic_cast<const SumireTiming*>(policy.get()) != nullptr;
                    });
                if (active(choeMyeonghwaCard) && !hasChoe) {
                    timing.push_back(std::make_shared<ChoeTiming>());
                }
                if (active(hiroseSumireCard) && !hasSumire) {
                    timing.push_back(std::make_shared<SumireTiming>());
                }
                bool hasYae = std::any_of(timing.begin(), timing.end(),
                    [](const std::shared_ptr<const TimingPolicy>& policy) {
                        return dynamic_cast<const YaeTiming*>(policy.get()) != nullptr;
                    });
                if (active(yaeKobashiriCard) && !hasYae) {
                    timing.push_back(std::make_shared<YaeTiming>());
                }
                bool hasSawaya = std::any_of(timing.begin(), timing.end(),
                    [](const std::shared_ptr<const TimingPolicy>& policy) {
                        return dynamic_cast<const SawayaTiming*>(policy.get()) != nullptr;
                    });
                if (active(shishiharaSawayaCard) && !hasSawaya) {
                    timing.push_back(std::make_shared<SawayaTiming>());
                }
                bool hasMihoko = std::any_of(timing.begin(), timing.end(),
                    [](const std::shared_ptr<const TimingPolicy>& policy) {
                        return dynamic_cast<const MihokoTiming*>(policy.get()) != nullptr;
                    });
                if (active(fukujiMihokoCard) && !hasMihoko) {
                    timing.push_back(std::make_shared<MihokoTiming>());
                }
                bool hasMihokoHands = std::any_of(timing.begin(), timing.end(),
                    [](const std::shared_ptr<const TimingPolicy>& policy) {
                        return dynamic_cast<const MihokoHandsTiming*>(policy.get()) != nullptr;
                    });
                if (active(fukujiMihokoCard) && !hasMihokoHands) {
                    timing.push_back(std::make_shared<MihokoHandsTiming>());
                }
                bool hasSatoha = std::any_of(timing.begin(), timing.end(),
                    [](const std::shared_ptr<const TimingPolicy>& policy) {
                        return dynamic_cast<const SatohaTiming*>(policy.get()) != nullptr;
                    });
                if (active(tsujigaitoSatohaCard) && !hasSatoha) {
                    timing.push_back(std::make_shared<SatohaTiming>());
                }
                bool hasKinue = std::any_of(timing.begin(), timing.end(),
                    [](const std::shared_ptr<const TimingPolicy>& policy) {
                        return dynamic_cast<const KinueTiming*>(policy.get()) != nullptr;
                    });
                if (active(atagoKinueCard) && !hasKinue) {
                    timing.push_back(std::make_shared<KinueTiming>());
                }
                bool hasShiromi = std::any_of(timing.begin(), timing.end(),
                    [](const std::shared_ptr<const TimingPolicy>& policy) {
                        return dynamic_cast<const ShiromiTiming*>(policy.get()) != nullptr;
                    });
                if (active(kosegawaShiromiCard) && !hasShiromi) {
                    timing.push_back(std::make_shared<ShiromiTiming>());
                }
                bool hasYumi = std::any_of(timing.begin(), timing.end(),
                    [](const std::shared_ptr<const TimingPolicy>& policy) {
                        return dynamic_cast<const YumiTiming*>(policy.get()) != nullptr;
                    });
                bool hasFujita = std::any_of(timing.begin(), timing.end(),
                    [](const std::shared_ptr<const TimingPolicy>& policy) {
                        return dynamic_cast<const FujitaTiming*>(policy.get()) != nullptr;
                    });
                if (active(kajikiYumiCard) && !hasYumi) {
                    timing.push_back(std::make_shared<YumiTiming>());
                }
                bool hasMatano = std::any_of(timing.begin(), timing.end(),
                    [](const std::shared_ptr<const TimingPolicy>& policy) {
                        return dynamic_cast<const MatanoTiming*>(policy.get()) != nullptr;
                    });
                if (active(matanoSeikoCard) && !hasMatano) {
                    timing.push_back(std::make_shared<MatanoTiming>());
                }
                bool hasNanpo = std::any_of(timing.begin(), timing.end(),
                    [](const std::shared_ptr<const TimingPolicy>& policy) {
                        return dynamic_cast<const NanpoTiming*>(policy.get()) != nullptr;
                    });
                if (active(nanpoKazueCard) && !hasNanpo) {
                    timing.push_back(std::make_shared<NanpoTiming>());
                }
                if (active(fujitaYasukoCard) && !hasFujita) {
                    timing.push_back(std::make_shared<FujitaTiming>());
                }
                bool hasHitomi = std::any_of(timing.begin(), timing.end(),
                    [](const std::shared_ptr<const TimingPolicy>& policy) {
                        return dynamic_cast<const HitomiTiming*>(policy.get()) != nullptr;
                    });
                if (active(ezakiHitomiCard) && !hasHitomi) {
                    timing.push_back(std::make_shared<HitomiTiming>());
                }
                bool hasKasumi = std::any_of(timing.begin(), timing.end(),
                    [](const auto& policy) {
                        return dynamic_cast<const KasumiTiming*>(policy.get()) != nullptr;
                    });
                bool hasMairu = std::any_of(timing.begin(), timing.end(),
                    [](const auto& policy) {
                        return dynamic_cast<const MairuTiming*>(policy.get()) != nullptr;
                    });
                if (active(iwatoKasumiCard) && !hasKasumi) {
                    timing.push_back(std::make_shared<KasumiTiming>());
                }
                bool hasHao = std::any_of(timing.begin(), timing.end(),
                    [](const std::shared_ptr<const TimingPolicy>& policy) {
                        return dynamic_cast<const HaoTiming*>(policy.get()) != nullptr;
                    });
                if (active(haoHuiyuCard) && !hasHao) {
                    timing.push_back(std::make_shared<HaoTiming>());
                }
                if (active(shirouzuMairuCard) && !hasMairu) {
                    timing.push_back(std::make_shared<MairuTiming>());
                }
                bool hasKomaki = std::any_of(timing.begin(), timing.end(),
                    [](const auto& policy) {
                        return dynamic_cast<const KomakiTiming*>(policy.get()) != nullptr;
                    });
                if (active(jindaiKomakiCard) && !hasKomaki) {
                    timing.push_back(std::make_shared<KomakiTiming>());
                }
                bool hasMiharu = std::any_of(timing.begin(), timing.end(),
                    [](const std::shared_ptr<const TimingPolicy>& policy) {
                        return dynamic_cast<const MiharuTiming*>(policy.get()) != nullptr;
                    });
                if (active(yoshitomeMiharuCard) && !hasMiharu) {
                    timing.push_back(std::make_shared<MiharuTiming>());
                }
                bool hasHiroko = std::any_of(timing.begin(), timing.end(),
                    [](const std::shared_ptr<const TimingPolicy>& policy) {
                        return dynamic_cast<const MurohashiHirokoTiming*>(policy.get()) != nullptr;
                    });
                if (murohashiHirokoEnabled && active(murohashiHirokoCard) &&
                    !hasHiroko) {
                    timing.push_back(std::make_shared<MurohashiHirokoTiming>());
                }
            }
        }
    } // namespace

    bool cardSuppressed(const GameState& state, int player) {
        if (player < 0 || player >= 4) {
            throw std::invalid_argument("Invalid suppression target");
        }
        if (state.mode != GameMode::Saki || !effectiveCard(state, player)) {
            return false;
        }
        if (state.duel && state.duel->rival == player) {
            return true;
        }
        for (int sae = 0; sae < 4; ++sae) {
            if (sae != player && state.players[sae].riichi &&
                effectiveCard(state, sae) == usuzawaSaeCard &&
                (!state.duel || state.duel->rival != sae)) {
                return true;
            }
        }
        return false;
    }
    namespace {
        bool saeRestricts(const GameState& state, int player) {
            if (state.mode != GameMode::Saki || state.players[player].riichi) {
                return false;
            }
            for (int sae = 0; sae < 4; ++sae) {
                if (sae == player || state.saeTarget[sae] != player ||
                    effectiveCard(state, sae) != usuzawaSaeCard ||
                    (state.duel && state.duel->rival == sae)) {
                    continue;
                }
                if (state.players[sae].riichi ||
                    (state.reaction && state.reaction->pendingRiichi &&
                     state.reaction->discarder == sae)) {
                    return true;
                }
            }
            return false;
        }
        bool makoRequiresTenpaiDeclaration(const GameState& state, int player) {
            if (state.makoTenpaiDeclared[player] || state.players[player].riichi) {
                return false;
            }
            for (int mako = 0; mako < 4; ++mako) {
                if (mako != player && cardAvailable(state, mako, someyaMakoCard)) {
                    return true;
                }
            }
            return false;
        }
    }

    bool HandRules::canOwnMeld(const GameState& state, int owner, const Meld& meld) const {
        if (owner < 0 || owner >= 4) {
            return false;
        }
        bool kurumi = state.mode == GameMode::Saki &&
                      effectiveCard(state, owner) == kakuraKurumiCard;
        bool shino = state.mode == GameMode::Saki &&
                     effectiveCard(state, owner) == shiratsukiShinoCard;
        bool kaori = state.mode == GameMode::Saki &&
                      effectiveCard(state, owner) == senooKaoriCard;
        bool saki = state.mode == GameMode::Saki &&
                    effectiveCard(state, owner) == miyanagaSakiCard;
        SequenceRule sequenceRule = SequenceRule::Ordinary;
        if (kaori) {
            sequenceRule = SequenceRule::Honor;
        } else if (state.mode == GameMode::Saki &&
                   effectiveCard(state, owner) == maseYuukoCard) {
            sequenceRule = SequenceRule::Wrapping;
        } else if (state.mode == GameMode::Saki &&
                   effectiveCard(state, owner) == eguchiSeraCard) {
            sequenceRule = SequenceRule::Arithmetic;
        }
        if (meld.kind != MeldKind::Sequence && meld.kind != MeldKind::Triplet &&
            meld.kind != MeldKind::Quad &&
            !(meld.kind == MeldKind::Pair && kurumi) &&
            !(meld.kind == MeldKind::SequenceQuad && shino)) {
            return false;
        }
        try {
            validateOrdinaryHand({}, {meld}, sequenceRule, saki);
            return true;
        } catch (const std::exception&) {
            return false;
        }
    }
    void requestExtraTurn(GameState& state, int player,
                          std::optional<TileLocation> source) {
        if (state.mode != GameMode::Saki) {
            throw std::invalid_argument("Extra turns require Saki mode");
        }
        if (player < 0 || player >= 4 || !state.choice ||
            state.extraTurnCooldown[player]) {
            throw std::invalid_argument("Extra turn unavailable");
        }
        bool afterOwnDiscard = state.choice->point == TimingPoint::AfterReaction &&
                               state.choice->resumePhase == Phase::Draw &&
                               state.turnAdvanceDiscarder == player;
        bool beforeOwnDiscard = state.currentPlayer == player &&
                                state.choice->resumePhase == Phase::Discard &&
                                (state.choice->point == TimingPoint::BeforeDiscard ||
                                 state.choice->point == TimingPoint::AfterReaction);
        if (!afterOwnDiscard && !beforeOwnDiscard) {
            throw std::invalid_argument("Extra turn must follow the active player's discard");
        }
        if (state.pendingExtraTurnPlayer && *state.pendingExtraTurnPlayer != player) {
            throw std::invalid_argument("Another extra turn is pending");
        }
        if (state.pendingTurnInterruption) {
            throw std::invalid_argument("An off-turn interruption is pending");
        }
        if (source) {
            if (state.pendingExtraTurnSource) {
                throw std::invalid_argument("Extra turn source already selected");
            }
            GameState probe = state;
            takeDrawSource(probe, *source, player);
            state.pendingExtraTurnSource = source;
        } else if (afterOwnDiscard && state.wall.empty() &&
                   !state.pendingExtraTurnSource) {
            throw std::invalid_argument("Extra turn has no draw source");
        }
        state.pendingExtraTurnPlayer = player;
    }
    void requestTurnInterruption(GameState& state, int player) {
        if (state.mode != GameMode::Saki || player < 0 || player >= 4 ||
            !state.choice || state.choice->point != TimingPoint::OffTurnEvent ||
            !state.offTurnEvent || state.offTurnEvent->kind != OffTurnEventKind::Discard ||
            !state.offTurnEvent->tile || player == state.offTurnEvent->actor ||
            !state.reaction || state.reaction->kind != ReactionKind::Discard ||
            state.reaction->discarder != state.offTurnEvent->actor ||
            state.pendingTurnInterruption || state.pendingExtraTurnPlayer) {
            throw std::invalid_argument("Off-turn interruption unavailable");
        }
        state.pendingTurnInterruption =
            PendingTurnInterruption{player, state.offTurnEvent->actor};
    }

    Game::Game(std::uint32_t seed, std::vector<std::shared_ptr<const ActionPolicy>> policies,
               std::shared_ptr<const ReactionPolicy> reactions,
               std::shared_ptr<const HandRules> handRules,
               std::shared_ptr<const ScoringPolicy> scoring,
               std::vector<std::shared_ptr<const TimingPolicy>> timing,
               GameMode mode, int dealer)
        : state_(seed), reactions_(std::move(reactions)), handRules_(std::move(handRules)),
          scoring_(std::move(scoring)), policies_(std::move(policies)),
          timing_(std::move(timing)) {
        state_.mode = mode;
        if (dealer < 0 || dealer >= 4) {
            throw std::invalid_argument("Invalid dealer");
        }
        state_.dealer = dealer;
        state_.currentPlayer = dealer;
        installPondCardTiming(state_, timing_);
        if (!reactions_ || !handRules_) {
            throw std::invalid_argument("Null reaction or hand rules");
        }
        if (!scoring_) {
            scoring_ = std::make_shared<ScoringPolicy>(ScoringRules{}, handRules_);
        }
        validateModeConfiguration();
        for (const std::shared_ptr<const ActionPolicy>& policy : policies_) {
            if (!policy) {
                throw std::invalid_argument("Null action policy");
            }
        }
        for (const std::shared_ptr<const TimingPolicy>& policy : timing_) {
            if (!policy) {
                throw std::invalid_argument("Null timing policy");
            }
        }
        for (int i = 0; i < 4; ++i) {
            state_.players[i].name = "Player " + std::to_string(i + 1);
        }
        if (state_.wall.physicalDeal()) {
            for (int pass = 0; pass < 3; ++pass) {
                for (int offset = 0; offset < 4; ++offset) {
                    Player& player = state_.players[(dealer + offset) % 4];
                    for (int tile = 0; tile < 4; ++tile) {
                        player.hand.concealed.push_back(state_.wall.draw());
                    }
                }
            }
            for (int offset = 0; offset < 4; ++offset) {
                state_.players[(dealer + offset) % 4].hand.concealed.push_back(
                    state_.wall.draw());
            }
        } else {
            for (int n = 0; n < 13; ++n) {
                for (Player& player : state_.players) {
                    player.hand.concealed.push_back(state_.wall.draw());
                }
            }
        }
        rebuildFuritenTiles(state_);
        refreshMeldLegality(state_);
        refreshCardVisibility(state_);
        validateIntegrity(state_);
        startCheckpoint(state_, TimingPoint::BeforeDraw);
    }
    Game::Game(std::uint32_t seed, GameMode mode)
        : Game(seed, {}, std::make_shared<ReactionPolicy>(),
               std::make_shared<HandRules>(), nullptr, {}, mode, 0) {
    }
    Game::Game(std::uint32_t seed, GameMode mode, int dealer)
        : Game(seed, {}, std::make_shared<ReactionPolicy>(),
               std::make_shared<HandRules>(), nullptr, {}, mode, dealer) {
    }
    Game::Game(GameState state, std::vector<std::shared_ptr<const ActionPolicy>> policies,
               std::shared_ptr<const ReactionPolicy> reactions,
               std::shared_ptr<const HandRules> handRules,
               std::shared_ptr<const ScoringPolicy> scoring,
               std::vector<std::shared_ptr<const TimingPolicy>> timing)
        : state_(std::move(state)), reactions_(std::move(reactions)),
          handRules_(std::move(handRules)), scoring_(std::move(scoring)),
          policies_(std::move(policies)), timing_(std::move(timing)) {
        installPondCardTiming(state_, timing_);
        if (!reactions_ || !handRules_) {
            throw std::invalid_argument("Null reaction or hand rules");
        }
        if (!scoring_) {
            scoring_ = std::make_shared<ScoringPolicy>(ScoringRules{}, handRules_);
        }
        validateModeConfiguration();
        for (const std::shared_ptr<const ActionPolicy>& policy : policies_) {
            if (!policy) {
                throw std::invalid_argument("Null action policy");
            }
        }
        for (const std::shared_ptr<const TimingPolicy>& policy : timing_) {
            if (!policy) {
                throw std::invalid_argument("Null timing policy");
            }
        }
        rebuildFuritenTiles(state_);
        refreshMeldLegality(state_);
        refreshCardVisibility(state_);
        validateIntegrity(state_);
        if (state_.choice && state_.choice->policy > timing_.size()) {
            throw std::invalid_argument("Pending choice has no timing policy");
        }
        if (state_.phase == Phase::Draw) {
            startCheckpoint(state_, state_.pendingReplacement
                                        ? TimingPoint::BeforeReplacementDraw
                                        : TimingPoint::BeforeDraw);
        } else if (state_.phase == Phase::Discard) {
            startCheckpoint(state_, TimingPoint::BeforeDiscard);
        }
    }
    void Game::startCheckpoint(GameState& state, TimingPoint point) const {
        if ((timing_.empty() && state.mode != GameMode::Saki) ||
            state.phase == Phase::Ended) {
            return;
        }
        if (state.choice) {
            throw std::logic_error("Choice window already open");
        }
        if (point == TimingPoint::BeforeDiscard && state.mode == GameMode::Saki &&
            cardAvailable(state, state.currentPlayer, sueharaKyoukoCard) &&
            !state.sueharaWallRotated[state.currentPlayer] &&
            state.players[state.currentPlayer].discardHistory.empty()) {
            if (std::none_of(state.sueharaWallRotated.begin(),
                             state.sueharaWallRotated.end(),
                             [](bool rotated) { return rotated; })) {
                state.wall.rotateDeadEndToReplacementFront();
            }
            state.sueharaWallRotated[state.currentPlayer] = true;
        }
        if (point == TimingPoint::BeforeDiscard && state.mode == GameMode::Saki &&
            !state.hirokoHaipaiPassed && state.currentPlayer == state.dealer &&
            state.players[state.dealer].discardHistory.empty()) {
            bool hirokoActive = false;
            for (int player = 0; player < 4; ++player) {
                hirokoActive |= cardAvailable(state, player, murohashiHirokoCard);
            }
            if (hirokoActive) {
                std::array<Hand, 4> hands;
                for (int player = 0; player < 4; ++player) {
                    hands[player] = state.players[player].hand;
                }
                for (int player = 0; player < 4; ++player) {
                    state.players[(player + 1) % 4].hand = std::move(hands[player]);
                }
                state.currentPlayer = (state.dealer + 1) % 4;
                state.hirokoHaipaiPassed = true;
            }
        }
        int anchor = point == TimingPoint::AfterDiscard
                         ? (state.currentPlayer + 1) % 4
                     : point == TimingPoint::OffTurnEvent && state.offTurnEvent
                         ? state.offTurnEvent->actor
                         : state.currentPlayer;
        state.choice = ChoiceWindow{point, state.phase, anchor, 0, -1, 0, {}};
        state.phase = Phase::Choice;
        advanceChoice(state);
    }
    void Game::advanceChoice(GameState& state) const {
        ChoiceWindow& window = *state.choice;
        if (window.player >= 0 && window.policy < timing_.size() &&
            dynamic_cast<const AwaiTiming*>(timing_[window.policy].get()) != nullptr &&
            !state.awaiRevealed[window.player].empty()) {
            --window.nextSlot;
        }
        if (state.nanpoReturn && window.player == state.nanpoReturn->player &&
            window.policy < timing_.size() &&
            dynamic_cast<const NanpoTiming*>(timing_[window.policy].get()) != nullptr) {
            --window.nextSlot;
        }
        size_t seats = 4;
        size_t policiesPerSeat = timing_.size() + (state.mode == GameMode::Saki ? 1 : 0);
        while (window.nextSlot < seats * policiesPerSeat) {
            size_t slot = window.nextSlot++;
            int player = (window.anchor + static_cast<int>(slot / policiesPerSeat)) % 4;
            if (state.retired[player]) {
                continue;
            }
            size_t policy = slot % policiesPerSeat;
            std::vector<std::string> options;
            if (policy == timing_.size()) {
                if (window.point == TimingPoint::BeforeDiscard &&
                    player == state.currentPlayer &&
                    cardAvailable(state, player, meganDavinCard) &&
                    !state.duelDecided[player] &&
                    state.players[player].discardHistory.empty()) {
                    for (int rival = 0; rival < 4; ++rival) {
                        if (rival != player && !state.retired[rival]) {
                            options.push_back("duel:" + std::to_string(rival));
                        }
                    }
                } else if (window.point == TimingPoint::BeforeDiscard &&
                           player == state.currentPlayer &&
                           state.junIppatsuChoicePending &&
                           cardAvailable(state, player, inoueJunCard)) {
                    bool blocked = false;
                    for (int owner = 0; owner < 4; ++owner) {
                        blocked |= owner != player &&
                                   cardAvailable(state, owner, haramuraNodokaCard);
                    }
                    if (!blocked) {
                        options.push_back("jun:face-down");
                    }
                } else if (window.point == TimingPoint::BeforeDiscard &&
                           player == state.currentPlayer &&
                           cardAvailable(state, player, funakuboHirokoCard) &&
                           (state.players[player].discardHistory.size() == 0 ||
                            state.players[player].discardHistory.size() == 6)) {
                    int milestone = state.players[player].discardHistory.empty() ? 0 : 1;
                    if (!state.funakuboUsed[player][milestone]) {
                        for (int first = 0; first < 4; ++first) {
                            if (state.retired[first] || state.players[first].riichi ||
                                std::count_if(state.players[first].hand.concealed.begin(),
                                              state.players[first].hand.concealed.end(),
                                              [](TileId tile) {
                                                  return tile != flowerTileId;
                                              }) < 3) {
                                continue;
                            }
                            for (int second = first + 1; second < 4; ++second) {
                                if (!state.retired[second] &&
                                    !state.players[second].riichi &&
                                    std::count_if(state.players[second].hand.concealed.begin(),
                                                  state.players[second].hand.concealed.end(),
                                                  [](TileId tile) {
                                                      return tile != flowerTileId;
                                                  }) >= 3) {
                                    options.push_back("funakubo:" +
                                                      std::to_string(first) + ":" +
                                                      std::to_string(second));
                                }
                            }
                        }
                    }
                }
            } else if (!timing_[policy]->sourceCard() ||
                       ((murohashiHirokoEnabled ||
                         timing_[policy]->sourceCard() != murohashiHirokoCard) &&
                        effectiveCard(state, player) == timing_[policy]->sourceCard() &&
                        !cardSuppressed(state, player))) {
                options = window.point == TimingPoint::OffTurnEvent
                              ? timing_[policy]->eventOptions(state, *state.offTurnEvent, player)
                              : timing_[policy]->options(state, window.point, player);
            }
            if (options.empty()) {
                continue;
            }
            if (std::any_of(options.begin(), options.end(), [](const std::string& option) {
                    return option.empty();
                }) || std::set<std::string>(options.begin(), options.end()).size() != options.size()) {
                throw std::logic_error("Invalid timing options");
            }
            window.player = player;
            window.policy = policy;
            window.options = std::move(options);
            return;
        }
        TimingPoint point = window.point;
        Phase resume = window.resumePhase;
        state.choice.reset();
        state.phase = resume;
        if (point == TimingPoint::OffTurnEvent) {
            state.offTurnEvent.reset();
            advanceOffTurnEvents(state);
        } else if (point == TimingPoint::AfterDiscard && state.reaction) {
            int actor = state.reaction->discarder;
            TileId tile = state.reaction->tile;
            Action action = state.history.empty() ? Action::Discard
                                                  : state.history.back().command.action;
            bool faceDown = !state.players[actor].pond.back().faceUp;
            std::vector<OffTurnEvent> events = {
                {OffTurnEventKind::Discard, actor, std::nullopt, tile, action, faceDown}};
            if (state.reaction->pendingRiichi) {
                events.push_back({OffTurnEventKind::RiichiDeclared, actor, std::nullopt,
                                  tile, Action::Riichi, faceDown});
            }
            dispatchOffTurnEvents(state, std::move(events));
        } else if (point == TimingPoint::AfterReaction) {
            if (state.turnAdvanceDiscarder) {
                finishTurnAdvance(state);
            } else if (resume == Phase::Draw) {
                startCheckpoint(state, state.pendingReplacement
                                           ? TimingPoint::BeforeReplacementDraw
                                           : TimingPoint::BeforeDraw);
            } else if (resume == Phase::Discard) {
                startCheckpoint(state, TimingPoint::BeforeDiscard);
            }
        }
    }
    void Game::finishFunakubo(GameState& state, bool exchange) const {
        if (!state.funakubo) {
            throw std::logic_error("No Funakubo exchange is pending");
        }
        FunakuboWindow window = *state.funakubo;
        state.funakubo.reset();
        state.choice = window.resumeChoice;
        state.phase = Phase::Choice;
        if (exchange) {
            if (!window.selections[window.first] ||
                !window.selections[window.second]) {
                throw std::logic_error("Funakubo tile choices are incomplete");
            }
            std::vector<TileExchange> exchanges;
            for (int index = 0; index < 3; ++index) {
                auto location = [&](int player, TileId tile) {
                    const std::vector<TileId>& hand =
                        state.players[player].hand.concealed;
                    std::vector<TileId>::const_iterator found =
                        std::find(hand.begin(), hand.end(), tile);
                    if (found == hand.end()) {
                        throw std::logic_error("Funakubo selected tile moved");
                    }
                    return TileLocation{TileZone::ConcealedHand,
                                        static_cast<size_t>(found - hand.begin()), player};
                };
                exchanges.push_back({location(window.first,
                                             (*window.selections[window.first])[index]),
                                     location(window.second,
                                             (*window.selections[window.second])[index])});
            }
            swapTilesBatch(state, exchanges);
            refreshMeldLegality(state);
        }
        advanceChoice(state);
    }
    void Game::dispatchOffTurnEvents(GameState& state,
                                     std::vector<OffTurnEvent> events,
                                     std::optional<TimingPoint> resumePoint) const {
        if (state.mode != GameMode::Saki || timing_.empty()) {
            for (const OffTurnEvent& event : events) {
                addTeruHonbaForEvent(state, event);
            }
            if (state.endAfterOffTurnEvents) {
                EndReason reason = *state.endAfterOffTurnEvents;
                state.endAfterOffTurnEvents.reset();
                settleDraw(state, reason);
            } else if (resumePoint) {
                startCheckpoint(state, *resumePoint);
            }
            return;
        }
        if (!state.pendingOffTurnEvents.empty() || state.offTurnEvent ||
            state.afterOffTurnEvents) {
            throw std::logic_error("Off-turn event dispatch already active");
        }
        state.pendingOffTurnEvents = std::move(events);
        state.afterOffTurnEvents = resumePoint;
        advanceOffTurnEvents(state);
    }
    void Game::advanceOffTurnEvents(GameState& state) const {
        if (state.pendingOffTurnEvents.empty()) {
            state.offTurnEvent.reset();
            std::optional<TimingPoint> resumePoint = state.afterOffTurnEvents;
            state.afterOffTurnEvents.reset();
            if (state.endAfterOffTurnEvents) {
                EndReason reason = *state.endAfterOffTurnEvents;
                state.endAfterOffTurnEvents.reset();
                settleDraw(state, reason);
            } else if (resumePoint) {
                startCheckpoint(state, *resumePoint);
            }
            return;
        }
        state.offTurnEvent = state.pendingOffTurnEvents.front();
        state.pendingOffTurnEvents.erase(state.pendingOffTurnEvents.begin());
        addTeruHonbaForEvent(state, *state.offTurnEvent);
        if (state.offTurnEvent->kind == OffTurnEventKind::CallResolved) {
            for (int player = 0; player < 4; ++player) {
                if (player != state.offTurnEvent->actor &&
                    cardAvailable(state, player, atagoKinueCard) &&
                    state.wall.live().size() > (state.pendingReplacement ? 1u : 0u)) {
                    TileId reserved = state.wall.takeLive(0);
                    state.setAside.push_back({reserved, player, false});
                }
            }
        }
        state.satohaPeekedTile.fill(std::nullopt);
        if (!state.wall.empty()) {
            for (int player = 0; player < 4; ++player) {
                if (cardAvailable(state, player, tsujigaitoSatohaCard) &&
                    closedHand(state.players[player].hand) &&
                    satohaTrigger(*state.offTurnEvent, player)) {
                    TileId peeked = state.wall.live().front();
                    revealTileTo(state, peeked, player);
                    state.satohaPeekedTile[player] = peeked;
                }
            }
        }
        startCheckpoint(state, TimingPoint::OffTurnEvent);
    }
    void Game::finishTurnAdvance(GameState& state) const {
        if (!state.turnAdvanceDiscarder || state.phase != Phase::Draw || state.choice) {
            throw std::logic_error("No completed discard to advance");
        }
        int discarder = *state.turnAdvanceDiscarder;
        if (state.pendingTurnInterruption) {
            PendingTurnInterruption interruption = *state.pendingTurnInterruption;
            if (interruption.discarder != discarder ||
                interruption.player == discarder ||
                state.players[discarder].pond.empty() ||
                state.players[discarder].pond.back().claimed) {
                throw std::logic_error("Invalid pending turn interruption");
            }
            TileId tile = state.players[discarder].pond.back().tile;
            state.players[discarder].pond.pop_back();
            state.players[discarder].discardHistory.back().claimed = true;
            recordClaim(state, tile, discarder);
            Hand& hand = state.players[interruption.player].hand;
            hand.concealed.push_back(tile);
            hand.drawn = tile;
            if (cardAvailable(state, interruption.player, yaeKobashiriCard) &&
                state.yaeIishantenDeclared[interruption.player]) {
                state.yaeMustRiichi[interruption.player] = true;
                state.yaeMarkedPlayer[interruption.player] = discarder;
            }
            state.currentPlayer = interruption.player;
            state.phase = Phase::Discard;
            state.turnIsExtra = false;
            state.extraTurnCooldown[interruption.player] = false;
            state.pendingTurnInterruption.reset();
            state.pendingExtraTurnPlayer.reset();
            state.shiromiFaceDownExtra[discarder] = false;
            state.pendingExtraTurnSource.reset();
            state.turnAdvanceDiscarder.reset();
            state.callThisTurn.reset();
            state.junIppatsuChoicePending = false;
            state.junFaceDownChoice = false;
            state.openingInterrupted = true;
            for (Player& player : state.players) {
                player.ippatsu = false;
            }
            startCheckpoint(state, TimingPoint::BeforeDiscard);
            return;
        }
        const Discard& lastDiscard = state.players[discarder].discardHistory.back();
        int type = tileType(lastDiscard.tile);
        bool takimiTurn = cardAvailable(state, discarder, takimiHaruCard) &&
                          type < 27 && (type % 9 == 1 || type % 9 == 7);
        bool sueharaTurn = cardAvailable(state, discarder, sueharaKyoukoCard) &&
                           type >= 1 && type <= 7;
        bool aislinnTurn = cardAvailable(state, discarder, aislinnWishartCard) &&
                           state.players[discarder].score < state.startingScore &&
                           !state.callThisTurn &&
                           (!lastDiscard.tsumogiri ||
                            (discarder == state.dealer &&
                             state.players[discarder].discardHistory.size() == 1));
        if (aislinnTurn) {
            for (int player = 0; player < 4; ++player) {
                if (player != discarder && !closedHand(state.players[player].hand)) {
                    aislinnTurn = false;
                    break;
                }
            }
        }
        bool komakiTurn = cardAvailable(state, discarder, jindaiKomakiCard) &&
                          state.komakiRevealed[discarder] &&
                          !waitsFor(state, discarder, state.players[discarder].hand).empty();
        bool tomoeTurn = cardAvailable(state, discarder, karijukuTomoeCard) &&
                         type == 31;
        if (!state.pendingExtraTurnPlayer && !state.extraTurnCooldown[discarder] &&
            !state.wall.empty() &&
            (takimiTurn || sueharaTurn || aislinnTurn || komakiTurn || tomoeTurn)) {
            state.pendingExtraTurnPlayer = discarder;
        }
        bool extra = state.pendingExtraTurnPlayer == discarder;
        if (!extra) {
            state.shiromiFaceDownExtra[discarder] = false;
        }
        if (extra && state.pendingExtraTurnSource) {
            GameState probe = state;
            takeDrawSource(probe, *state.pendingExtraTurnSource, discarder);
        }
        bool startsExtra = extra && (state.pendingExtraTurnSource || !state.wall.empty());
        if (startsExtra) {
            state.currentPlayer = discarder;
            state.turnIsExtra = true;
            state.extraTurnCooldown[discarder] = true;
            ++state.extraTurnsTaken[discarder];
            if (cardAvailable(state, discarder, shirouzuMairuCard)) {
                ++state.mairuExtraTurns[discarder];
            }
            if (state.pendingExtraTurnSource) {
                state.pendingDrawSource = PendingDrawSource{*state.pendingExtraTurnSource, false};
            }
        } else {
            state.currentPlayer = nextActive(state, discarder);
            state.turnIsExtra = false;
            state.extraTurnCooldown[state.currentPlayer] = false;
        }
        state.pendingExtraTurnPlayer.reset();
        state.pendingExtraTurnSource.reset();
        state.turnAdvanceDiscarder.reset();
        state.callThisTurn.reset();
        state.junIppatsuChoicePending = false;
        state.junFaceDownChoice = false;
        if (startsExtra) {
            dispatchOffTurnEvents(
                state, {{OffTurnEventKind::ExtraTurnStarted, discarder, std::nullopt,
                         std::nullopt, std::nullopt, false}},
                TimingPoint::BeforeDraw);
        } else if (state.wall.empty() && !state.pendingDrawSource) {
            beginExhaustiveDraw(state);
        } else {
            startCheckpoint(state, TimingPoint::BeforeDraw);
        }
    }
    Game Game::withState(GameState state) const {
        if (state.mode != state_.mode) {
            throw std::invalid_argument("Cannot change game mode with state replacement");
        }
        return Game(std::move(state), policies_, reactions_, handRules_, scoring_, timing_);
    }
    void Game::validateModeConfiguration() const {
        if (state_.mode != GameMode::Ordinary && state_.mode != GameMode::Saki) {
            throw std::invalid_argument("Unknown game mode");
        }
        if (state_.mode == GameMode::Ordinary &&
            (!policies_.empty() || !timing_.empty() ||
             typeid(*reactions_) != typeid(ReactionPolicy) ||
             typeid(*handRules_) != typeid(HandRules) ||
             typeid(*scoring_) != typeid(ScoringPolicy))) {
            throw std::invalid_argument("Ability policies require Saki mode");
        }
    }
    void Game::refreshMeldLegality(GameState& state) const {
        for (int owner = 0; owner < 4; ++owner) {
            state.meldLegal[owner] =
                !(state.ikedaInazumaActive[owner] &&
                  effectiveCard(state, owner) != ikedaKanaCard) &&
                std::all_of(
                state.players[owner].hand.melds.begin(),
                state.players[owner].hand.melds.end(),
                [&](const Meld& meld) { return handRules_->canOwnMeld(state, owner, meld); });
        }
    }
    void Game::validateIntegrity(const GameState& s) {
        if (s.mode != GameMode::Ordinary && s.mode != GameMode::Saki) {
            throw std::logic_error("Unknown game mode");
        }
        if (s.startingScore <= 0 ||
            ((s.junIppatsuChoicePending || s.junFaceDownChoice) &&
             (s.mode != GameMode::Saki || !s.callThisTurn))) {
            throw std::logic_error("Invalid card turn state");
        }
        if (s.mode == GameMode::Ordinary) {
            if (s.momokoFaceUpOverride ||
                s.tokiPendingPlayer || s.tokiPreview ||
                std::any_of(s.yuukiExchanged.begin(), s.yuukiExchanged.end(),
                            [](bool used) { return used; }) ||
                std::any_of(s.tokiUsed.begin(), s.tokiUsed.end(),
                            [](bool used) { return used; }) ||
                std::any_of(s.tokiLuckyTile.begin(), s.tokiLuckyTile.end(),
                            [](const std::optional<TileId>& tile) { return tile.has_value(); }) ||
                std::any_of(s.hasWonHand.begin(), s.hasWonHand.end(),
                            [](bool won) { return won; }) ||
                std::any_of(s.arataLastSwapDiscardCount.begin(),
                            s.arataLastSwapDiscardCount.end(),
                            [](int count) { return count != -1; }) ||
                std::any_of(s.sumireTarget.begin(), s.sumireTarget.end(),
                            [](const std::optional<int>& target) {
                                return target.has_value();
                            }) ||
                std::any_of(s.miharuSuit.begin(), s.miharuSuit.end(),
                            [](const std::optional<int>& suit) { return suit.has_value(); }) ||
                std::any_of(s.miharuFirstDiscardChoice.begin(),
                            s.miharuFirstDiscardChoice.end(),
                            [](bool value) { return value; }) ||
                std::any_of(s.komakiRevealed.begin(), s.komakiRevealed.end(),
                            [](bool value) { return value; }) ||
                std::any_of(s.mairuExtraTurns.begin(), s.mairuExtraTurns.end(),
                            [](int value) { return value != 0; }) ||
                std::any_of(s.sawayaExtraTurnTile.begin(),
                            s.sawayaExtraTurnTile.end(),
                            [](const std::optional<TileId>& tile) {
                                return tile.has_value();
                            }) ||
                std::any_of(s.mihokoPeekUsedAtDiscardCount.begin(),
                            s.mihokoPeekUsedAtDiscardCount.end(),
                            [](int count) { return count != -1; }) ||
                std::any_of(s.mihokoHandsSeenAtDiscardCount.begin(),
                            s.mihokoHandsSeenAtDiscardCount.end(),
                            [](int count) { return count != -1; }) ||
                std::any_of(s.satohaPeekedTile.begin(), s.satohaPeekedTile.end(),
                            [](const std::optional<TileId>& tile) {
                                return tile.has_value();
                            }) ||
                std::any_of(s.kinueBetPlaced.begin(), s.kinueBetPlaced.end(),
                            [](bool placed) { return placed; }) ||
                std::any_of(s.saeTarget.begin(), s.saeTarget.end(),
                            [](const std::optional<int>& target) {
                                return target.has_value();
                            }) ||
                std::any_of(s.makoTenpaiDeclared.begin(), s.makoTenpaiDeclared.end(),
                            [](bool declared) { return declared; }) ||
                std::any_of(s.riichiPassedTypes.begin(), s.riichiPassedTypes.end(),
                            [](const std::array<bool, 34>& types) {
                                return std::any_of(types.begin(), types.end(),
                                                   [](bool passed) { return passed; });
                            }) ||
                std::any_of(s.hiroeIppatsuDraw.begin(), s.hiroeIppatsuDraw.end(),
                            [](const std::optional<TileId>& tile) {
                                return tile.has_value();
                            }) ||
                std::any_of(s.hiroeIppatsuEligible.begin(),
                            s.hiroeIppatsuEligible.end(),
                            [](std::uint8_t mask) { return mask != 0; }) ||
                std::any_of(s.shiromiSafeDiscard.begin(),
                            s.shiromiSafeDiscard.end(),
                            [](bool value) { return value; }) ||
                std::any_of(s.shiromiFaceDownExtra.begin(),
                            s.shiromiFaceDownExtra.end(),
                            [](bool value) { return value; }) ||
                std::any_of(s.toukaGuaranteedDraw.begin(),
                            s.toukaGuaranteedDraw.end(),
                            [](bool value) { return value; }) ||
                std::any_of(s.toukaGuaranteedTile.begin(),
                            s.toukaGuaranteedTile.end(),
                            [](const std::optional<TileId>& tile) {
                                return tile.has_value();
                            }) ||
                std::any_of(s.hisaAdditionalWaits.begin(),
                            s.hisaAdditionalWaits.end(),
                            [](const std::array<bool, 34>& types) {
                                return std::any_of(types.begin(), types.end(),
                                                   [](bool value) { return value; });
                            }) ||
                std::any_of(s.haoSuit.begin(), s.haoSuit.end(),
                            [](const std::optional<int>& suit) {
                                return suit.has_value();
                            }) || !s.haoKanPayments.empty() ||
                !s.funakuboPayments.empty()) {
                throw std::logic_error("Saki card state in ordinary mode");
            }
            bool visibleByAbility =
                std::any_of(s.visibility.tileRevealTo.begin(),
                            s.visibility.tileRevealTo.end(), [](std::uint8_t mask) {
                                return mask != 0;
                            }) ||
                std::any_of(s.visibility.tileHideFrom.begin(),
                            s.visibility.tileHideFrom.end(), [](std::uint8_t mask) {
                                return mask != 0;
                            }) ||
                std::any_of(s.visibility.handHideFrom.begin(),
                            s.visibility.handHideFrom.end(), [](std::uint8_t mask) {
                                return mask != 0;
                            });
            for (int player = 0; player < 4; ++player) {
                bool drawnHandShown = s.drawReveal && s.drawReveal->show[player];
                bool completedDrawReveal = s.phase == Phase::Ended && s.drawOutcome &&
                                           s.drawOutcome->reason == EndReason::ExhaustiveDraw &&
                                           s.visibility.handRevealTo[player] == 0x0f;
                visibleByAbility |= s.visibility.handRevealTo[player] != 0 &&
                                    !(drawnHandShown &&
                                      s.visibility.handRevealTo[player] == 0x0f) &&
                                    !completedDrawReveal;
            }
            bool cardActive = std::any_of(s.activeCards.begin(), s.activeCards.end(),
                                          [](std::optional<CardId> card) {
                                              return card.has_value();
                                          }) ||
                              std::any_of(s.borrowedCards.begin(), s.borrowedCards.end(),
                                          [](std::optional<CardId> card) {
                                              return card.has_value();
                                          });
            bool extraTurnState = s.turnIsExtra || s.pendingExtraTurnPlayer ||
                                  s.pendingExtraTurnSource ||
                                  std::any_of(s.extraTurnCooldown.begin(),
                                              s.extraTurnCooldown.end(), [](bool active) {
                                                  return active;
                                              }) ||
                                  std::any_of(s.extraTurnsTaken.begin(),
                                              s.extraTurnsTaken.end(), [](int count) {
                                                  return count != 0;
                                              });
            bool specialPlayerState = std::any_of(s.players.begin(), s.players.end(),
                                                  [](const Player& player) {
                                                      return !player.active ||
                                                             !player.abilityState.empty() ||
                                                             std::any_of(
                                                                 player.pond.begin(),
                                                                 player.pond.end(),
                                                                 [](const Discard& discard) {
                                                                     return !discard.faceUp ||
                                                                            discard.uncallable;
                                                                 }) ||
                                                             std::any_of(
                                                                 player.discardHistory.begin(),
                                                                 player.discardHistory.end(),
                                                                 [](const Discard& discard) {
                                                                     return !discard.faceUp ||
                                                                            discard.uncallable;
                                                                 }) ||
                                                             std::any_of(
                                                                 player.hand.melds.begin(),
                                                                 player.hand.melds.end(),
                                                                 [](const Meld& meld) {
                                                                     return meld.kind == MeldKind::Pair ||
                                                                            meld.kind == MeldKind::SequenceQuad;
                                                                 });
                                                  });
            bool mayaState = std::any_of(s.mayaLeftHandUsed.begin(),
                                         s.mayaLeftHandUsed.end(), [](bool used) {
                                             return used;
                                         }) ||
                             std::any_of(s.mayaLeftHandActive.begin(),
                                         s.mayaLeftHandActive.end(), [](bool active) {
                                             return active;
                                         }) ||
                             std::any_of(s.mayaChiiSources.begin(),
                                         s.mayaChiiSources.end(), [](std::uint8_t sources) {
                                             return sources != 0;
                                         });
            bool matanoState = std::any_of(s.matanoDrawQueue.begin(),
                                           s.matanoDrawQueue.end(),
                                           [](const std::vector<TileId>& queue) {
                                               return !queue.empty();
                                           });
            bool specialRiichiState =
                std::any_of(s.hanadaExtraUra.begin(), s.hanadaExtraUra.end(),
                            [](int value) { return value != 0; }) ||
                std::any_of(s.hanadaZeroUsed.begin(), s.hanadaZeroUsed.end(),
                            [](bool value) { return value; }) ||
                std::any_of(s.ikedaInazumaUsed.begin(), s.ikedaInazumaUsed.end(),
                            [](bool value) { return value; }) ||
                std::any_of(s.ikedaInazumaActive.begin(), s.ikedaInazumaActive.end(),
                            [](bool value) { return value; }) ||
                std::any_of(s.toyoneChasingRiichi.begin(),
                            s.toyoneChasingRiichi.end(),
                            [](bool value) { return value; }) ||
                std::any_of(s.yaeIishantenDeclared.begin(),
                            s.yaeIishantenDeclared.end(),
                            [](bool value) { return value; }) ||
                std::any_of(s.yaeMustRiichi.begin(), s.yaeMustRiichi.end(),
                            [](bool value) { return value; }) ||
                std::any_of(s.yaeDrawRiichi.begin(), s.yaeDrawRiichi.end(),
                            [](bool value) { return value; }) ||
                std::any_of(s.yaeMarkedPlayer.begin(), s.yaeMarkedPlayer.end(),
                            [](std::optional<int> player) { return player.has_value(); });
            if (cardActive || mayaState || matanoState || s.nanpoReturn ||
                specialRiichiState ||
                std::any_of(s.hitomiPriorN.begin(), s.hitomiPriorN.end(),
                            [](int value) { return value != 0; }) ||
                std::any_of(s.hitomiPriorPayments.begin(),
                            s.hitomiPriorPayments.end(),
                            [](const std::vector<Payment>& payments) {
                                return !payments.empty();
                            }) ||
                std::any_of(s.hitomiSwappedFrom.begin(),
                            s.hitomiSwappedFrom.end(),
                            [](const std::array<bool, 4>& swaps) {
                                return std::any_of(swaps.begin(), swaps.end(),
                                                   [](bool used) { return used; });
                            }) ||
                s.funakubo || s.phase == Phase::Funakubo ||
                std::any_of(s.funakuboUsed.begin(), s.funakuboUsed.end(),
                            [](const std::array<bool, 2>& used) {
                                return used[0] || used[1];
                            }) ||
                s.firstSecondRowTile || s.nellyPotRecipient ||
                s.nellyRiichiPotAward || s.nellyCardBetPotAward ||
                !s.nellyPayments.empty() ||
                std::any_of(s.nellyPreviousDealIn.begin(),
                            s.nellyPreviousDealIn.end(), [](bool value) { return value; }) ||
                std::any_of(s.nellyRiichiBonus.begin(),
                            s.nellyRiichiBonus.end(), [](int value) { return value != 0; }) ||
                s.choice ||
                s.phase == Phase::Choice ||
                s.phase == Phase::Prevention || s.prevention || s.duel ||
                s.offTurnEvent || !s.pendingOffTurnEvents.empty() ||
                s.afterOffTurnEvents || s.endAfterOffTurnEvents ||
                s.pendingTurnInterruption ||
                std::any_of(s.duelDecided.begin(), s.duelDecided.end(),
                            [](bool decided) { return decided; }) ||
                (s.reaction && s.reaction->callsPrevented) ||
                (s.reaction && s.reaction->kind == ReactionKind::Anchan) ||
                !s.setAside.empty() || s.pendingDrawSource || visibleByAbility ||
                std::any_of(s.awaiRevealed.begin(), s.awaiRevealed.end(),
                            [](const std::vector<TileId>& tiles) {
                                return !tiles.empty();
                            }) ||
                std::any_of(s.awaiPendingDraw.begin(), s.awaiPendingDraw.end(),
                            [](bool pending) { return pending; }) ||
                std::any_of(s.awaiSwappedPositions.begin(),
                            s.awaiSwappedPositions.end(),
                            [](std::uint8_t mask) { return mask != 0; }) ||
                std::any_of(s.awaiSwappedIndicators.begin(),
                            s.awaiSwappedIndicators.end(),
                            [](std::uint8_t mask) { return mask != 0; }) ||
                std::any_of(s.ryuukaPrepared.begin(), s.ryuukaPrepared.end(),
                            [](bool prepared) { return prepared; }) ||
                std::any_of(s.ryuukaReserve.begin(), s.ryuukaReserve.end(),
                            [](const std::vector<TileId>& tiles) {
                                return !tiles.empty();
                            }) ||
                std::any_of(s.ryuukaDeclaredYaku.begin(),
                            s.ryuukaDeclaredYaku.end(),
                            [](const std::vector<std::string>& names) {
                                return !names.empty();
                            }) ||
                !s.kanbaraRevealedDora.empty() || !s.kanbaraRevealedUra.empty() ||
                s.flowerCreated ||
                std::any_of(s.lottaFirstDrawPassed.begin(), s.lottaFirstDrawPassed.end(),
                            [](bool passed) { return passed; }) ||
                std::any_of(s.retired.begin(), s.retired.end(),
                            [](bool retired) { return retired; }) ||
                std::any_of(s.sueharaWallRotated.begin(), s.sueharaWallRotated.end(),
                            [](bool rotated) { return rotated; }) ||
                std::any_of(s.kitaTiles.begin(), s.kitaTiles.end(),
                            [](const std::vector<TileId>& tiles) { return !tiles.empty(); }) ||
                extraTurnState || specialPlayerState ||
                std::any_of(s.chomboCharged.begin(), s.chomboCharged.end(),
                            [](bool charged) { return charged; })) {
                throw std::logic_error("Saki state is forbidden in ordinary mode");
            }
        }
        for (std::optional<CardId> card : s.activeCards) {
            if (card && ((*card >= cardNames.size() &&
                          *card != tsurutaHimekoCard) ||
                         *card == fujishiroNanamiCard)) {
                throw std::logic_error("Invalid active Saki card");
            }
        }
        if (s.duel && (s.duel->initiator < 0 || s.duel->initiator >= 4 ||
                       s.duel->rival < 0 || s.duel->rival >= 4 ||
                       s.duel->initiator == s.duel->rival ||
                       effectiveCard(s, s.duel->initiator) != meganDavinCard ||
                       !s.duelDecided[s.duel->initiator])) {
            throw std::logic_error("Invalid duel state");
        }
        for (int player = 0; player < 4; ++player) {
            if (s.awaiRevealed[player].size() > 3 ||
                s.ryuukaReserve[player].size() > 10 ||
                (s.awaiSwappedPositions[player] & 0xf8u) ||
                (s.awaiSwappedIndicators[player] & 0xe0u) ||
                (s.ryuukaPrepared[player] !=
                 !s.ryuukaDeclaredYaku[player].empty())) {
                throw std::logic_error("Invalid Awai or Ryuuka state");
            }
            if (s.hitomiSwappedFrom[player][player] || s.hitomiPriorN[player] < 0) {
                throw std::logic_error("Invalid Hitomi card state");
            }
            if (s.yaeMarkedPlayer[player] &&
                (*s.yaeMarkedPlayer[player] < 0 ||
                 *s.yaeMarkedPlayer[player] >= 4 ||
                 *s.yaeMarkedPlayer[player] == player)) {
                throw std::logic_error("Invalid Yae marked player");
            }
            if (s.sumireTarget[player] &&
                (*s.sumireTarget[player] < 0 || *s.sumireTarget[player] >= 4 ||
                 *s.sumireTarget[player] == player)) {
                throw std::logic_error("Invalid Sumire target");
            }
            if (s.saeTarget[player] &&
                (*s.saeTarget[player] < 0 || *s.saeTarget[player] >= 4 ||
                 *s.saeTarget[player] == player)) {
                throw std::logic_error("Invalid Sae target");
            }
            if (s.arataLastSwapDiscardCount[player] < -1 ||
                s.arataLastSwapDiscardCount[player] >
                    static_cast<int>(s.players[player].discardHistory.size())) {
                throw std::logic_error("Invalid Arata swap count");
            }
            if ((s.kasumiSuit[player] &&
                 (s.mode != GameMode::Saki || *s.kasumiSuit[player] < 0 ||
                  *s.kasumiSuit[player] > 3)) ||
                (s.miharuSuit[player] && (*s.miharuSuit[player] < 0 ||
                                          *s.miharuSuit[player] > 2)) ||
                (s.miharuFirstDiscardChoice[player] &&
                 !s.miharuSuit[player]) ||
                (s.mairuFaceDown[player] && s.mode != GameMode::Saki) ||
                (s.mairuPeekedTile[player] &&
                 (s.mode != GameMode::Saki ||
                  std::find(s.players[player].hand.concealed.begin(),
                            s.players[player].hand.concealed.end(),
                            *s.mairuPeekedTile[player]) ==
                      s.players[player].hand.concealed.end())) ||
                s.mairuExtraTurns[player] < 0 ||
                s.himekoMinimumHan[player] < 0 ||
                (s.himekoMinimumHan[player] > 0 &&
                 s.activeCards[player] != tsurutaHimekoCard) ||
                (s.mode == GameMode::Ordinary && s.kuroDoraLost[player])) {
                throw std::logic_error("Invalid visibility card state");
            }
            if ((s.mayaChiiSources[player] & (1u << player)) ||
                (s.mayaChiiSources[player] & 0xf0u) ||
                (s.mode == GameMode::Ordinary && !s.closedChiiTiles[player].empty())) {
                throw std::logic_error("Invalid Maya card state");
            }
            for (const ClosedChiiRecord& record : s.closedChiiTiles[player]) {
                tileType(record.tile);
                if (record.sourcePlayer < 0 || record.sourcePlayer >= 4 ||
                    record.sourcePlayer == player) {
                    throw std::logic_error("Invalid closed-chii source");
                }
            }
            if (s.duelDecided[player] &&
                effectiveCard(s, player) != meganDavinCard) {
                throw std::logic_error("Duel decision lacks Megan's card");
            }
            if (s.borrowedCards[player] &&
                (*s.borrowedCards[player] >= cardNames.size() ||
                 *s.borrowedCards[player] == fujishiroNanamiCard)) {
                throw std::logic_error("Invalid borrowed Saki card");
            }
            if (s.borrowedCards[player] &&
                s.activeCards[player] != yumenoMahoCard) {
                throw std::logic_error("Only Maho may carry a borrowed card");
            }
        }
        if (s.nanpoReturn) {
            int player = s.nanpoReturn->player;
            if (player < 0 || player >= 4 || !s.choice ||
                s.choice->player != player ||
                std::any_of(s.nanpoReturn->extraTiles.begin(),
                            s.nanpoReturn->extraTiles.end(), [&](TileId tile) {
                                const std::vector<TileId>& hand =
                                    s.players[player].hand.concealed;
                                return std::find(hand.begin(), hand.end(), tile) == hand.end();
                            })) {
                throw std::logic_error("Invalid Nanpo return state");
            }
        }
        if (s.firstSecondRowTile) {
            tileType(*s.firstSecondRowTile);
        }
        if (std::any_of(s.nellyRiichiBonus.begin(), s.nellyRiichiBonus.end(),
                        [](int bonus) { return bonus < 0 || bonus > 2; }) ||
            (s.nellyPotRecipient &&
             (*s.nellyPotRecipient < 0 || *s.nellyPotRecipient >= 4)) ||
            s.nellyRiichiPotAward < 0 || s.nellyCardBetPotAward < 0 ||
            (!s.nellyPotRecipient &&
             (s.nellyRiichiPotAward || s.nellyCardBetPotAward ||
              !s.nellyPayments.empty()))) {
            throw std::logic_error("Invalid Nelly effect state");
        }
        if ((s.phase == Phase::Prevention) != s.prevention.has_value()) {
            throw std::logic_error("Invalid prevention phase");
        }
        bool funakuboActive = s.phase == Phase::Funakubo ||
            (s.prevention && s.prevention->resumePhase == Phase::Funakubo);
        if (funakuboActive != s.funakubo.has_value()) {
            throw std::logic_error("Invalid Funakubo phase");
        }
        if (s.funakubo) {
            const FunakuboWindow& window = *s.funakubo;
            if (window.owner < 0 || window.owner >= 4 ||
                window.first < 0 || window.first >= 4 ||
                window.second <= window.first || window.second >= 4 ||
                window.owner != s.currentPlayer ||
                !cardAvailable(s, window.owner, funakuboHirokoCard) ||
                window.resumeChoice.point != TimingPoint::BeforeDiscard ||
                window.resumeChoice.resumePhase != Phase::Discard) {
                throw std::logic_error("Invalid Funakubo exchange window");
            }
            size_t discards = s.players[window.owner].discardHistory.size();
            if ((discards != 0 && discards != 6) ||
                !s.funakuboUsed[window.owner][discards == 0 ? 0 : 1] ||
                s.players[window.first].riichi || s.players[window.second].riichi) {
                throw std::logic_error("Invalid Funakubo declaration state");
            }
            for (int player = 0; player < 4; ++player) {
                if (!window.selections[player]) {
                    continue;
                }
                if ((player != window.first && player != window.second) ||
                    std::set<TileId>(window.selections[player]->begin(),
                                     window.selections[player]->end()).size() != 3) {
                    throw std::logic_error("Invalid Funakubo tile selection");
                }
                for (TileId tile : *window.selections[player]) {
                    const std::vector<TileId>& hand = s.players[player].hand.concealed;
                    if (std::find(hand.begin(), hand.end(), tile) == hand.end()) {
                        throw std::logic_error("Funakubo selection left the hand");
                    }
                }
            }
        }
        if (s.tokiPendingPlayer.has_value() != s.tokiPreview.has_value() ||
            (s.tokiPendingPlayer &&
             (*s.tokiPendingPlayer < 0 || *s.tokiPendingPlayer >= 4 ||
              !s.tokiUsed[*s.tokiPendingPlayer] ||
              s.wall.live().size() < 6 ||
              !std::equal(s.tokiPreview->begin(), s.tokiPreview->end(),
                          s.wall.live().begin())))) {
            throw std::logic_error("Invalid Toki wall preview");
        }
        if (s.prevention &&
            (s.prevention->responder < 0 || s.prevention->responder >= 4 ||
             effectiveCard(s, s.prevention->responder) != motouchiNarukaCard ||
             cardSuppressed(s, s.prevention->responder) ||
             s.players[s.prevention->responder].score < 1000 ||
             (s.prevention->kind == PreventionKind::Call &&
              (!s.reaction || s.reaction->kind != ReactionKind::Discard ||
               s.reaction->discarder != s.prevention->responder)) ||
             (s.prevention->kind == PreventionKind::TileSwap &&
              ((s.prevention->proposed.action != Action::Choose &&
                s.prevention->proposed.action != Action::TokiSwap) ||
               (s.prevention->resumePhase == Phase::Choice) != s.choice.has_value())) ||
             (s.prevention->kind == PreventionKind::FaceDownDiscard &&
              s.prevention->proposed.action != Action::DiscardFaceDown &&
              s.prevention->proposed.action != Action::Riichi))) {
            throw std::logic_error("Invalid prevention window");
        }
        if ((s.phase == Phase::DrawReveal) != s.drawReveal.has_value()) {
            throw std::logic_error("Invalid draw reveal phase");
        }
        if ((s.phase == Phase::Choice ||
             (s.phase == Phase::Prevention && s.prevention &&
              s.prevention->kind == PreventionKind::TileSwap &&
              s.prevention->resumePhase == Phase::Choice)) != s.choice.has_value()) {
            throw std::logic_error("Invalid choice phase");
        }
        if ((s.choice && s.choice->point == TimingPoint::OffTurnEvent) !=
                s.offTurnEvent.has_value() ||
            (s.offTurnEvent &&
             (s.offTurnEvent->actor < 0 || s.offTurnEvent->actor >= 4)) ||
            (s.pendingTurnInterruption &&
             (s.pendingTurnInterruption->player < 0 ||
              s.pendingTurnInterruption->player >= 4 ||
              s.pendingTurnInterruption->discarder < 0 ||
              s.pendingTurnInterruption->discarder >= 4 ||
              s.pendingTurnInterruption->player == s.pendingTurnInterruption->discarder ||
              (!s.reaction &&
               s.turnAdvanceDiscarder != s.pendingTurnInterruption->discarder) ||
              (s.reaction &&
               s.reaction->discarder != s.pendingTurnInterruption->discarder)))) {
            throw std::logic_error("Invalid off-turn event state");
        }
        if (s.choice && (s.choice->anchor < 0 || s.choice->anchor >= 4 ||
                         s.choice->player < 0 || s.choice->player >= 4 ||
                         s.choice->options.empty() ||
                         (s.choice->resumePhase != Phase::Draw &&
                          s.choice->resumePhase != Phase::Discard &&
                          !(s.choice->point == TimingPoint::OffTurnEvent &&
                            s.choice->resumePhase == Phase::Reaction) &&
                          !(s.choice->point == TimingPoint::AfterDiscard &&
                            s.choice->resumePhase == Phase::Reaction)))) {
            throw std::logic_error("Invalid choice window");
        }
        if (s.choice && s.choice->point == TimingPoint::AfterDiscard &&
            (s.choice->resumePhase != Phase::Reaction || !s.reaction ||
             s.reaction->kind != ReactionKind::Discard ||
             s.currentPlayer != s.reaction->discarder ||
             s.choice->anchor != (s.reaction->discarder + 1) % 4 ||
             std::any_of(s.reaction->responses.begin(), s.reaction->responses.end(),
                         [](const std::optional<Command>& response) {
                             return response.has_value();
                         }))) {
            throw std::logic_error("Invalid post-discard choice");
        }
        if (s.reaction && s.reaction->kind == ReactionKind::Discard &&
            (s.reaction->discarder < 0 || s.reaction->discarder >= 4 ||
             s.players[s.reaction->discarder].pond.empty() ||
             s.players[s.reaction->discarder].pond.back().claimed ||
             s.players[s.reaction->discarder].pond.back().tile != s.reaction->tile)) {
            throw std::logic_error("Reaction tile is not the offered discard");
        }
        if (s.pendingDrawSource && !s.pendingReplacement &&
            s.pendingDrawSource->countsAsRinshan) {
            throw std::logic_error("Invalid rinshan draw context");
        }
        if ((s.pendingExtraTurnPlayer && (*s.pendingExtraTurnPlayer < 0 ||
                                          *s.pendingExtraTurnPlayer >= 4)) ||
            (s.turnAdvanceDiscarder && (*s.turnAdvanceDiscarder < 0 ||
                                        *s.turnAdvanceDiscarder >= 4)) ||
            (s.pendingExtraTurnSource && !s.pendingExtraTurnPlayer) ||
            (s.pendingExtraTurnPlayer && *s.pendingExtraTurnPlayer != s.currentPlayer &&
             s.pendingExtraTurnPlayer != s.turnAdvanceDiscarder) ||
            std::any_of(s.extraTurnsTaken.begin(), s.extraTurnsTaken.end(),
                        [](int count) { return count < 0; })) {
            throw std::logic_error("Invalid extra turn state");
        }
        for (const SetAsideTile& reserved : s.setAside) {
            tileType(reserved.tile);
            if (reserved.owner < 0 || reserved.owner >= 4) {
                throw std::logic_error("Invalid set-aside owner");
            }
        }
        for (const std::optional<int>& suit : s.haoSuit) {
            if (suit && (*suit < 0 || *suit > 2)) {
                throw std::logic_error("Invalid Hao declared suit");
            }
        }
        for (int player = 0; player < 4; ++player) {
            for (TileId tile : s.matanoDrawQueue[player]) {
                if (std::none_of(s.setAside.begin(), s.setAside.end(),
                                 [&](const SetAsideTile& reserved) {
                                     return reserved.tile == tile && reserved.owner == player;
                                 })) {
                    throw std::logic_error("Matano draw queue lacks its reserved tile");
                }
            }
        }
        auto invalidMask = [](std::uint8_t mask) {
            return (mask & 0xf0) != 0;
        };
        if (std::any_of(s.visibility.tileRevealTo.begin(),
                        s.visibility.tileRevealTo.end(), invalidMask) ||
            std::any_of(s.visibility.tileHideFrom.begin(),
                        s.visibility.tileHideFrom.end(), invalidMask) ||
            std::any_of(s.visibility.handRevealTo.begin(),
                        s.visibility.handRevealTo.end(), invalidMask) ||
            std::any_of(s.visibility.handHideFrom.begin(),
                        s.visibility.handHideFrom.end(), invalidMask)) {
            throw std::logic_error("Invalid visibility mask");
        }
        if (s.riichiPot < 0 || s.honbaCount < 0 || s.cardBetPot < 0) {
            throw std::logic_error("Invalid settlement balances");
        }
        if (std::any_of(s.hanadaExtraUra.begin(), s.hanadaExtraUra.end(),
                        [](int count) { return count < 0; }) ||
            (s.reaction && (s.reaction->riichiBet < 0 ||
                            s.reaction->hanadaExtraUra < 0))) {
            throw std::logic_error("Invalid special riichi state");
        }
        for (int player = 0; player < 4; ++player) {
            if ((s.ikedaInazumaActive[player] &&
                 (!s.ikedaInazumaUsed[player] || !s.players[player].riichi)) ||
                (s.hanadaExtraUra[player] && !s.players[player].riichi)) {
                throw std::logic_error("Special riichi lacks an accepted declaration");
            }
        }
        for (const PaoLiability& liability : s.paoLiabilities) {
            if (liability.beneficiary < 0 || liability.beneficiary >= 4 ||
                liability.liablePlayer < 0 || liability.liablePlayer >= 4 ||
                liability.beneficiary == liability.liablePlayer) {
                throw std::logic_error("Invalid pao liability");
            }
        }
        for (const ClaimRecord& claim : s.claims) {
            tileType(claim.tile);
            if (claim.sourcePlayer < 0 || claim.sourcePlayer >= 4) {
                throw std::logic_error("Invalid claim source");
            }
        }
        int kanCount = std::accumulate(s.kansByPlayer.begin(), s.kansByPlayer.end(), 0);
        if (std::any_of(s.kansByPlayer.begin(), s.kansByPlayer.end(),
                        [](int count) {
                            return count < 0;
                        }) ||
            kanCount > 4 || s.activeIndicators < 1 ||
            s.activeIndicators + s.pendingIndicators != kanCount + 1 ||
            s.activeIndicators + s.pendingIndicators > 5 || s.pendingIndicators < 0) {
            throw std::logic_error("Invalid kan or indicator state");
        }
        std::array<int, 137> seen{};
        int flowerHolder = -1;
        auto add = [&](TileId id) {
            if (id > flowerTileId) {
                throw std::logic_error("Assigned flower cannot enter game state");
            }
            if (++seen[id] != 1) {
                throw std::logic_error("Duplicate physical tile");
            }
        };
        for (TileId id : s.wall.allTiles()) {
            if (id == flowerTileId) {
                throw std::logic_error("Flower cannot be in the wall");
            }
            add(id);
        }
        for (const SetAsideTile& reserved : s.setAside) {
            if (reserved.tile == flowerTileId) {
                throw std::logic_error("Flower cannot be set aside");
            }
            add(reserved.tile);
        }
        for (const std::vector<TileId>& tiles : s.kitaTiles) {
            for (TileId tile : tiles) {
                if (tileType(tile) != 30) {
                    throw std::logic_error("Kita tile is not North");
                }
                add(tile);
            }
        }
        for (const Player& p : s.players) {
            for (TileId id : p.hand.concealed) {
                if (id == flowerTileId) {
                    flowerHolder = static_cast<int>(&p - s.players.data());
                }
                add(id);
            }
            for (const Meld& m : p.hand.melds) {
                if (m.sourcePlayer.has_value() != m.calledTile.has_value() ||
                    (m.sourcePlayer && (*m.sourcePlayer < 0 || *m.sourcePlayer >= 4)) ||
                    (m.calledTile && std::find(m.tiles.begin(), m.tiles.end(),
                                               *m.calledTile) == m.tiles.end())) {
                    throw std::logic_error("Invalid meld call provenance");
                }
                for (TileId id : m.tiles) {
                    if (id == flowerTileId) {
                        throw std::logic_error("Flower cannot be called");
                    }
                    add(id);
                }
            }
            for (const Discard& d : p.pond) {
                if (d.tile == flowerTileId) {
                    throw std::logic_error("Flower cannot be discarded");
                }
                add(d.tile);
            }
            if (p.hand.drawn && std::find(p.hand.concealed.begin(), p.hand.concealed.end(),
                                          *p.hand.drawn) == p.hand.concealed.end()) {
                throw std::logic_error("Drawn tile missing from hand");
            }
        }
        for (size_t id = 0; id < seen.size(); ++id) {
            if (seen[id] != (id == flowerTileId ? static_cast<int>(s.flowerCreated) : 1)) {
                throw std::logic_error("Missing physical tile");
            }
        }
        if (s.flowerCreated != (flowerHolder >= 0)) {
            throw std::logic_error("Flower must stay in a concealed hand");
        }
        for (int player = 0; player < 4; ++player) {
            if (s.retired[player] &&
                std::none_of(s.wins.begin(), s.wins.end(),
                             [&](const WinOutcome& win) {
                                 return win.winner == player;
                             })) {
                throw std::logic_error("Retired player has no win");
            }
        }
        if (s.phase != Phase::Ended && activeCount(s) < 2) {
            throw std::logic_error("Hand cannot continue with one player");
        }
    }
    std::vector<Decomposition> Game::completionsFor(const GameState& state, int player,
                                                    const Hand& hand, int winningType) const {
        SequenceRule rule = sequenceRuleFor(state, player, hand);
        bool saki = cardAvailable(state, player, miyanagaSakiCard);
        bool moko = cardAvailable(state, player, tsuikiMokoCard);
        int interpretedWinningType = saki && winningType >= 27 && winningType <= 30
                                         ? 29 : winningType;
        std::vector<Decomposition> result = rule != SequenceRule::Ordinary || saki || moko
            ? winningDecompositions(saki ? cardCounts(state, player, hand)
                                         : handRules_->interpret(hand),
                                    hand.melds, interpretedWinningType, rule,
                                    !cardSuppressed(state, player), saki, moko)
            : handRules_->completions(hand, winningType);
        if (cardAvailable(state, player, iwadateYuanCard)) {
            Counts counts = handRules_->interpret(hand);
            if (counts[32] > 0) {
                --counts[32];
                ++counts[13];
                std::vector<int> assignedTypes = {winningType};
                if (winningType == 32) {
                    assignedTypes.push_back(13);
                }
                for (int assignedType : assignedTypes) {
                    std::vector<Decomposition> transformed = winningDecompositions(
                        counts, hand.melds, assignedType, rule,
                        !cardSuppressed(state, player));
                    result.insert(result.end(), transformed.begin(), transformed.end());
                }
            }
        }
        return result;
    }
    std::vector<Decomposition> Game::completionsWithJokerFor(
        const GameState& state, int player, const Hand& hand, TileId joker,
        int assignedType) const {
        SequenceRule rule = sequenceRuleFor(state, player, hand);
        bool saki = cardAvailable(state, player, miyanagaSakiCard);
        if (rule == SequenceRule::Ordinary && !saki) {
            return handRules_->completionsWithJoker(hand, joker, assignedType);
        }
        Counts counts = saki ? cardCounts(state, player, hand)
                             : handRules_->interpret(hand);
        int physicalType = cardTileType(state, player, joker);
        if (physicalType != assignedType) {
            --counts[physicalType];
            ++counts[assignedType];
        }
        return winningDecompositions(counts, hand.melds, assignedType, rule,
                                     !cardSuppressed(state, player), saki);
    }
    std::vector<int> Game::waitsFor(const GameState& state, int player,
                                    const Hand& hand) const {
        if (hasFlower(hand)) {
            if (!cardAvailable(state, player, niemannLottaCard)) {
                return {};
            }
            std::set<int> unionWaits;
            for (int identity = 0; identity < 34; ++identity) {
                Hand assigned = hand;
                assignFlower(assigned, identity);
                try {
                    std::vector<int> waits = waitsFor(state, player, assigned);
                    unionWaits.insert(waits.begin(), waits.end());
                } catch (const std::invalid_argument&) {
                }
            }
            return {unionWaits.begin(), unionWaits.end()};
        }
        if (sequenceRuleFor(state, player, hand) == SequenceRule::Ordinary &&
            !cardAvailable(state, player, iwadateYuanCard) &&
            !cardAvailable(state, player, miyanagaSakiCard) &&
            !cardAvailable(state, player, tsuikiMokoCard)) {
            return handRules_->waits(hand);
        }
        std::vector<int> result;
        std::array<bool, scoringTileIdCount> used{};
        for (TileId tile : hand.concealed) {
            used[tile] = true;
        }
        for (const Meld& meld : hand.melds) {
            for (TileId tile : meld.tiles) {
                used[tile] = true;
            }
        }
        for (int type = 0; type < 34; ++type) {
            for (int copy = 0; copy < 4; ++copy) {
                TileId tile = static_cast<TileId>(type * 4 + copy);
                if (!used[tile]) {
                    Hand candidate = hand;
                    candidate.concealed.push_back(tile);
                    if (!completionsFor(state, player, candidate, type).empty()) {
                        result.push_back(type);
                    }
                    break;
                }
            }
        }
        return result;
    }
    int Game::hisaWaitQuality(const GameState& state, int player,
                              const Hand& hand, const std::vector<int>& waits) const {
        int quality = 0;
        std::array<bool, 34> tankiTypes{};
        for (int type : waits) {
            std::array<bool, 4> held{};
            for (TileId tile : hand.concealed) {
                if (tileType(tile) == type) {
                    held[tile % 4] = true;
                }
            }
            for (const Meld& meld : hand.melds) {
                for (TileId tile : meld.tiles) {
                    if (tileType(tile) == type) {
                        held[tile % 4] = true;
                    }
                }
            }
            TileId offered = static_cast<TileId>(4 * type);
            while (offered < 4 * type + 4 && held[offered % 4]) {
                ++offered;
            }
            if (offered >= 4 * type + 4) {
                continue;
            }
            Hand completed = hand;
            completed.concealed.push_back(offered);
            for (const Decomposition& decomposition :
                 completionsFor(state, player, completed, type)) {
                switch (decomposition.wait) {
                    case WaitShape::Ryanmen: quality = std::max(quality, 5); break;
                    case WaitShape::Shanpon: quality = std::max(quality, 3); break;
                    case WaitShape::Kanchan:
                    case WaitShape::Penchan: quality = std::max(quality, 2); break;
                    case WaitShape::Tanki:
                        tankiTypes[type] = true;
                        quality = std::max(quality, 1);
                        break;
                    case WaitShape::Special: break;
                }
            }
        }
        if (waits.size() == 2 && waits[0] < 27 && waits[1] < 27 &&
            waits[0] / 9 == waits[1] / 9 && waits[1] - waits[0] == 3 &&
            tankiTypes[waits[0]] && tankiTypes[waits[1]]) {
            quality = std::max(quality, 4);
        }
        return quality;
    }
    bool Game::toukaGuaranteedRiichi(const GameState& state, int player) const {
        const Hand& hand = state.players[player].hand;
        std::vector<int> waits = waitsFor(state, player, hand);
        if (waits.empty()) {
            return false;
        }
        for (int type : waits) {
            auto unavailable = [&](TileId tile) {
                if (std::find(hand.concealed.begin(), hand.concealed.end(), tile) !=
                    hand.concealed.end()) {
                    return true;
                }
                for (const Meld& meld : hand.melds) {
                    if (std::find(meld.tiles.begin(), meld.tiles.end(), tile) !=
                        meld.tiles.end()) {
                        return true;
                    }
                }
                for (int index = 0; index < state.activeIndicators; ++index) {
                    if (state.wall.indicator(index) == tile) {
                        return true;
                    }
                }
                return false;
            };
            bool considered = false;
            for (int copy = 0; copy < 4; ++copy) {
                TileId offered = static_cast<TileId>(4 * type + copy);
                if (unavailable(offered)) {
                    continue;
                }
                considered = true;
                WinContext context = winContext(state, player, (player + 1) % 4,
                                                offered, false);
                context.ippatsu = false;
                context.lastTile = false;
                context.uraIndicators.clear();
                context.jokerTile.reset();
                try {
                    ScoreResult score = scoring_->score(state, context);
                    if (!score.eligible || (score.limit != Limit::Haneman &&
                        score.limit != Limit::Baiman && score.limit != Limit::Sanbaiman &&
                        score.limit != Limit::CountedYakuman &&
                        score.limit != Limit::Yakuman)) {
                        return false;
                    }
                } catch (const std::invalid_argument&) {
                    return false;
                }
            }
            if (!considered) {
                return false;
            }
        }
        return true;
    }
    bool Game::hisaHellPair(const GameState& state, int player,
                            const ScoreResult& score, TileId winningTile) const {
        if (score.decomposition.wait != WaitShape::Tanki) {
            return false;
        }
        if (score.jokerIdentity && *score.jokerIdentity != tileType(winningTile)) {
            return false;
        }
        std::array<bool, scoringTileIdCount> visible{};
        std::uint8_t viewer = static_cast<std::uint8_t>(1u << player);
        auto mark = [&](TileId tile, bool baseline, int owner = -1) {
            bool shown = baseline;
            if (owner >= 0) {
                shown |= (state.visibility.handRevealTo[owner] & viewer) != 0;
                if (state.visibility.handHideFrom[owner] & viewer) {
                    shown = false;
                }
            }
            shown |= (state.visibility.tileRevealTo[tile] & viewer) != 0;
            if (state.visibility.tileHideFrom[tile] & viewer) {
                shown = false;
            }
            if (shown && tile != winningTile) {
                visible[tile] = true;
            }
        };
        for (int owner = 0; owner < 4; ++owner) {
            for (TileId tile : state.players[owner].hand.concealed) {
                mark(tile, owner == player, owner);
            }
            for (const Meld& meld : state.players[owner].hand.melds) {
                for (TileId tile : meld.tiles) {
                    mark(tile, true);
                }
            }
            for (const Discard& discard : state.players[owner].pond) {
                bool ownerKnows = owner == player &&
                    std::any_of(state.players[owner].discardHistory.begin(),
                                state.players[owner].discardHistory.end(),
                                [&](const Discard& record) {
                                    return record.tile == discard.tile;
                                });
                mark(discard.tile, discard.faceUp || ownerKnows);
            }
        }
        for (const SetAsideTile& tile : state.setAside) {
            mark(tile.tile, tile.faceUp || tile.owner == player);
        }
        for (WallZone zone : {WallZone::Live, WallZone::Replacement,
                              WallZone::Indicator, WallZone::UraIndicator,
                              WallZone::Filler}) {
            for (size_t index = 0; index < state.wall.zoneSize(zone); ++index) {
                TileId tile = state.wall.slot(zone, index);
                mark(tile, zone == WallZone::Indicator &&
                           index < static_cast<size_t>(state.activeIndicators));
            }
        }
        int count = 0;
        for (TileId tile = 0; tile < 136; ++tile) {
            count += visible[tile] && tileType(tile) == tileType(winningTile);
        }
        return count >= 3;
    }
    bool Game::shiromiSafeAgainst(const GameState& state, int shiromi,
                                  int opponent, int type) const {
        const std::vector<Discard>& shiromiHistory =
            state.players[shiromi].discardHistory;
        bool historicalRonTile = shiromiHistory.size() > 1 &&
            std::any_of(shiromiHistory.begin(), shiromiHistory.end() - 1,
                        [](const Discard& discard) {
                            return discard.faceUp && !discard.uncallable;
                        });
        if (cardAvailable(state, opponent, hiroseSumireCard) &&
            state.sumireTarget[opponent] == shiromi && historicalRonTile) {
            return false;
        }
        std::array<int, 34> visible{};
        std::array<int, 34> knownOpponentHand{};
        for (int owner = 0; owner < 4; ++owner) {
            for (const Discard& discard : state.players[owner].pond) {
                if (discard.faceUp) {
                    ++visible[tileType(discard.tile)];
                }
            }
            for (const Meld& meld : state.players[owner].hand.melds) {
                for (TileId tile : meld.tiles) {
                    ++visible[tileType(tile)];
                }
            }
            if (owner == shiromi) {
                continue;
            }
            for (TileId tile : state.players[owner].hand.concealed) {
                if (tile == flowerTileId) {
                    continue;
                }
                bool publicTile =
                    (state.visibility.tileRevealTo[tile] == 0x0f &&
                     state.visibility.tileHideFrom[tile] == 0) ||
                    (state.visibility.handRevealTo[owner] == 0x0f &&
                     state.visibility.handHideFrom[owner] == 0);
                if (publicTile) {
                    ++visible[tileType(tile)];
                    if (owner == opponent) {
                        ++knownOpponentHand[tileType(tile)];
                    }
                }
            }
        }
        for (const SetAsideTile& tile : state.setAside) {
            if (tile.faceUp ||
                (state.visibility.tileRevealTo[tile.tile] == 0x0f &&
                 state.visibility.tileHideFrom[tile.tile] == 0)) {
                ++visible[tileType(tile.tile)];
            }
        }
        for (int index = 0; index < state.activeIndicators; ++index) {
            ++visible[tileType(state.wall.indicator(index))];
        }
        std::array<int, 34> outsideOpponent{};
        for (int candidate = 0; candidate < 34; ++candidate) {
            outsideOpponent[candidate] = visible[candidate] -
                                         knownOpponentHand[candidate];
        }
        auto genbutsu = [&](int candidate) {
            bool ownDiscard = std::any_of(
                            state.players[opponent].discardHistory.begin(),
                            state.players[opponent].discardHistory.end(),
                            [&](const Discard& discard) {
                                return discard.faceUp &&
                                       tileType(discard.tile) == candidate;
                            });
            bool tomoeDragon = candidate >= 31 &&
                cardAvailable(state, opponent, karijukuTomoeCard) &&
                state.players[opponent].riichi;
            bool passedSafe = state.riichiPassedTypes[opponent][candidate] &&
                !cardAvailable(state, opponent, atagoHiroeCard) &&
                !tomoeDragon;
            if ((ownDiscard && !tomoeDragon) || passedSafe) {
                return true;
            }
            if (outsideOpponent[candidate] != 4) {
                return false;
            }
            if (cardAvailable(state, opponent, karijukuTomoeCard) &&
                state.players[opponent].riichi && candidate >= 31) {
                return false;
            }
            if (cardAvailable(state, opponent, amaeKoromoCard) &&
                state.reaction && state.reaction->lastLiveTile) {
                return false;
            }
            if (cardAvailable(state, opponent, atagoHiroeCard) &&
                state.reaction &&
                state.hiroeIppatsuDraw[shiromi] == state.reaction->tile &&
                (state.hiroeIppatsuEligible[shiromi] & (1u << opponent))) {
                return false;
            }
            SequenceRule rule = sequenceRuleFor(
                state, opponent, state.players[opponent].hand);
            bool yuan = cardAvailable(state, opponent, iwadateYuanCard) &&
                        outsideOpponent[32] < 4;
            auto unavailable = [&](int needed) {
                return outsideOpponent[needed] == 4 &&
                       !(yuan && needed == 13);
            };
            for (int first = 0; first < 34; ++first) {
                if (unavailable(first) || first == candidate) {
                    continue;
                }
                for (int second = first + 1; second < 34; ++second) {
                    if (unavailable(second) || second == candidate) {
                        continue;
                    }
                    std::array<int, 3> sequence = {candidate, first, second};
                    std::sort(sequence.begin(), sequence.end());
                    if (isSequence(sequence, rule)) {
                        return false;
                    }
                }
            }
            bool orphan = candidate >= 27 || candidate % 9 == 0 ||
                          candidate % 9 == 8;
            if (!orphan || !state.players[opponent].hand.melds.empty()) {
                return true;
            }
            int duplicateTypes = 0;
            for (int other = 0; other < 34; ++other) {
                bool required = other >= 27 || other % 9 == 0 || other % 9 == 8;
                if ((!required && knownOpponentHand[other] > 0) ||
                    (required && other != candidate &&
                     outsideOpponent[other] == 4) ||
                    knownOpponentHand[other] > 2) {
                    return true;
                }
                duplicateTypes += knownOpponentHand[other] > 1;
            }
            return duplicateTypes > 1;
        };
        if (genbutsu(type)) {
            return true;
        }
        if (type >= 27) {
            return false;
        }
        int rank = type % 9;
        if (rank <= 2) {
            return genbutsu(type + 3);
        }
        if (rank >= 6) {
            return genbutsu(type - 3);
        }
        return genbutsu(type - 3) && genbutsu(type + 3);
    }
    bool Game::structurallyComplete(const GameState& state, int player, TileId tile,
                                    bool tsumo) const {
        if (!state.meldLegal[player]) {
            return false;
        }
        if (hasFlower(state.players[player].hand)) {
            if (!cardAvailable(state, player, niemannLottaCard)) {
                return false;
            }
            for (int identity = 0; identity < 34; ++identity) {
                GameState assigned = state;
                assignFlower(assigned.players[player].hand, identity);
                TileId assignedTile = tile == flowerTileId
                    ? static_cast<TileId>(assignedFlowerStart + identity) : tile;
                if (structurallyComplete(assigned, player, assignedTile, tsumo)) {
                    return true;
                }
            }
            return false;
        }
        Hand hand = state.players[player].hand;
        if (tsumo) {
            if (hand.drawn != tile) {
                return false;
            }
        } else {
            hand.concealed.push_back(tile);
        }
        try {
            if (!completionsFor(state, player, hand, tileType(tile)).empty()) {
                return true;
            }
            int source = !tsumo && state.reaction
                             ? state.reaction->discarder : player;
            WinContext context = winContext(state, player, source, tile, tsumo);
            if (context.jokerTile) {
                for (int identity = 0; identity < 34; ++identity) {
                    try {
                        if (!completionsWithJokerFor(state, player, hand, tile,
                                                     identity).empty()) {
                            return true;
                        }
                    } catch (const std::invalid_argument&) {
                        // This particular assigned identity cannot complete the hand.
                    }
                }
            }
            return false;
        } catch (const std::invalid_argument&) {
            return false;
        }
    }
    bool Game::isFuriten(const GameState& state, int player) const {
        if (player < 0 || player >= 4) {
            throw std::invalid_argument("Invalid player");
        }
        if (cardAvailable(state, player, haoHuiyuCard)) {
            return false;
        }
        const Player& p = state.players[player];
        if (!state.meldLegal[player]) {
            return false;
        }
        if (p.temporaryFuriten || p.riichiFuriten) {
            return true;
        }
        Hand hand = p.hand;
        if (hand.drawn) {
            hand.concealed.erase(
                std::find(hand.concealed.begin(), hand.concealed.end(), *hand.drawn));
            hand.drawn.reset();
        }
        std::vector<int> waits;
        try {
            waits = waitsFor(state, player, hand);
        } catch (const std::invalid_argument&) {
            return false;
        }
        std::vector<int> ordinaryWaits = waits;
        if (state.mode == GameMode::Saki &&
            cardAvailable(state, player, takeiHisaCard) && p.riichi) {
            for (int type = 0; type < 34; ++type) {
                if (state.hisaAdditionalWaits[player][type]) {
                    waits.push_back(type);
                }
            }
        }
        if (state.mode == GameMode::Saki) {
            std::array<bool, scoringTileIdCount> held{};
            for (TileId tile : hand.concealed) {
                held[tile] = true;
            }
            for (const Meld& meld : hand.melds) {
                for (TileId tile : meld.tiles) {
                    held[tile] = true;
                }
            }
            for (int type = 0; type < 34; ++type) {
                TileId offered = static_cast<TileId>(type * 4);
                while (offered < type * 4 + 4 && held[offered]) {
                    ++offered;
                }
                if (offered >= type * 4 + 4) {
                    continue;
                }
                Hand candidate = hand;
                candidate.concealed.push_back(offered);
                WinContext context = winContext(state, player, (player + 1) % 4,
                                                offered, false);
                if (!context.jokerTile) {
                    continue;
                }
                if (cardAvailable(state, player, anetaiToyoneCard) &&
                    state.toyoneChasingRiichi[player]) {
                    bool shiiaruWait = context.toyoneShiiaruRaotai && type < 27 &&
                        std::any_of(ordinaryWaits.begin(), ordinaryWaits.end(),
                                    [&](int wait) {
                                        return wait < 27 && wait % 9 == type % 9;
                                    });
                    if (!shiiaruWait) {
                        continue;
                    }
                }
                if (cardAvailable(state, player, miyanagaSakiCard) &&
                    state.reaction &&
                    state.reaction->rinshanTsumogiriTile == offered) {
                    continue;
                }
                for (int identity = 0; identity < 34; ++identity) {
                    try {
                        if (!completionsWithJokerFor(state, player, candidate,
                                                     offered, identity).empty()) {
                            bool tomoeOnlyDragon =
                                cardAvailable(state, player, karijukuTomoeCard) &&
                                p.riichi && type >= 31 && type <= 33 &&
                                std::find(ordinaryWaits.begin(), ordinaryWaits.end(), type) ==
                                    ordinaryWaits.end();
                            if (!tomoeOnlyDragon) {
                                waits.push_back(type);
                            }
                            break;
                        }
                    } catch (const std::invalid_argument&) {
                        continue;
                    }
                }
            }
        }
        return std::any_of(p.furitenTiles.begin(), p.furitenTiles.end(), [&](TileId tile) {
            return std::find(waits.begin(), waits.end(), tileType(tile)) != waits.end();
        });
    }
    bool Game::isFuriten(int player) const {
        return isFuriten(state_, player);
    }
    std::vector<WaitYakuPreview> Game::waitYakuPreview(int player,
                                                       bool assumeRiichi) const {
        if (player < 0 || player >= 4) {
            throw std::invalid_argument("Invalid player");
        }
        const Hand& hand = state_.players[player].hand;
        if (hand.drawn) {
            return {};
        }
        std::vector<WaitYakuPreview> result;
        for (int type : waitsFor(state_, player, hand)) {
            TileId tile = static_cast<TileId>(type * 4);
            while (tile < type * 4 + 4 &&
                   std::find(hand.concealed.begin(), hand.concealed.end(), tile) !=
                       hand.concealed.end()) {
                ++tile;
            }
            if (tile == type * 4 + 4) {
                result.push_back({type, true});
                continue;
            }
            WinContext context = winContext(state_, player, (player + 1) % 4,
                                            tile, false);
            context.riichi |= assumeRiichi;
            context.doubleRiichi = false;
            context.ippatsu = false;
            context.chankan = false;
            context.lastTile = false;
            context.heavenlyHand = false;
            context.earthlyHand = false;
            context.replacementDraw = false;
            try {
                result.push_back({type, !scoreWin(state_, context).eligible});
            } catch (const std::invalid_argument&) {
                result.push_back({type, true});
            }
        }
        return result;
    }
    bool Game::canTsumo(int player) const {
        if (player < 0 || player >= 4 || state_.phase != Phase::Discard ||
            player != state_.currentPlayer || !state_.players[player].hand.drawn) {
            return false;
        }
        TileId tile = *state_.players[player].hand.drawn;
        if (!structurallyComplete(state_, player, tile, true)) {
            return false;
        }
        Command command{Action::Win, player, tile};
        try {
            for (const std::shared_ptr<const ActionPolicy>& policy : policies_) {
                validatePolicy(state_, *policy, command);
            }
            return scoreWin(state_, winContext(state_, player, player, tile, true)).eligible;
        } catch (const std::exception&) {
            return false;
        }
    }
    std::vector<TileId> Game::legalKita(int player) const {
        std::vector<TileId> result;
        if (player < 0 || player >= 4 || state_.phase != Phase::Discard ||
            state_.currentPlayer != player || !cardAvailable(state_, player, sueharaKyoukoCard) ||
            !state_.wall.replacementAvailable() ||
            !state_.players[player].hand.drawn || !state_.meldLegal[player]) {
            return result;
        }
        const Hand& hand = state_.players[player].hand;
        for (TileId tile : hand.concealed) {
            if (tileType(tile) != 30) {
                continue;
            }
            if (state_.players[player].riichi) {
                Hand before = hand;
                before.concealed.erase(std::find(before.concealed.begin(),
                                                 before.concealed.end(), *before.drawn));
                before.drawn.reset();
                Hand after = hand;
                after.concealed.erase(std::find(after.concealed.begin(),
                                                after.concealed.end(), tile));
                after.drawn.reset();
                if (waitsFor(state_, player, before).empty() ||
                    waitsFor(state_, player, before) != waitsFor(state_, player, after)) {
                    continue;
                }
            }
            result.push_back(tile);
        }
        return result;
    }
    bool Game::canNineTerminals(int player) const {
        if (player < 0 || player >= 4 || state_.phase != Phase::Discard ||
            state_.currentPlayer != player || state_.openingInterrupted ||
            !state_.players[player].hand.drawn || !state_.players[player].discardHistory.empty() ||
            !state_.players[player].pond.empty() || !state_.players[player].hand.melds.empty()) {
            return false;
        }
        std::array<bool, 34> distinct{};
        int qualifyingTypes = 0;
        for (TileId id : state_.players[player].hand.concealed) {
            int type = cardTileType(state_, player, id);
            if (type >= 34) {
                continue;
            }
            if ((type >= 27 || type % 9 == 0 || type % 9 == 8) && !distinct[type]) {
                distinct[type] = true;
                ++qualifyingTypes;
            }
        }
        if (qualifyingTypes < 9) {
            return false;
        }
        try {
            for (const std::shared_ptr<const ActionPolicy>& policy : policies_) {
                validatePolicy(state_, *policy, {Action::NineTerminals, player, {}});
            }
        } catch (const std::exception&) {
            return false;
        }
        return true;
    }
    std::vector<Command> Game::legalKans(int player) const {
        std::vector<Command> result;
        if (player < 0 || player >= 4 || state_.phase != Phase::Discard ||
            state_.currentPlayer != player || !state_.players[player].hand.drawn ||
            (state_.yaeIishantenDeclared[player] && !state_.players[player].riichi) ||
            !state_.meldLegal[player] ||
            saeRestricts(state_, player) ||
            cardAvailable(state_, player, maseYuukoCard) ||
            !state_.wall.replacementAvailable() ||
            state_.activeIndicators + state_.pendingIndicators >= 5) {
            return result;
        }
        const Hand& hand = state_.players[player].hand;
        std::array<std::vector<TileId>, 34> tilesByType;
        for (TileId id : hand.concealed) {
            int type = cardTileType(state_, player, id);
            if (type < 34) {
                tilesByType[type].push_back(id);
            }
        }
        auto offer = [&](const Command& command) {
            try {
                for (const std::shared_ptr<const ActionPolicy>& policy : policies_) {
                    validatePolicy(state_, *policy, command);
                }
                result.push_back(command);
            } catch (const std::exception&) {
            }
        };
        for (const std::vector<TileId>& candidates : tilesByType) {
            if (candidates.size() < 4) {
                continue;
            }
            for (size_t a = 0; a + 3 < candidates.size(); ++a) {
                for (size_t b = a + 1; b + 2 < candidates.size(); ++b) {
                    for (size_t d = b + 1; d + 1 < candidates.size(); ++d) {
                        for (size_t e = d + 1; e < candidates.size(); ++e) {
                            std::vector<TileId> group = {candidates[a], candidates[b],
                                                         candidates[d], candidates[e]};
                            if (state_.players[player].riichi || state_.kinueBetPlaced[player]) {
                                if (std::find(group.begin(), group.end(), *hand.drawn) ==
                                    group.end()) {
                                    continue;
                                }
                                Hand before = hand;
                                before.concealed.erase(std::find(
                                    before.concealed.begin(), before.concealed.end(), *hand.drawn));
                                before.drawn.reset();
                                Hand after = hand;
                                for (TileId id : group) {
                                    after.concealed.erase(std::find(after.concealed.begin(),
                                                                    after.concealed.end(), id));
                                }
                                after.drawn.reset();
                                after.melds.push_back({MeldKind::Quad, group, true, {}, {}});
                                std::vector<int> originalWaits = waitsFor(state_, player, before);
                                if (originalWaits.empty() ||
                                    originalWaits != waitsFor(state_, player, after)) {
                                    continue;
                                }
                                offer({Action::Ankan, player, *hand.drawn, group});
                            } else {
                                for (TileId id : group) {
                                    offer({Action::Ankan, player, id, group});
                                }
                            }
                        }
                    }
                }
            }
        }
        for (int start = 0; cardAvailable(state_, player, shiratsukiShinoCard) &&
                            start < 27; ++start) {
            if (start % 9 > 5 || tilesByType[start].empty() ||
                tilesByType[start + 1].empty() || tilesByType[start + 2].empty() ||
                tilesByType[start + 3].empty()) {
                continue;
            }
            for (TileId first : tilesByType[start]) {
                for (TileId second : tilesByType[start + 1]) {
                    for (TileId third : tilesByType[start + 2]) {
                        for (TileId fourth : tilesByType[start + 3]) {
                            std::vector<TileId> group = {first, second, third, fourth};
                            Meld meld{MeldKind::SequenceQuad, group, true, {}, {}};
                            if (!handRules_->canOwnMeld(state_, player, meld)) {
                                continue;
                            }
                            if (state_.players[player].riichi) {
                                if (std::find(group.begin(), group.end(), *hand.drawn) ==
                                    group.end()) {
                                    continue;
                                }
                                Hand before = hand;
                                before.concealed.erase(std::find(before.concealed.begin(),
                                                                 before.concealed.end(),
                                                                 *hand.drawn));
                                before.drawn.reset();
                                Hand after = hand;
                                for (TileId id : group) {
                                    after.concealed.erase(std::find(after.concealed.begin(),
                                                                     after.concealed.end(), id));
                                }
                                after.drawn.reset();
                                after.melds.push_back(meld);
                                try {
                                    std::vector<int> originalWaits = waitsFor(state_, player, before);
                                    if (originalWaits.empty() ||
                                        originalWaits != waitsFor(state_, player, after)) {
                                        continue;
                                    }
                                } catch (const std::invalid_argument&) {
                                    continue;
                                }
                            }
                            offer({Action::Anchan, player, first, group});
                        }
                    }
                }
            }
        }
        if (!state_.players[player].riichi && !state_.kinueBetPlaced[player]) {
            for (const Meld& meld : hand.melds) {
                if (meld.kind != MeldKind::Triplet || meld.concealed) {
                    continue;
                }
                int type = cardTileType(state_, player, meld.tiles.front());
                for (TileId id : tilesByType[type]) {
                    offer({Action::Shouminkan, player, id});
                }
            }
            if (cardAvailable(state_, player, shiratsukiShinoCard)) {
                for (const Meld& meld : hand.melds) {
                    if (meld.kind != MeldKind::Sequence || meld.concealed ||
                        meld.tiles.size() != 3) {
                        continue;
                    }
                    for (TileId id : hand.concealed) {
                        std::array<int, 4> types = {tileType(meld.tiles[0]),
                                                    tileType(meld.tiles[1]),
                                                    tileType(meld.tiles[2]), tileType(id)};
                        std::sort(types.begin(), types.end());
                        if (types[0] < 27 && types[0] % 9 <= 5 &&
                            types[0] / 9 == types[3] / 9 &&
                            types[1] == types[0] + 1 &&
                            types[2] == types[0] + 2 &&
                            types[3] == types[0] + 3) {
                            Meld upgraded = meld;
                            upgraded.kind = MeldKind::SequenceQuad;
                            upgraded.tiles.push_back(id);
                            if (handRules_->canOwnMeld(state_, player, upgraded)) {
                                offer({Action::Shouminchan, player, id, meld.tiles});
                            }
                        }
                    }
                }
            }
        }
        return result;
    }
    std::vector<Command> Game::legalShouminpons(int player) const {
        std::vector<Command> result;
        if (player < 0 || player >= 4 || state_.phase != Phase::Discard ||
            state_.currentPlayer != player || state_.players[player].riichi ||
            saeRestricts(state_, player) ||
            !state_.meldLegal[player] ||
            !cardAvailable(state_, player, kakuraKurumiCard)) {
            return result;
        }
        const Hand& hand = state_.players[player].hand;
        for (const Meld& meld : hand.melds) {
            if (meld.kind != MeldKind::Pair) {
                continue;
            }
            for (TileId tile : hand.concealed) {
                if (tileType(tile) != tileType(meld.tiles.front())) {
                    continue;
                }
                Command command{Action::Shouminpon, player, tile};
                try {
                    for (const std::shared_ptr<const ActionPolicy>& policy : policies_) {
                        validatePolicy(state_, *policy, command);
                    }
                    result.push_back(command);
                } catch (const std::exception&) {
                }
            }
        }
        return result;
    }
    std::vector<TileId> Game::legalFaceDownDiscards(int player) const {
        std::vector<TileId> result;
        if (player < 0 || player >= 4 || state_.phase != Phase::Discard ||
            state_.currentPlayer != player ||
            state_.mode != GameMode::Saki) {
            return result;
        }
        const Hand& hand = state_.players[player].hand;
        for (TileId tile : hand.concealed) {
            if (tile == flowerTileId) {
                continue;
            }
            if (!faceDownAllowed(state_, player, tile, policies_)) {
                continue;
            }
            if (((state_.players[player].riichi || state_.kinueBetPlaced[player]) &&
                 hand.drawn != tile) ||
                std::find(state_.forbiddenDiscards.begin(), state_.forbiddenDiscards.end(),
                          tileType(tile)) != state_.forbiddenDiscards.end()) {
                continue;
            }
            Command command{Action::DiscardFaceDown, player, tile};
            try {
                for (const std::shared_ptr<const ActionPolicy>& policy : policies_) {
                    validatePolicy(state_, *policy, command);
                }
                result.push_back(tile);
            } catch (const std::exception&) {
            }
        }
        return result;
    }
    std::vector<TileId> Game::legalRiichiDiscards(int player,
                                                 const std::string& choice) const {
        std::vector<TileId> result;
        if (player < 0 || player >= 4 || state_.phase != Phase::Discard ||
            state_.currentPlayer != player || state_.players[player].riichi ||
            cardAvailable(state_, player, haoHuiyuCard) ||
            state_.wall.live().size() < 4) {
            return result;
        }
        int score = state_.players[player].score;
        bool saeChoice = choice.size() == 5 && choice.rfind("sae:", 0) == 0 &&
                         choice[4] >= '0' && choice[4] <= '3' &&
                         choice[4] - '0' != player &&
                         cardAvailable(state_, player, usuzawaSaeCard);
        bool ordinary = (choice.empty() || saeChoice) && score >= 1000;
        bool hanada = choice == "hanada:half" && score >= 0 &&
                      cardAvailable(state_, player, hanadaKirameCard);
        bool inazuma = choice == "ikeda:inazuma" && score >= 5000 &&
                       cardAvailable(state_, player, ikedaKanaCard) &&
                       !state_.ikedaInazumaUsed[player] &&
                       strictlyLast(state_, player);
        if (!ordinary && !hanada && !inazuma) {
            return result;
        }
        const Hand& hand = state_.players[player].hand;
        if (!hand.drawn || std::any_of(hand.melds.begin(), hand.melds.end(), [](const Meld& meld) {
                return !meld.concealed;
            })) {
            return result;
        }
        for (TileId tile : hand.concealed) {
            if (tile == flowerTileId) {
                continue;
            }
            if (state_.kinueBetPlaced[player] && hand.drawn != tile) {
                continue;
            }
            if (std::find(state_.forbiddenDiscards.begin(), state_.forbiddenDiscards.end(),
                          tileType(tile)) != state_.forbiddenDiscards.end()) {
                continue;
            }
            Hand after = hand;
            after.concealed.erase(std::find(after.concealed.begin(), after.concealed.end(), tile));
            after.drawn.reset();
            if (waitsFor(state_, player, after).empty()) {
                continue;
            }
            Command command{Action::Riichi, player, tile};
            try {
                for (const std::shared_ptr<const ActionPolicy>& policy : policies_) {
                    validatePolicy(state_, *policy, command);
                }
                result.push_back(tile);
            } catch (const std::exception&) {
            }
        }
        return result;
    }
    std::vector<TileId> Game::legalTenpaiDeclarationDiscards(int player) const {
        std::vector<TileId> result;
        if (player < 0 || player >= 4 || state_.phase != Phase::Discard ||
            state_.currentPlayer != player || state_.makoTenpaiDeclared[player] ||
            state_.players[player].riichi ||
            !makoRequiresTenpaiDeclaration(state_, player)) {
            return result;
        }
        const Hand& hand = state_.players[player].hand;
        for (TileId tile : hand.concealed) {
            if ((state_.kinueBetPlaced[player] && hand.drawn != tile) ||
                std::find(state_.forbiddenDiscards.begin(),
                          state_.forbiddenDiscards.end(), tileType(tile)) !=
                    state_.forbiddenDiscards.end()) {
                continue;
            }
            Hand after = hand;
            after.concealed.erase(
                std::find(after.concealed.begin(), after.concealed.end(), tile));
            after.drawn.reset();
            if (cardAvailable(state_, player, haoHuiyuCard) &&
                (!state_.haoSuit[player] ||
                 std::any_of(after.concealed.begin(), after.concealed.end(),
                             [&](TileId owned) {
                                 int type = tileType(owned);
                                 return type < 27 && type / 9 == *state_.haoSuit[player];
                             }) ||
                 std::any_of(after.melds.begin(), after.melds.end(),
                             [&](const Meld& meld) {
                                 return std::any_of(meld.tiles.begin(),
                                                    meld.tiles.end(), [&](TileId owned) {
                                     int type = tileType(owned);
                                     return type < 27 && type / 9 == *state_.haoSuit[player];
                                 });
                             }))) {
                continue;
            }
            if (!waitsFor(state_, player, after).empty()) {
                result.push_back(tile);
            }
        }
        return result;
    }
    WinContext Game::winContext(const GameState& state, int winner, int source, TileId tile,
                                bool tsumo) const {
        WinContext context;
        context.winner = winner;
        context.source = source;
        context.tsumo = tsumo;
        context.winningTile = tile;
        context.dealer = state.dealer;
        context.roundWind = state.roundWind;
        context.seatWind = 27 + (winner - state.dealer + 4) % 4;
        context.replacementDraw = tsumo && state.replacementDraw;
        if (tsumo && !state.openingInterrupted &&
            state.players[winner].discardHistory.empty()) {
            bool priorTurnDecision = std::any_of(
                state.history.begin(), state.history.end(), [](const Event& event) {
                    Action action = event.command.action;
                    return action != Action::Draw && action != Action::Pass &&
                           action != Action::Choose && action != Action::Prevent &&
                           action != Action::ShowTenpai;
                });
            bool priorDiscard = std::any_of(
                state.players.begin(), state.players.end(), [](const Player& player) {
                    return !player.discardHistory.empty();
                });
            bool firstActor = state.hirokoHaipaiPassed
                ? state.mode == GameMode::Saki && winner == (state.dealer + 1) % 4
                : winner == state.dealer;
            context.heavenlyHand = !priorTurnDecision && !priorDiscard && firstActor;
            context.earthlyHand = priorDiscard &&
                (state.mode == GameMode::Saki || winner != state.dealer);
        }
        context.chankan = !tsumo && state.reaction &&
            state.reaction->kind != ReactionKind::Discard &&
            state.reaction->kind != ReactionKind::Kita;
        if (cardAvailable(state, winner, sueharaKyoukoCard)) {
            context.kitaDora = static_cast<int>(state.kitaTiles[winner].size());
        }
        context.lastTile = tsumo ? state.lastLiveDraw
                                 : (state.reaction && state.reaction->lastLiveTile);
        if (context.lastTile && cardAvailable(state, winner, amaeKoromoCard)) {
            Hand before = state.players[winner].hand;
            if (before.drawn) {
                before.concealed.erase(std::find(before.concealed.begin(),
                                                 before.concealed.end(), *before.drawn));
                before.drawn.reset();
            }
            if (!waitsFor(state, winner, before).empty()) {
                context.jokerTile = tile;
            }
        }
        context.riichi = state.players[winner].riichi;
        context.riichi |= cardAvailable(state, winner, toyoukoMomokoCard) &&
                          closedHand(state.players[winner].hand);
        bool toyone = cardAvailable(state, winner, anetaiToyoneCard);
        context.toyoneChasingRiichi = toyone &&
            state.toyoneChasingRiichi[winner];
        context.toyoneShiiaruRaotai = toyone &&
            state.players[winner].hand.melds.size() == 4 &&
            std::all_of(state.players[winner].hand.melds.begin(),
                        state.players[winner].hand.melds.end(),
                        [](const Meld& meld) { return !meld.concealed; });
        context.toyoneRiichiDiscard = toyone && !tsumo &&
            state.players[source].riichi;
        context.toyonePotHan = static_cast<int>(tableBets(state) / 1000);
        context.mokoShiisuupuutaa = mokoComplete(state, winner, tile, tsumo);
        context.yaeDrawRiichi = cardAvailable(state, winner, yaeKobashiriCard) &&
                                state.yaeDrawRiichi[winner];
        if (!tsumo && context.toyoneRiichiDiscard &&
            context.toyoneChasingRiichi) {
            context.jokerTile = tile;
        }
        if (context.toyoneShiiaruRaotai && tileType(tile) < 27) {
            Hand before = state.players[winner].hand;
            if (before.drawn) {
                before.concealed.erase(std::find(before.concealed.begin(),
                                                 before.concealed.end(), *before.drawn));
                before.drawn.reset();
            }
            std::vector<int> waits = waitsFor(state, winner, before);
            if (std::any_of(waits.begin(), waits.end(), [&](int wait) {
                    return wait < 27 && wait % 9 == tileType(tile) % 9;
                })) {
                context.jokerTile = tile;
            }
        }
        context.toukaDealerPayment = context.riichi &&
            cardAvailable(state, winner, ryuumonbuchiToukaCard);
        context.haoCard = cardAvailable(state, winner, haoHuiyuCard);
        context.doubleRiichi = state.players[winner].doubleRiichi;
        context.ippatsu = state.players[winner].ippatsu;
        context.yoshikoUumensai =
            cardAvailable(state, winner, kainouYoshikoCard) &&
            hasUumensai(state, winner, tile, tsumo);
        if (cardAvailable(state, winner, sagimoriArataCard)) {
            Hand before = state.players[winner].hand;
            if (before.drawn) {
                before.concealed.erase(std::find(before.concealed.begin(),
                                                 before.concealed.end(), *before.drawn));
                before.drawn.reset();
            }
            int sides = static_cast<int>(waitsFor(state, winner, before).size());
            context.arataWaitHan = std::max(0, sides - 2);
        }
        if (cardAvailable(state, winner, karijukuTomoeCard) && context.riichi &&
            tileType(tile) >= 31 && tileType(tile) <= 33) {
            context.jokerTile = tile;
        }
        if (cardAvailable(state, winner, takeiHisaCard)) {
            Hand before = state.players[winner].hand;
            if (before.drawn) {
                before.concealed.erase(std::find(before.concealed.begin(),
                                                 before.concealed.end(), *before.drawn));
                before.drawn.reset();
            }
            std::vector<int> waits = waitsFor(state, winner, before);
            context.hisaSingleWait = waits.size() == 1;
            if (state.players[winner].riichi &&
                state.hisaAdditionalWaits[winner][tileType(tile)]) {
                context.jokerTile = tile;
            }
        }
        if (tsumo && cardAvailable(state, winner, ryuumonbuchiToukaCard) &&
            state.toukaGuaranteedTile[winner] == tile) {
            context.jokerTile = tile;
        }
        if (!tsumo && cardAvailable(state, winner, atagoHiroeCard) &&
            state.reaction && state.reaction->kind == ReactionKind::Discard &&
            state.reaction->discarder == source &&
            state.hiroeIppatsuDraw[source] == tile &&
            (state.hiroeIppatsuEligible[source] & (1u << winner)) &&
            !state.players[source].pond.empty() &&
            state.players[source].pond.back().tsumogiri) {
            context.jokerTile = tile;
        }
        if (tsumo && state.kinueBetPlaced[winner] &&
            cardAvailable(state, winner, atagoKinueCard) &&
            std::any_of(state.setAside.begin(), state.setAside.end(),
                        [&](const SetAsideTile& reserved) {
                            return reserved.owner == winner &&
                                   tileType(reserved.tile) == tileType(tile);
                        })) {
            context.jokerTile = tile;
        }
        if (cardAvailable(state, winner, miyanagaSakiCard) &&
            ((tsumo && context.replacementDraw) ||
             (!tsumo && state.reaction &&
              state.reaction->kind == ReactionKind::Discard &&
              state.reaction->rinshanTsumogiriTile == tile))) {
            context.jokerTile = tile;
        }
        if (cardAvailable(state, winner, matsumiKuroCard)) {
            context.kuroDoraMultiplier = state.kuroDoraLost[winner] ? 0 : 2;
        }
        for (const std::shared_ptr<const ActionPolicy>& policy : policies_) {
            if (policyAvailable(state, winner, *policy) &&
                policy->guaranteesWinningTile(state, winner, context)) {
                context.jokerTile = tile;
                break;
            }
        }
        for (int index = 0; index < state.activeIndicators; ++index) {
            context.doraIndicators.push_back(state.wall.indicator(index));
        }
        std::vector<std::pair<TileId, TileId>> kanbaraPairs =
            kanbaraIndicatorPairs(state, winner);
        for (const std::pair<TileId, TileId>& pair : kanbaraPairs) {
            context.doraIndicators.push_back(pair.first);
        }
        bool shizunoActive = false;
        for (int player = 0; player < 4; ++player) {
            shizunoActive |= cardAvailable(state, player, takakamoShizunoCard);
        }
        if ((context.riichi || context.yoshikoUumensai ||
             context.toyoneShiiaruRaotai || context.mokoShiisuupuutaa) &&
            (!shizunoActive ||
                               cardAvailable(state, winner, takakamoShizunoCard))) {
            for (int index = 0; index < state.activeIndicators; ++index) {
                context.uraIndicators.push_back(state.wall.uraIndicator(index));
            }
            for (const std::pair<TileId, TileId>& pair : kanbaraPairs) {
                context.uraIndicators.push_back(pair.second);
            }
            if (cardAvailable(state, winner, takakamoShizunoCard)) {
                context.shizunoExtraUra = true;
                for (int extra = 0; extra < 2; ++extra) {
                    size_t index = static_cast<size_t>(state.activeIndicators + extra);
                    if (index < 5) {
                        context.uraIndicators.push_back(state.wall.uraIndicator(index));
                    } else if (index - 5 < state.wall.live().size()) {
                        context.uraIndicators.push_back(state.wall.live()[index - 5]);
                    }
                }
            }
            for (int extra = 0; extra < state.hanadaExtraUra[winner]; ++extra) {
                size_t index = static_cast<size_t>(state.activeIndicators + extra);
                if (index < 5) {
                    context.uraIndicators.push_back(state.wall.uraIndicator(index));
                    ++context.hanadaExtraUra;
                } else {
                    size_t fromEnd = 2 * (index - 5) + 2;
                    const std::vector<TileId>& live = state.wall.live();
                    if (fromEnd > live.size()) {
                        break;
                    }
                    context.uraIndicators.push_back(live[live.size() - fromEnd]);
                    ++context.hanadaExtraUra;
                }
            }
        }
        return context;
    }
    ScoreResult Game::scoreWin(const GameState& state, WinContext context) const {
        if (cardAvailable(state, context.winner, shimizudaniRyuukaCard) &&
            (!state.ryuukaPrepared[context.winner] ||
             !state.ryuukaReserve[context.winner].empty())) {
            return {};
        }
        if (hasFlower(state.players[context.winner].hand)) {
            if (!cardAvailable(state, context.winner, niemannLottaCard)) {
                return {};
            }
            ScoreResult best;
            std::tuple<long long, int, int, int, int> bestRank{-1, -1, -1,
                                                               -1, -34};
            for (int identity = 0; identity < 34; ++identity) {
                GameState assigned = state;
                assignFlower(assigned.players[context.winner].hand, identity);
                WinContext assignedContext = context;
                if (assignedContext.winningTile == flowerTileId) {
                    assignedContext.winningTile =
                        static_cast<TileId>(assignedFlowerStart + identity);
                }
                if (assignedContext.jokerTile == flowerTileId) {
                    assignedContext.jokerTile = assignedContext.winningTile;
                }
                try {
                    ScoreResult candidate = scoreWin(assigned, assignedContext);
                    if (!candidate.eligible) {
                        continue;
                    }
                    long long receipt = 0;
                    for (const Payment& payment :
                         scoring_->settle(assigned, assignedContext, candidate)) {
                        receipt += payment.points;
                    }
                    std::tuple<long long, int, int, int, int> rank{
                        receipt, candidate.yakuman, candidate.han, candidate.fu,
                        -identity};
                    if (rank > bestRank) {
                        bestRank = rank;
                        candidate.flowerIdentity = identity;
                        best = std::move(candidate);
                    }
                } catch (const std::invalid_argument&) {
                }
            }
            return best;
        }
        if (cardAvailable(state, context.winner, sueharaKyoukoCard)) {
            const Hand& hand = state.players[context.winner].hand;
            auto forbidden = [](TileId tile) {
                int type = tileType(tile);
                return type >= 1 && type <= 7;
            };
            if (std::any_of(hand.concealed.begin(), hand.concealed.end(), forbidden) ||
                std::any_of(hand.melds.begin(), hand.melds.end(), [&](const Meld& meld) {
                    return std::any_of(meld.tiles.begin(), meld.tiles.end(), forbidden);
                }) || (context.winningTile && forbidden(*context.winningTile))) {
                return {};
            }
        }
        if (cardAvailable(state, context.winner, haoHuiyuCard) &&
            (!state.haoSuit[context.winner] ||
             haoOwnsDeclaredSuit(state, context.winner) ||
             (context.winningTile && tileType(*context.winningTile) < 27 &&
              tileType(*context.winningTile) / 9 == *state.haoSuit[context.winner]))) {
            return {};
        }
        if (state.mode == GameMode::Saki) {
            bool prohibited = false;
            bool overridden = false;
            for (const std::shared_ptr<const ActionPolicy>& policy : policies_) {
                std::vector<int> owners;
                if (policy->sourceCard()) {
                    for (int owner = 0; owner < 4; ++owner) {
                        if (policyAvailable(state, owner, *policy)) {
                            owners.push_back(owner);
                        }
                    }
                } else {
                    owners.push_back(context.winner);
                }
                for (int owner : owners) {
                    if (policy->prohibitsWin(state, owner, context)) {
                        prohibited = true;
                    }
                    if (owner == context.winner && context.jokerTile &&
                        policy->guaranteesWinningTile(state, owner, context) &&
                        policy->overridesWinProhibition(state, owner, context)) {
                        overridden = true;
                    }
                }
            }
            if (prohibited && !overridden) {
                return {};
            }
        }
        ScoreResult score = scoring_->score(state, context);
        if (score.eligible && score.yakuman == 0 &&
            score.limit != Limit::CountedYakuman) {
            const Hand& hand = state.players[context.winner].hand;
            auto containsType = [&](int type) {
                if (std::any_of(hand.concealed.begin(), hand.concealed.end(),
                                [&](TileId id) { return tileType(id) == type; })) {
                    return true;
                }
                if (std::any_of(hand.melds.begin(), hand.melds.end(),
                                [&](const Meld& meld) {
                                    return std::any_of(meld.tiles.begin(), meld.tiles.end(),
                                                       [&](TileId id) {
                                                           return tileType(id) == type;
                                                       });
                                })) {
                    return true;
                }
                return !context.tsumo && context.winningTile &&
                       tileType(*context.winningTile) == type;
            };
            for (int choe = 0; choe < 4; ++choe) {
                int seatWind = 27 + (choe - state.dealer + 4) % 4;
                if (choe != context.winner &&
                    cardAvailable(state, choe, choeMyeonghwaCard) &&
                    containsType(seatWind)) {
                    score.eligible = false;
                    break;
                }
            }
        }
        if (cardAvailable(state, context.winner, shirouzuMairuCard) &&
            score.han < state.mairuExtraTurns[context.winner] + 1) {
            score.eligible = false;
        }
        return score;
    }
    std::optional<HitomiValue> Game::hitomiTenpaiValue(int player) const {
        if (player < 0 || player >= 4 || state_.phase != Phase::Ended ||
            !cardAvailable(state_, player, ezakiHitomiCard)) {
            return std::nullopt;
        }
        const Hand& hand = state_.players[player].hand;
        std::vector<int> waits;
        try {
            waits = waitsFor(state_, player, hand);
        } catch (const std::invalid_argument&) {
            return std::nullopt;
        }
        std::optional<HitomiValue> best;
        for (int type : waits) {
            for (int copy = 0; copy < 4; ++copy) {
                TileId tile = static_cast<TileId>(4 * type + copy);
                if (std::find(hand.concealed.begin(), hand.concealed.end(), tile) !=
                        hand.concealed.end() ||
                    std::any_of(hand.melds.begin(), hand.melds.end(),
                                [&](const Meld& meld) {
                                    return std::find(meld.tiles.begin(), meld.tiles.end(),
                                                     tile) != meld.tiles.end();
                                })) {
                    continue;
                }
                GameState candidate = state_;
                candidate.wins.clear();
                candidate.reaction.reset();
                candidate.players[player].hand.concealed.push_back(tile);
                candidate.players[player].hand.drawn = tile;
                candidate.players[player].ippatsu = false;
                candidate.replacementDraw = false;
                candidate.lastLiveDraw = false;
                candidate.hitomiPriorN[player] = 0;
                candidate.hitomiPriorPayments[player].clear();
                try {
                    settleWin(candidate, player, player, tile, true,
                              std::nullopt, true);
                } catch (const std::invalid_argument&) {
                    continue;
                }
                HitomiValue value;
                for (const Payment& payment : candidate.wins.back().payments) {
                    if (payment.to == player) {
                        if (value.total > std::numeric_limits<int>::max() -
                                              payment.points) {
                            throw std::overflow_error("Hitomi shown value overflow");
                        }
                        value.total += payment.points;
                        value.payments.push_back(payment);
                    }
                }
                if (!best || value.total > best->total) {
                    best = std::move(value);
                }
            }
        }
        return best;
    }
    void Game::recordPaoOnCall(GameState& state, const Command& command, int source) const {
        if (command.action != Action::Pon && command.action != Action::Daiminkan &&
            command.action != Action::Chan) {
            return;
        }
        const Hand& hand = state.players[command.player].hand;
        auto visibleSets = [&](int first, int last) {
            int count = 0;
            for (const Meld& meld : hand.melds) {
                if ((meld.kind == MeldKind::Triplet || meld.kind == MeldKind::Quad) &&
                    tileType(meld.tiles.front()) >= first && tileType(meld.tiles.front()) <= last) {
                    ++count;
                }
            }
            return count;
        };
        int type = tileType(*command.tile);
        if (command.action != Action::Chan && type >= 31 && type <= 33 &&
            visibleSets(31, 33) == 2) {
            state.paoLiabilities.push_back({command.player, source, PaoKind::Daisangen});
        }
        if (command.action != Action::Chan && type >= 27 && type <= 30 &&
            visibleSets(27, 30) == 3) {
            state.paoLiabilities.push_back({command.player, source, PaoKind::Daisuushii});
        }
        if ((command.action == Action::Daiminkan || command.action == Action::Chan) &&
            std::count_if(hand.melds.begin(), hand.melds.end(), [](const Meld& meld) {
                return meld.kind == MeldKind::Quad || meld.kind == MeldKind::SequenceQuad;
            }) == 3) {
            state.paoLiabilities.push_back({command.player, source, PaoKind::Suukantsu});
        }
    }
    void Game::awardNelly(GameState& state, int player) const {
        if (state.nellyPotRecipient) {
            return;
        }
        state.nellyPotRecipient = player;
        state.nellyRiichiPotAward = state.riichiPot;
        state.nellyCardBetPotAward = state.cardBetPot;
        state.players[player].score += state.riichiPot + state.cardBetPot;
        state.riichiPot = 0;
        state.cardBetPot = 0;
        for (int payer = 0; payer < 4; ++payer) {
            if (payer == player) {
                continue;
            }
            state.players[payer].score -= 1000;
            state.players[player].score += 1000;
            state.nellyPayments.push_back({payer, player, 1000});
        }
    }
    void Game::settleWin(GameState& state, int winner, int source, TileId tile, bool tsumo,
                         std::optional<TileId> historicalRonTile,
                         bool guaranteedOnly, bool firstRonInGroup) const {
        WinContext context = winContext(state, winner, source, tile, tsumo);
        if (guaranteedOnly) {
            context.uraIndicators.clear();
            context.ippatsu = false;
            context.lastTile = false;
            context.replacementDraw = false;
            context.chankan = false;
        }
        context.hiroeFuritenRon = !tsumo && state.players[winner].riichi &&
            cardAvailable(state, winner, atagoHiroeCard) && isFuriten(state, winner);
        if (historicalRonTile) {
            context.historicalRonTile = historicalRonTile;
            context.lastTile = false;
        }
        ScoreResult score = scoreWin(state, context);
        if (!score.eligible) {
            throw std::invalid_argument("Winning hand has no yaku");
        }
        if (!tsumo && cardAvailable(state, source, nellyVirsaladzeCard)) {
            awardNelly(state, source);
        }
        std::vector<Payment> payments;
        std::vector<PaoKind> appliedPao;
        int liableUnits = 0;
        int soleLiable = -1;
        if (score.yakuman > 0 && !(tsumo && context.haoCard)) {
            if (score.basePoints % score.yakuman != 0) {
                throw std::logic_error("Yakuman value cannot be divided for pao");
            }
            int unitBase = score.basePoints / score.yakuman;
            for (const PaoLiability& liability : state.paoLiabilities) {
                if (liability.beneficiary != winner) {
                    continue;
                }
                const char* name = liability.kind == PaoKind::Daisangen    ? "daisangen"
                                   : liability.kind == PaoKind::Daisuushii ? "daisuushii"
                                                                           : "suukantsu";
                std::vector<Yaku>::const_iterator yaku =
                    std::find_if(score.yaku.begin(), score.yaku.end(), [&](const Yaku& item) {
                        return item.name == name && item.yakuman > 0;
                    });
                if (yaku == score.yaku.end()) {
                    continue;
                }
                ScoreResult component = score;
                component.yaku = {*yaku};
                component.yakuman = yaku->yakuman;
                component.basePoints = unitBase * yaku->yakuman;
                std::vector<Payment> normal = scoring_->settle(state, context, component);
                int points = 0;
                for (const Payment& payment : normal) {
                    points += payment.points;
                }
                if (tsumo || liability.liablePlayer == source) {
                    payments.push_back({liability.liablePlayer, winner, points});
                } else {
                    int liableShare = points / 2;
                    payments.push_back({liability.liablePlayer, winner, liableShare});
                    payments.push_back({source, winner, points - liableShare});
                }
                liableUnits += yaku->yakuman;
                soleLiable = liability.liablePlayer;
                appliedPao.push_back(liability.kind);
            }
        }
        if (liableUnits > score.yakuman) {
            throw std::logic_error("Pao exceeds scored yakuman");
        }
        if (liableUnits == 0) {
            payments = scoring_->settle(state, context, score);
        } else if (liableUnits < score.yakuman) {
            ScoreResult remainder = score;
            remainder.yakuman -= liableUnits;
            remainder.basePoints -= score.basePoints / score.yakuman * liableUnits;
            for (PaoKind kind : appliedPao) {
                const char* name = kind == PaoKind::Daisangen    ? "daisangen"
                                   : kind == PaoKind::Daisuushii ? "daisuushii"
                                                                 : "suukantsu";
                remainder.yaku.erase(std::remove_if(remainder.yaku.begin(), remainder.yaku.end(),
                                                    [&](const Yaku& item) {
                                                        return item.name == name;
                                                    }),
                                     remainder.yaku.end());
            }
            std::vector<Payment> ordinary = scoring_->settle(state, context, remainder);
            payments.insert(payments.end(), ordinary.begin(), ordinary.end());
        }
        // Pao can produce several hand-value components from the same payer.
        // Combine them before adding honba and applying win-payment modifiers.
        std::vector<Payment> combinedPayments;
        auto addCombinedPayment = [&](const Payment& addition) {
            std::vector<Payment>::iterator existing =
                std::find_if(combinedPayments.begin(), combinedPayments.end(),
                             [&](const Payment& payment) {
                                 return payment.from == addition.from &&
                                        payment.to == addition.to;
                             });
            if (existing == combinedPayments.end()) {
                combinedPayments.push_back(addition);
            } else {
                if (existing->points > std::numeric_limits<int>::max() - addition.points) {
                    throw std::overflow_error("Combined win payment overflow");
                }
                existing->points += addition.points;
            }
        };
        for (const Payment& payment : payments) {
            addCombinedPayment(payment);
        }
        if (state.honbaCount > 0) {
            int multiplier = cardAvailable(state, winner, miyanagaTeruCard)
                                 ? std::max(score.han, 1) : 1;
            if (cardAvailable(state, winner, miyanagaTeruCard) &&
                score.yakuman > 0 && multiplier < 13 * score.yakuman) {
                multiplier = 13 * score.yakuman;
            }
            if (state.honbaCount > std::numeric_limits<int>::max() / (300 * multiplier)) {
                throw std::overflow_error("Teru honba payment overflow");
            }
            if (tsumo) {
                if (appliedPao.size() == 1 && liableUnits == score.yakuman) {
                    addCombinedPayment({soleLiable, winner,
                                        300 * state.honbaCount * multiplier});
                } else {
                    for (int player = 0; player < 4; ++player) {
                        if (player != winner) {
                            addCombinedPayment({player, winner,
                                (context.haoCard ? 300 : 100) *
                                    state.honbaCount * multiplier});
                        }
                    }
                }
            } else if (firstRonInGroup) {
                addCombinedPayment({source, winner,
                                    300 * state.honbaCount * multiplier});
            }
        }
        payments = std::move(combinedPayments);
        if (tsumo) {
            payments.erase(std::remove_if(payments.begin(), payments.end(),
                [&](const Payment& payment) {
                    return state.retired[payment.from];
                }), payments.end());
        }
        if (tsumo && cardAvailable(state, winner, mayaYukikoCard)) {
            for (Payment& payment : payments) {
                if (state.mayaChiiSources[winner] & (1u << payment.from)) {
                    if (payment.points > std::numeric_limits<int>::max() / 2) {
                        throw std::overflow_error("Maya payment overflow");
                    }
                    payment.points *= 2;
                }
            }
        }
        if (cardAvailable(state, winner, takeiHisaCard) &&
            hisaHellPair(state, winner, score, tile)) {
            for (Payment& payment : payments) {
                if (payment.points > std::numeric_limits<int>::max() / 2) {
                    throw std::overflow_error("Hisa hell-pair payment overflow");
                }
                payment.points *= 2;
            }
        }
        if (tsumo) {
            int adjustment = static_cast<int>(500 * (tableBets(state) / 1000));
            bool narukaWins = cardAvailable(state, winner, motouchiNarukaCard);
            bool narukaOpposes = false;
            for (int player = 0; player < 4; ++player) {
                narukaOpposes |= player != winner &&
                                 cardAvailable(state, player, motouchiNarukaCard);
            }
            if (narukaWins || narukaOpposes) {
                if (narukaWins) {
                    for (int payer = 0; payer < 4; ++payer) {
                        if (payer != winner && adjustment > 0) {
                            payments.push_back({payer, winner, adjustment});
                        }
                    }
                } else {
                    std::array<int, 4> remaining{};
                    remaining.fill(adjustment);
                    for (Payment& payment : payments) {
                        int reduction = std::min(payment.points, remaining[payment.from]);
                        payment.points -= reduction;
                        remaining[payment.from] -= reduction;
                    }
                    payments.erase(std::remove_if(payments.begin(), payments.end(),
                                                  [](const Payment& payment) {
                                                      return payment.points == 0;
                                                  }), payments.end());
                }
            }
        }
        doubleDuelPayments(state, payments);
        if (cardAvailable(state, winner, tsujigaitoSatohaCard)) {
            bool threatened = false;
            for (int opponent = 0; opponent < 4; ++opponent) {
                threatened |= opponent != winner && state.players[opponent].ippatsu;
            }
            if (threatened) {
                for (Payment& payment : payments) {
                    if (payment.points > std::numeric_limits<int>::max() / 2) {
                        throw std::overflow_error("Satoha ippatsu payment overflow");
                    }
                    payment.points *= 2;
                }
            }
        }
        if (cardAvailable(state, winner, jindaiKomakiCard) &&
            state.komakiRevealed[winner]) {
            for (Payment& payment : payments) {
                if (payment.points > std::numeric_limits<int>::max() / 2) {
                    throw std::overflow_error("Komaki payment overflow");
                }
                payment.points *= 2;
            }
        }
        if (!tsumo && cardAvailable(state, source, yoshitomeMiharuCard) &&
            state.miharuSuit[source] && tileType(tile) < 27 &&
            tileType(tile) / 9 == *state.miharuSuit[source]) {
            for (Payment& payment : payments) {
                if (payment.from == source) {
                    payment.points = static_cast<int>(
                        ((static_cast<long long>(payment.points) + 199) / 200) * 100);
                }
            }
        }
        if (tsumo) {
            for (int payer = 0; payer < 4; ++payer) {
                if (payer == winner ||
                    !cardAvailable(state, payer, atagoHiroeCard) ||
                    !closedHand(state.players[payer].hand)) {
                    continue;
                }
                int remaining = 1000 * std::max(0,
                    handRules_->distance(state.players[payer].hand));
                for (Payment& payment : payments) {
                    if (payment.from == payer) {
                        payment.points = std::min(payment.points, remaining);
                        remaining -= payment.points;
                    }
                }
            }
            payments.erase(std::remove_if(payments.begin(), payments.end(),
                                          [](const Payment& payment) {
                                              return payment.points == 0;
                                          }), payments.end());
        }
        size_t kanbaraPaymentCount = payments.size();
        if (cardAvailable(state, winner, iwadateYuanCard) &&
            score.yuanBonusItems > 0) {
            std::array<bool, 4> payers{};
            for (const Payment& payment : payments) {
                payers[payment.from] = true;
            }
            for (int payer = 0; payer < 4; ++payer) {
                if (payers[payer]) {
                    payments.push_back({payer, winner, 1000 * score.yuanBonusItems});
                }
            }
        }
        if (cardAvailable(state, winner, yaeKobashiriCard) &&
            state.yaeMarkedPlayer[winner]) {
            for (Payment& payment : payments) {
                if (payment.from == *state.yaeMarkedPlayer[winner] &&
                    payment.to == winner) {
                    if (payment.points > std::numeric_limits<int>::max() / 2) {
                        throw std::overflow_error("Yae marked payment overflow");
                    }
                    payment.points *= 2;
                }
            }
        }
        if (!guaranteedOnly && cardAvailable(state, winner, ezakiHitomiCard) &&
            state.hitomiPriorN[winner] > 0) {
            long long currentTotal = 0;
            for (const Payment& payment : payments) {
                if (payment.to == winner) {
                    currentTotal += payment.points;
                }
            }
            if (currentTotal < state.hitomiPriorN[winner]) {
                if (tsumo) {
                    payments = state.hitomiPriorPayments[winner];
                } else {
                    payments = {{source, winner, state.hitomiPriorN[winner]}};
                }
                kanbaraPaymentCount = payments.size();
            }
        }
        Hand beforeWin = state.players[winner].hand;
        if (tsumo && beforeWin.drawn) {
            beforeWin.concealed.erase(std::find(beforeWin.concealed.begin(),
                                                beforeWin.concealed.end(), *beforeWin.drawn));
            beforeWin.drawn.reset();
        }
        std::vector<int> winningWaits = waitsFor(state, winner, beforeWin);
        std::array<bool, 34> waitTypes{};
        for (int type : winningWaits) {
            waitTypes[type] = true;
        }
        bool keiInPlay = false;
        for (int player = 0; player < 4; ++player) {
            keiInPlay |= cardAvailable(state, player, arakawaKeiCard);
        }
        if (keiInPlay) {
            std::array<bool, scoringTileIdCount> held{};
            for (TileId id : beforeWin.concealed) {
                held[id] = true;
            }
            for (const Meld& meld : beforeWin.melds) {
                for (TileId id : meld.tiles) {
                    held[id] = true;
                }
            }
            bool koromoHaitei = tsumo && state.lastLiveDraw &&
                                cardAvailable(state, winner, amaeKoromoCard) &&
                                !winningWaits.empty();
            for (int type = 0; type < 34; ++type) {
                if (waitTypes[type]) {
                    continue;
                }
                TileId offered = static_cast<TileId>(type * 4);
                while (offered < type * 4 + 4 && held[offered]) {
                    ++offered;
                }
                if (offered >= type * 4 + 4) {
                    continue;
                }
                bool guaranteed = koromoHaitei;
                if (!guaranteed) {
                    WinContext possible = winContext(state, winner,
                                                     (winner + 1) % 4,
                                                     offered, false);
                    guaranteed = possible.jokerTile.has_value();
                }
                if (!guaranteed) {
                    continue;
                }
                Hand candidate = beforeWin;
                candidate.concealed.push_back(offered);
                for (int identity = 0; identity < 34; ++identity) {
                    try {
                        if (!completionsWithJokerFor(state, winner, candidate,
                                                     offered, identity).empty()) {
                            waitTypes[type] = true;
                            break;
                        }
                    } catch (const std::invalid_argument&) {
                        break;
                    }
                }
            }
        }
        for (int kei = 0; kei < 4; ++kei) {
            if (!cardAvailable(state, kei, arakawaKeiCard)) {
                continue;
            }
            if (kei == winner) {
                std::array<bool, scoringTileIdCount> visible{};
                auto markVisible = [&](TileId id) { visible[id] = true; };
                for (int player = 0; player < 4; ++player) {
                    for (const Discard& discard : state.players[player].pond) {
                        markVisible(discard.tile);
                    }
                    for (const Meld& meld : state.players[player].hand.melds) {
                        for (TileId id : meld.tiles) {
                            markVisible(id);
                        }
                    }
                    for (TileId id : state.players[player].hand.concealed) {
                        bool known = player == kei ||
                                     (state.visibility.handRevealTo[player] & (1u << kei)) != 0;
                        if (state.visibility.handHideFrom[player] & (1u << kei)) {
                            known = player == kei;
                        }
                        if (state.visibility.tileRevealTo[id] & (1u << kei)) {
                            known = true;
                        }
                        if (state.visibility.tileHideFrom[id] & (1u << kei)) {
                            known = player == kei;
                        }
                        if (known) {
                            markVisible(id);
                        }
                    }
                }
                for (int indicator = 0; indicator < state.activeIndicators; ++indicator) {
                    markVisible(state.wall.indicator(indicator));
                }
                for (TileId id : state.wall.allTiles()) {
                    if ((state.visibility.tileRevealTo[id] & (1u << kei)) != 0 &&
                        (state.visibility.tileHideFrom[id] & (1u << kei)) == 0) {
                        markVisible(id);
                    }
                }
                for (const SetAsideTile& reserved : state.setAside) {
                    TileId id = reserved.tile;
                    if (reserved.faceUp ||
                        ((state.visibility.tileRevealTo[id] & (1u << kei)) != 0 &&
                         (state.visibility.tileHideFrom[id] & (1u << kei)) == 0)) {
                        markVisible(id);
                    }
                }
                int liveOuts = 0;
                for (int id = 0; id < 136; ++id) {
                    liveOuts += waitTypes[tileType(static_cast<TileId>(id))] &&
                                !visible[id];
                }
                for (int payer = 0; payer < 4; ++payer) {
                    if (payer != kei && liveOuts > 0) {
                        payments.push_back({payer, kei, 100 * liveOuts});
                    }
                }
            } else {
                int held = 0;
                for (TileId id : state.players[kei].hand.concealed) {
                    if (id != flowerTileId) {
                        held += waitTypes[tileType(id)];
                    }
                }
                for (const Meld& meld : state.players[kei].hand.melds) {
                    for (TileId id : meld.tiles) {
                        held += waitTypes[tileType(id)];
                    }
                }
                if (held > 0) {
                    payments.push_back({winner, kei, 1000 * held});
                }
            }
        }
        applyKanbaraPayments(state, payments, kanbaraPaymentCount, winner);
        if (tsumo) {
            payments.erase(std::remove_if(payments.begin(), payments.end(),
                [&](const Payment& payment) {
                    return state.retired[payment.from];
                }), payments.end());
        }
        for (const Payment& payment : payments) {
            if (payment.from < 0 || payment.from >= 4 || payment.to < 0 || payment.to >= 4 ||
                payment.from == payment.to || payment.points <= 0) {
                throw std::logic_error("Invalid win payment");
            }
            state.players[payment.from].score -= payment.points;
            state.players[payment.to].score += payment.points;
        }
        int riichiPotAward = state.riichiPot;
        state.players[winner].score += riichiPotAward;
        state.riichiPot = 0;
        int cardBetPotAward = state.cardBetPot;
        state.players[winner].score += cardBetPotAward;
        state.cardBetPot = 0;
        std::vector<std::pair<TileId, TileId>> extraIndicators =
            kanbaraIndicatorPairs(state, winner);
        for (const std::pair<TileId, TileId>& pair : extraIndicators) {
            state.kanbaraRevealedDora.push_back(pair.first);
            if (std::find(context.uraIndicators.begin(), context.uraIndicators.end(),
                          pair.second) != context.uraIndicators.end()) {
                state.kanbaraRevealedUra.push_back(pair.second);
            }
        }
        state.wins.push_back({winner, source, tsumo, std::move(score), std::move(payments),
                              riichiPotAward, cardBetPotAward, std::move(appliedPao)});
        state.wins.back().winningTile = tile;
        if (state.mode == GameMode::Saki) {
            state.hasWonHand[winner] = true;
        }
    }
    void Game::finalizeRound(GameState& state) const {
        for (const WinOutcome& win : state.wins) {
            if (cardAvailable(state, win.winner, niemannLottaCard)) {
                state.visibility.handHideFrom[win.winner] = 0;
                state.visibility.handRevealTo[win.winner] = 0x0f;
            }
        }
        for (int player = 0; player < 4; ++player) {
            if (state.players[player].score < 0 &&
                cardAvailable(state, player, hanadaKirameCard) &&
                !state.hanadaZeroUsed[player]) {
                state.players[player].score = 0;
                state.hanadaZeroUsed[player] = true;
            }
        }
        RoundSettlement result{
            state.endReason, state.dealer, state.roundWind, state.honbaCount,
            {}, 0, 0, 0, 0, {}, std::nullopt, 0, 0};
        for (int player = 0; player < 4; ++player) {
            result.finalScores[player] = state.players[player].score;
        }
        result.riichiPotRemaining = state.riichiPot;
        result.cardBetPotRemaining = state.cardBetPot;
        result.nellyPotRecipient = state.nellyPotRecipient;
        result.nellyRiichiPotAward = state.nellyRiichiPotAward;
        result.nellyCardBetPotAward = state.nellyCardBetPotAward;
        for (const WinOutcome& win : state.wins) {
            result.riichiPotAward += win.riichiPotAward;
            result.cardBetPotAward += win.cardBetPotAward;
            result.payments.insert(result.payments.end(), win.payments.begin(), win.payments.end());
        }
        if (state.drawOutcome) {
            result.payments.insert(result.payments.end(), state.drawOutcome->payments.begin(),
                                   state.drawOutcome->payments.end());
        } else {
            result.payments.insert(result.payments.end(), state.nellyPayments.begin(),
                                   state.nellyPayments.end());
        }
        result.payments.insert(result.payments.end(), state.haoKanPayments.begin(),
                               state.haoKanPayments.end());
        result.payments.insert(result.payments.end(), state.funakuboPayments.begin(),
                               state.funakuboPayments.end());
        state.roundSettlement = std::move(result);
    }
    void Game::completeKan(GameState& state, const Command& command, int source) const {
        if (source >= 0) {
            state.turnIsExtra = false;
            state.extraTurnCooldown[command.player] = false;
        }
        state.openingInterrupted = true;
        if (command.action == Action::Daiminkan) {
            recordPaoOnCall(state, command, source);
        }
        Hand& hand = state.players[command.player].hand;
        Meld meld;
        if (command.action == Action::Ankan || command.action == Action::Daiminkan ||
            command.action == Action::Anchan || command.action == Action::Chan) {
            meld.kind = command.action == Action::Anchan || command.action == Action::Chan
                            ? MeldKind::SequenceQuad : MeldKind::Quad;
            meld.concealed = command.action == Action::Ankan ||
                             command.action == Action::Anchan ||
                             (command.action == Action::Daiminkan &&
                              cardAvailable(state, command.player, oohoshiAwaiCard));
            meld.furitenExempt = command.action == Action::Daiminkan &&
                cardAvailable(state, command.player, oohoshiAwaiCard);
            meld.tiles = command.consumed;
            if (command.action == Action::Daiminkan || command.action == Action::Chan) {
                meld.tiles.push_back(*command.tile);
                meld.sourcePlayer = source;
                meld.calledTile = command.tile;
                state.players[source].pond.pop_back();
                state.players[source].discardHistory.back().claimed = true;
                if (!meld.furitenExempt) {
                    recordClaim(state, *command.tile, source);
                } else {
                    state.players[source].discardHistory.back().nagashiExempt = true;
                }
            }
            for (TileId id : command.consumed) {
                hand.concealed.erase(std::find(hand.concealed.begin(), hand.concealed.end(), id));
            }
            hand.melds.push_back(std::move(meld));
        } else if (command.action == Action::Shouminchan) {
            std::vector<TileId> target = command.consumed;
            std::sort(target.begin(), target.end());
            bool found = false;
            for (Meld& existing : hand.melds) {
                std::vector<TileId> current = existing.tiles;
                std::sort(current.begin(), current.end());
                if (existing.kind == MeldKind::Sequence && !existing.concealed &&
                    current == target) {
                    existing.kind = MeldKind::SequenceQuad;
                    existing.addedKan = true;
                    existing.tiles.push_back(*command.tile);
                    found = true;
                    break;
                }
            }
            if (!found) {
                throw std::logic_error("Shouminchan source meld disappeared");
            }
            hand.concealed.erase(
                std::find(hand.concealed.begin(), hand.concealed.end(), *command.tile));
        } else {
            for (Meld& existing : hand.melds) {
                if (existing.kind == MeldKind::Triplet && !existing.concealed &&
                    cardTileType(state, command.player, existing.tiles.front()) ==
                        cardTileType(state, command.player, *command.tile)) {
                    existing.kind = MeldKind::Quad;
                    existing.addedKan = true;
                    existing.tiles.push_back(*command.tile);
                    if (cardAvailable(state, command.player, oohoshiAwaiCard)) {
                        existing.concealed = true;
                    }
                    break;
                }
            }
            hand.concealed.erase(
                std::find(hand.concealed.begin(), hand.concealed.end(), *command.tile));
        }
        hand.drawn.reset();
        rebuildFuritenTiles(state);
        if (source < 0 && cardAvailable(state, command.player, someyaMakoCard) &&
            !state.extraTurnCooldown[command.player] && !state.wall.empty() &&
            std::any_of(hand.melds.begin(), hand.melds.end(),
                        [&](const Meld& owned) {
                return command.tile &&
                    std::find(owned.tiles.begin(), owned.tiles.end(), *command.tile) !=
                        owned.tiles.end() &&
                    std::any_of(owned.tiles.begin(), owned.tiles.end(), [](TileId tile) {
                        int type = tileType(tile);
                        return (type >= 18 && type < 27) || type == 32;
                    });
            })) {
            state.pendingExtraTurnPlayer = command.player;
        }
        for (Player& player : state.players) {
            player.ippatsu = false;
        }
        ++state.kansByPlayer[command.player];
        refreshMeldLegality(state);
        if (!state.meldLegal[command.player]) {
            throw std::invalid_argument("Player cannot form this kan meld");
        }
        if (command.action == Action::Ankan || command.action == Action::Anchan ||
            (cardAvailable(state, command.player, oohoshiAwaiCard) &&
             (command.action == Action::Daiminkan ||
              command.action == Action::Shouminkan))) {
            ++state.activeIndicators;
        } else {
            ++state.pendingIndicators;
        }
        int totalKans = std::accumulate(state.kansByPlayer.begin(), state.kansByPlayer.end(), 0);
        if (totalKans == 4 && state.kansByPlayer[command.player] != 4) {
            state.fourKansPending = true;
        }
        state.currentPlayer = command.player;
        if (timing_.empty()) {
            TileId replacement = state.wall.drawReplacement();
            hand.concealed.push_back(replacement);
            hand.drawn = replacement;
            state.phase = Phase::Discard;
            state.replacementDraw = true;
        } else {
            state.phase = Phase::Draw;
            state.pendingReplacement = true;
        }
        state.forbiddenDiscards.clear();
    }
    void Game::beginExhaustiveDraw(GameState& state) const {
        refreshMeldLegality(state);
        DrawRevealWindow window;
        for (int player = 0; player < 4; ++player) {
            if (state.retired[player]) {
                window.responded[player] = true;
                continue;
            }
            if (state.meldLegal[player]) {
                try {
                    window.structuralTenpai[player] =
                        !waitsFor(state, player, state.players[player].hand).empty();
                } catch (const std::invalid_argument&) {
                    window.structuralTenpai[player] = false;
                }
            }
            bool haoBlocked = cardAvailable(state, player, haoHuiyuCard) &&
                (!state.haoSuit[player] || haoOwnsDeclaredSuit(state, player));
            window.responded[player] = !window.structuralTenpai[player] ||
                                       state.players[player].riichi || haoBlocked;
            window.show[player] = state.players[player].riichi && !haoBlocked;
        }
        state.drawReveal = window;
        state.phase = Phase::DrawReveal;
        if (std::all_of(window.responded.begin(), window.responded.end(),
                        [](bool responded) { return responded; })) {
            settleDraw(state, EndReason::ExhaustiveDraw);
        }
    }
    void Game::settleDraw(GameState& state, EndReason reason) const {
        DrawOutcome outcome{reason, {}, {}, {}, {}};
        refreshMeldLegality(state);
        for (int player = 0; player < 4; ++player) {
            bool nullFlower = reason == EndReason::ExhaustiveDraw &&
                hasFlower(state.players[player].hand) &&
                !cardAvailable(state, player, niemannLottaCard);
            if ((!state.meldLegal[player] || nullFlower) &&
                !state.chomboCharged[player]) {
                state.players[player].score -= 8000;
                state.cardBetPot += 8000;
                state.chomboCharged[player] = true;
                outcome.chombo[player] = true;
            }
        }
        if (reason == EndReason::ExhaustiveDraw) {
            if (!state.drawReveal) {
                throw std::logic_error("Exhaustive draw requires tenpai declarations");
            }
            outcome.structuralTenpai = state.drawReveal->structuralTenpai;
            for (int player = 0; player < 4; ++player) {
                const Player& seat = state.players[player];
                outcome.tenpai[player] = state.drawReveal->show[player] &&
                    outcome.structuralTenpai[player] &&
                    !(cardAvailable(state, player, haoHuiyuCard) &&
                      (!state.haoSuit[player] || haoOwnsDeclaredSuit(state, player)));
                if (outcome.tenpai[player]) {
                    outcome.shownWaits[player] = waitsFor(state, player, seat.hand);
                }
                if (state.drawReveal->show[player]) {
                    state.visibility.handRevealTo[player] = 0x0f;
                }
                bool everClaimed = std::any_of(seat.discardHistory.begin(),
                                               seat.discardHistory.end(),
                                               [](const Discard& discard) {
                                                   return discard.claimed &&
                                                          !discard.nagashiExempt;
                                               });
                outcome.nagashi[player] = !state.retired[player] &&
                    state.meldLegal[player] && !everClaimed && std::all_of(
                    seat.pond.begin(), seat.pond.end(), [](const Discard& discard) {
                        if (!discard.faceUp) {
                            return true;
                        }
                        int type = tileType(discard.tile);
                        return type >= 27 || type % 9 == 0 || type % 9 == 8;
                    });
            }
            bool anyNagashi =
                std::any_of(outcome.nagashi.begin(), outcome.nagashi.end(), [](bool qualifies) {
                    return qualifies;
                });
            if (anyNagashi) {
                for (int player = 0; player < 4; ++player) {
                    if (outcome.nagashi[player]) {
                        std::vector<Payment> payments =
                            scoring_->nagashiManganPayments(player, state.dealer);
                        outcome.payments.insert(outcome.payments.end(), payments.begin(),
                                                payments.end());
                    }
                }
            } else {
                int ready = std::count(outcome.tenpai.begin(), outcome.tenpai.end(), true);
                if (ready == 2 && state.duel && activeCount(state) == 4) {
                    std::array<bool, 4> paid{};
                    for (int payer = 0; payer < 4; ++payer) {
                        if (outcome.tenpai[payer]) {
                            continue;
                        }
                        for (int distance = 1; distance < 4; ++distance) {
                            int recipient = (payer + distance) % 4;
                            if (outcome.tenpai[recipient] && !paid[recipient]) {
                                outcome.payments.push_back({payer, recipient, 1500});
                                paid[recipient] = true;
                                break;
                            }
                        }
                    }
                } else if (ready > 0 && ready < activeCount(state)) {
                    int pool = 1000 * (activeCount(state) - 1);
                    std::array<int, 4> credit{};
                    std::array<int, 4> debt{};
                    for (int player = 0; player < 4; ++player) {
                        if (state.retired[player]) {
                            continue;
                        }
                        if (outcome.tenpai[player]) {
                            credit[player] = pool / ready;
                        } else {
                            debt[player] = pool / (activeCount(state) - ready);
                        }
                    }
                    for (int payer = 0; payer < 4; ++payer) {
                        for (int recipient = 0; recipient < 4; ++recipient) {
                            int points = std::min(debt[payer], credit[recipient]);
                            if (points > 0) {
                                outcome.payments.push_back({payer, recipient, points});
                                debt[payer] -= points;
                                credit[recipient] -= points;
                            }
                        }
                    }
                }
                for (int hao = 0; hao < 4; ++hao) {
                    if (!cardAvailable(state, hao, haoHuiyuCard)) {
                        continue;
                    }
                    outcome.payments.erase(
                        std::remove_if(outcome.payments.begin(), outcome.payments.end(),
                                       [&](const Payment& payment) {
                                           return payment.from == hao || payment.to == hao;
                                       }), outcome.payments.end());
                }
            }
        }
        doubleDuelPayments(state, outcome.payments);
        outcome.payments.erase(std::remove_if(outcome.payments.begin(),
                                              outcome.payments.end(),
            [&](const Payment& payment) {
                return state.retired[payment.from] || state.retired[payment.to];
            }), outcome.payments.end());
        applyKanbaraPayments(state, outcome.payments, outcome.payments.size(),
                             std::nullopt);
        for (const Payment& payment : outcome.payments) {
            if (payment.from < 0 || payment.from >= 4 || payment.to < 0 || payment.to >= 4 ||
                payment.from == payment.to || payment.points <= 0) {
                throw std::logic_error("Invalid draw payment");
            }
            state.players[payment.from].score -= payment.points;
            state.players[payment.to].score += payment.points;
        }
        for (int player = 0; player < 4; ++player) {
            if (cardAvailable(state, player, nellyVirsaladzeCard)) {
                awardNelly(state, player);
                break;
            }
        }
        outcome.payments.insert(outcome.payments.end(), state.nellyPayments.begin(),
                                state.nellyPayments.end());
        state.drawOutcome = std::move(outcome);
        state.drawReveal.reset();
        state.endReason = reason;
        state.phase = Phase::Ended;
        finalizeRound(state);
    }
    bool ReactionPolicy::permitsSpecialCall(const GameState& state,
                                            const Command& c) const {
        return (c.action == Action::Po &&
                cardAvailable(state, c.player, kakuraKurumiCard)) ||
               (c.action == Action::Chan &&
                cardAvailable(state, c.player, shiratsukiShinoCard)) ||
               (c.action == Action::ClosedChii &&
                cardAvailable(state, c.player, mayaYukikoCard) &&
                (state.mayaLeftHandActive[c.player] ||
                 !state.mayaLeftHandUsed[c.player]));
    }
    bool ReactionPolicy::eligible(const GameState& state, const Command& c) const {
        if (c.player < 0 || c.player >= 4 || state.retired[c.player] ||
            !state.meldLegal[c.player]) {
            return false;
        }
        if (state.mode == GameMode::Ordinary &&
            (c.action == Action::Po || c.action == Action::Chan ||
             c.action == Action::ClosedChii || c.action == Action::PastPon)) {
            return false;
        }
        if (cardAvailable(state, c.player, maseYuukoCard) &&
            (c.action == Action::Pon || c.action == Action::PastPon ||
             c.action == Action::Daiminkan || c.action == Action::Chan)) {
            return false;
        }
        if (!state.reaction || state.reaction->kind != ReactionKind::Discard ||
            (state.wall.empty() && c.action != Action::Daiminkan)) {
            return false;
        }
        if (c.action == Action::PastPon) {
            if (!cardAvailable(state, c.player, matsumiYuuCard) || !c.tile ||
                tileType(*c.tile) != 33 || c.consumed.size() != 2 ||
                state.players[state.reaction->discarder].pond.size() < 2 ||
                !std::all_of(c.consumed.begin(), c.consumed.end(),
                             [](TileId id) { return tileType(id) == 33; })) {
                return false;
            }
            const std::vector<Discard>& pond =
                state.players[state.reaction->discarder].pond;
            return std::any_of(pond.begin(), pond.end() - 1,
                               [&](const Discard& discard) {
                                   return discard.tile == *c.tile &&
                                          discard.faceUp && !discard.claimed;
                               });
        }
        if (c.action == Action::Daiminkan || c.action == Action::Chan) {
            return state.wall.replacementAvailable() &&
                   state.activeIndicators + state.pendingIndicators < 5 && c.consumed.size() == 3 &&
                   (c.action == Action::Daiminkan
                        ? std::all_of(c.consumed.begin(), c.consumed.end(),
                                      [&](TileId id) {
                                          return cardTileType(state, c.player, id) ==
                                                 cardTileType(state, c.player,
                                                              state.reaction->tile);
                                      })
                        : permitsSpecialCall(state, c) &&
                              c.player == (state.reaction->discarder + 1) % 4 &&
                              [&] {
                                  std::array<int, 4> types = {
                                      tileType(state.reaction->tile), tileType(c.consumed[0]),
                                      tileType(c.consumed[1]), tileType(c.consumed[2])};
                                  std::sort(types.begin(), types.end());
                                  return types[0] < 27 && types[0] % 9 <= 5 &&
                                         types[0] / 9 == types[3] / 9 &&
                                         types[1] == types[0] + 1 &&
                                         types[2] == types[0] + 2 &&
                                         types[3] == types[0] + 3;
                              }());
        }
        if (c.action == Action::Po) {
            return c.consumed.size() == 1 && permitsSpecialCall(state, c) &&
                   c.player == (state.reaction->discarder + 1) % 4 &&
                   tileType(c.consumed[0]) == tileType(state.reaction->tile);
        }
        if (c.consumed.size() != 2 || state.wall.empty()) {
            return false;
        }
        std::array<int, 3> types = {cardTileType(state, c.player, state.reaction->tile),
                                    cardTileType(state, c.player, c.consumed[0]),
                                    cardTileType(state, c.player, c.consumed[1])};
        std::sort(types.begin(), types.end());
        if (c.action == Action::Pon) {
            return types[0] == types[2];
        }
        bool maya = cardAvailable(state, c.player, mayaYukikoCard);
        SequenceRule rule = cardAvailable(state, c.player, senooKaoriCard)
                                ? SequenceRule::Honor
                            : cardAvailable(state, c.player, maseYuukoCard)
                                ? SequenceRule::Wrapping
                            : cardAvailable(state, c.player, eguchiSeraCard)
                                ? SequenceRule::Arithmetic
                                : SequenceRule::Ordinary;
        return (c.action == Action::Chii ||
                (c.action == Action::ClosedChii && permitsSpecialCall(state, c))) &&
               (maya || c.player == (state.reaction->discarder + 1) % 4) &&
               isSequence(types, rule);
    }
    int ReactionPolicy::priority(const GameState& state, const Command& c) const {
        if (c.action == Action::PastPon ||
            (c.action == Action::Pon && c.tile && tileType(*c.tile) == 33 &&
             cardAvailable(state, c.player, matsumiYuuCard))) {
            return 120;
        }
        if ((c.action == Action::Chii || c.action == Action::ClosedChii) &&
            cardAvailable(state, c.player, mayaYukikoCard)) {
            return 110;
        }
        if (c.action == Action::Win) {
            return 100;
        }
        bool sakiActive = false;
        for (int player = 0; player < 4; ++player) {
            sakiActive |= cardAvailable(state, player, miyanagaSakiCard);
        }
        if (sakiActive && c.action == Action::Daiminkan) {
            return 30;
        }
        return c.action == Action::Pon || c.action == Action::Daiminkan ? 20 : 10;
    }
    std::vector<Command> Game::legalReactions(int player) const {
        std::vector<Command> result;
        if (player < 0 || player >= 4 || state_.phase != Phase::Reaction ||
            !state_.reaction || player == state_.reaction->discarder ||
            state_.reaction->responses[player]) {
            return result;
        }
        std::vector<Command> candidates = {{Action::Pass, player, {}}};
        if (state_.yaeIishantenDeclared[player] &&
            !state_.players[player].riichi) {
            return candidates;
        }
        if (!state_.meldLegal[player]) {
            return candidates;
        }
        bool ronBlocked = saeRestricts(state_, player) ||
                          makoRequiresTenpaiDeclaration(state_, player);
        bool meldBlocked = saeRestricts(state_, player);
        bool offeredFaceUp = state_.reaction->kind != ReactionKind::Discard ||
            state_.players[state_.reaction->discarder].pond.back().faceUp;
        const std::vector<TileId>& tiles = state_.players[player].hand.concealed;
        if (state_.reaction->kind == ReactionKind::Discard &&
            !state_.players[player].riichi &&
            cardAvailable(state_, player, matsumiYuuCard)) {
            const std::vector<Discard>& pond =
                state_.players[state_.reaction->discarder].pond;
            for (size_t index = 0; index + 1 < pond.size(); ++index) {
                if (pond[index].claimed || !pond[index].faceUp ||
                    pond[index].uncallable ||
                    tileType(pond[index].tile) != 33) {
                    continue;
                }
                for (size_t a = 0; a < tiles.size(); ++a) {
                    for (size_t b = a + 1; b < tiles.size(); ++b) {
                        Command command{Action::PastPon, player, pond[index].tile,
                                        {tiles[a], tiles[b]}};
                        if (reactions_->eligible(state_, command)) {
                            candidates.push_back(command);
                        }
                    }
                }
            }
        }
        if (state_.reaction->kind == ReactionKind::Discard &&
            cardAvailable(state_, player, hiroseSumireCard) &&
            state_.sumireTarget[player] == state_.reaction->discarder &&
            !isFuriten(state_, player) && !ronBlocked) {
            const std::vector<Discard>& history =
                state_.players[state_.reaction->discarder].discardHistory;
            for (size_t index = 0; index + 1 < history.size(); ++index) {
                const Discard& discard = history[index];
                if (!discard.faceUp || discard.uncallable) {
                    continue;
                }
                std::optional<TileId> scoringTile =
                    historicalScoringTile(state_, player, discard.tile);
                if (!scoringTile ||
                    !structurallyComplete(state_, player, *scoringTile, false)) {
                    continue;
                }
                try {
                    WinContext context = winContext(state_, player,
                                                    state_.reaction->discarder,
                                                    *scoringTile, false);
                    context.historicalRonTile = discard.tile;
                    context.lastTile = false;
                    if (scoreWin(state_, context).eligible) {
                        Command command{Action::Win, player, discard.tile};
                        command.choice = "sumire:" + std::to_string(index);
                        candidates.push_back(command);
                    }
                } catch (const std::invalid_argument&) {
                    // A custom physical meld may need a character scoring policy.
                }
            }
        }
        if (!offeredFaceUp) {
            for (const Command& candidate : candidates) {
                try {
                    if ((meldBlocked && isCall(candidate.action)) ||
                        (ronBlocked && candidate.action == Action::Win)) {
                        continue;
                    }
                    if (state_.reaction->callsPrevented && isCall(candidate.action)) {
                        continue;
                    }
                    if (candidate.action == Action::PastPon) {
                        Meld meld;
                        meld.kind = MeldKind::Triplet;
                        meld.tiles = candidate.consumed;
                        meld.tiles.push_back(*candidate.tile);
                        meld.sourcePlayer = state_.reaction->discarder;
                        meld.calledTile = candidate.tile;
                        if (!handRules_->canOwnMeld(state_, player, meld)) {
                            continue;
                        }
                    }
                    for (const std::shared_ptr<const ActionPolicy>& policy : policies_) {
                        validatePolicy(state_, *policy, candidate);
                    }
                    result.push_back(candidate);
                } catch (const std::exception&) {
                }
            }
            return result;
        }
        for (TileId tile : reactionWinTiles(state_, *state_.reaction, player)) {
            bool furiten = isFuriten(state_, player);
            bool hiroeMayRon = cardAvailable(state_, player, atagoHiroeCard) &&
                               state_.players[player].riichi;
            if (ronBlocked || (furiten && !hiroeMayRon) ||
                !structurallyComplete(state_, player, tile, false)) {
                continue;
            }
            try {
                WinContext context = winContext(state_, player, state_.reaction->discarder,
                                                tile, false);
                context.hiroeFuritenRon = furiten && hiroeMayRon;
                ScoreResult score = scoreWin(state_, context);
                bool kokushi =
                    std::any_of(score.yaku.begin(), score.yaku.end(), [](const Yaku& yaku) {
                        return yaku.name == "kokushi musou";
                    });
                bool concealedKan = state_.reaction->kind == ReactionKind::Ankan ||
                                    state_.reaction->kind == ReactionKind::Anchan;
                if (score.eligible && (!concealedKan || kokushi)) {
                    candidates.push_back({Action::Win, player, tile});
                }
            } catch (const std::invalid_argument&) {
                // A custom physical meld may need a character scoring policy.
            }
        }
        if (state_.reaction->kind == ReactionKind::Discard &&
            !state_.players[player].riichi && !state_.wall.empty()) {
            for (TileId id : tiles) {
                Command command{Action::Po, player, state_.reaction->tile, {id}};
                if (reactions_->eligible(state_, command)) {
                    candidates.push_back(command);
                }
            }
        }
        for (size_t a = 0; state_.reaction->kind == ReactionKind::Discard &&
                           !state_.players[player].riichi && a < tiles.size();
             ++a) {
            for (size_t b = a + 1; b < tiles.size(); ++b) {
                for (Action action : {Action::Chii, Action::ClosedChii, Action::Pon}) {
                    if ((action == Action::Chii || action == Action::ClosedChii) &&
                        cardAvailable(state_, player, sueharaKyoukoCard)) {
                        continue;
                    }
                    Command c{action, player, state_.reaction->tile, {tiles[a], tiles[b]}};
                    if (reactions_->eligible(state_, c)) {
                        candidates.push_back(c);
                    }
                }
            }
        }
        if (state_.reaction->kind == ReactionKind::Discard &&
            (!state_.players[player].riichi ||
             cardAvailable(state_, player, oohoshiAwaiCard)) &&
            state_.wall.replacementAvailable() &&
            state_.activeIndicators + state_.pendingIndicators < 5) {
            for (size_t a = 0; a < tiles.size(); ++a) {
                for (size_t b = a + 1; b < tiles.size(); ++b) {
                    for (size_t d = b + 1; d < tiles.size(); ++d) {
                        Command command{Action::Daiminkan,
                                        player,
                                        state_.reaction->tile,
                                        {tiles[a], tiles[b], tiles[d]}};
                        if (state_.players[player].riichi) {
                            Hand after = state_.players[player].hand;
                            for (TileId consumed : command.consumed) {
                                after.concealed.erase(std::find(after.concealed.begin(),
                                    after.concealed.end(), consumed));
                            }
                            after.melds.push_back({MeldKind::Quad,
                                {command.consumed[0], command.consumed[1],
                                 command.consumed[2], state_.reaction->tile},
                                true, state_.reaction->discarder,
                                state_.reaction->tile, true});
                            try {
                                std::vector<int> before = waitsFor(
                                    state_, player, state_.players[player].hand);
                                if (before.empty() || before != waitsFor(state_, player, after)) {
                                    continue;
                                }
                            } catch (const std::invalid_argument&) {
                                continue;
                            }
                        }
                        if (reactions_->eligible(state_, command)) {
                            candidates.push_back(command);
                        }
                        command.action = Action::Chan;
                        if (reactions_->eligible(state_, command)) {
                            candidates.push_back(command);
                        }
                    }
                }
            }
        }
        for (const Command& c : candidates) {
            try {
                if ((meldBlocked && isCall(c.action)) ||
                    (ronBlocked && c.action == Action::Win)) {
                    continue;
                }
                if (state_.kinueBetPlaced[player] && isCall(c.action)) {
                    continue;
                }
                if (state_.reaction->callsPrevented && isCall(c.action)) {
                    continue;
                }
                if (c.action == Action::Chii || c.action == Action::Pon ||
                    c.action == Action::PastPon ||
                    c.action == Action::Po || c.action == Action::Chan ||
                    c.action == Action::Daiminkan) {
                    Meld meld;
                    meld.kind = c.action == Action::Chii ? MeldKind::Sequence
                                : c.action == Action::Po ? MeldKind::Pair
                                : c.action == Action::Chan ? MeldKind::SequenceQuad
                                : c.action == Action::Pon ||
                                  c.action == Action::PastPon ? MeldKind::Triplet
                                                          : MeldKind::Quad;
                    meld.tiles = c.consumed;
                    meld.tiles.push_back(c.action == Action::PastPon
                                             ? *c.tile : state_.reaction->tile);
                    meld.sourcePlayer = state_.reaction->discarder;
                    meld.calledTile = c.action == Action::PastPon
                                          ? *c.tile : state_.reaction->tile;
                    if (c.action == Action::Daiminkan &&
                        cardAvailable(state_, player, oohoshiAwaiCard)) {
                        meld.concealed = true;
                        meld.furitenExempt = true;
                    }
                    if (!handRules_->canOwnMeld(state_, player, meld)) {
                        continue;
                    }
                }
                for (const std::shared_ptr<const ActionPolicy>& policy : policies_) {
                    validatePolicy(state_, *policy, c);
                }
                result.push_back(c);
            } catch (const std::exception&) {
            }
        }
        return result;
    }
    void Game::apply(Command c) {
        applyInternal(std::move(c), false);
        refreshCardVisibility(state_);
        validateIntegrity(state_);
    }
    void Game::applyInternal(Command c, bool preventionResolved) {
        if (c.player >= 0 && c.player < 4 && state_.retired[c.player]) {
            throw std::invalid_argument("Retired player cannot act");
        }
        if (state_.mode == GameMode::Ordinary &&
            (c.action == Action::Po || c.action == Action::Chan ||
             c.action == Action::DeclareIishanten ||
             c.action == Action::ClosedChii || c.action == Action::DeclareLeftHand ||
             c.action == Action::Anchan ||
             c.action == Action::Shouminchan || c.action == Action::Shouminpon ||
             c.action == Action::Choose ||
             c.action == Action::DiscardFaceDown || c.action == Action::Prevent ||
             c.action == Action::YuukiExchange || c.action == Action::TokiPeek ||
             c.action == Action::TokiArrange || c.action == Action::TokiSwap ||
             c.action == Action::TokiDraw || c.action == Action::YoshikoPairDraw)) {
            throw std::invalid_argument("Saki action requires Saki mode");
        }
        if (state_.tokiPendingPlayer && c.action != Action::TokiArrange) {
            throw std::invalid_argument("Toki must arrange the inspected wall tiles");
        }
        if (c.action == Action::TokiPeek) {
            if (c.player < 0 || c.player >= 4 || c.tile ||
                !c.consumed.empty() || !c.choice.empty() ||
                state_.phase == Phase::Ended ||
                !cardAvailable(state_, c.player, onjoujiTokiCard) ||
                state_.tokiUsed[c.player] || state_.wall.live().size() < 6) {
                throw std::invalid_argument("Toki cannot inspect the wall now");
            }
            GameState next = state_;
            std::vector<TileId> preview = next.wall.inspectLiveStart(6);
            std::array<TileId, 6> saved{};
            std::copy(preview.begin(), preview.end(), saved.begin());
            next.tokiPreview = saved;
            next.tokiPendingPlayer = c.player;
            next.tokiUsed[c.player] = true;
            for (TileId tile : preview) {
                revealTileTo(next, tile, c.player);
            }
            next.history.push_back({c, {}, {}, false, false});
            validateIntegrity(next);
            state_ = std::move(next);
            return;
        }
        if (c.action == Action::TokiArrange) {
            if (c.player < 0 || c.player >= 4 ||
                state_.tokiPendingPlayer != c.player || !state_.tokiPreview ||
                c.tile || !c.consumed.empty()) {
                throw std::invalid_argument("Toki has no pending arrangement");
            }
            std::array<size_t, 6> order = parseTokiOrder(c.choice);
            GameState next = state_;
            std::vector<TileId> preview = next.wall.takeLiveStart(6);
            if (!std::equal(preview.begin(), preview.end(),
                            next.tokiPreview->begin())) {
                throw std::logic_error("Toki's inspected tiles changed");
            }
            TileId lucky = preview[order[0]];
            std::vector<TileId> returned;
            for (size_t index = 1; index < 6; ++index) {
                returned.push_back(preview[order[index]]);
            }
            next.wall.prependLiveStart(returned);
            next.setAside.push_back({lucky, c.player, false});
            next.tokiLuckyTile[c.player] = lucky;
            next.tokiPendingPlayer.reset();
            next.tokiPreview.reset();
            next.history.push_back({c, lucky, {}, false, false});
            validateIntegrity(next);
            state_ = std::move(next);
            return;
        }
        if (c.action == Action::TokiDraw) {
            if (c.player < 0 || c.player >= 4 || c.tile ||
                !c.consumed.empty() || !c.choice.empty() ||
                c.player != state_.currentPlayer || state_.phase != Phase::Draw ||
                !cardAvailable(state_, c.player, onjoujiTokiCard) ||
                !state_.tokiLuckyTile[c.player] || state_.pendingDrawSource ||
                !state_.matanoDrawQueue[c.player].empty()) {
                throw std::invalid_argument("Toki reserve draw unavailable");
            }
            std::vector<SetAsideTile>::const_iterator reserved =
                std::find_if(state_.setAside.begin(), state_.setAside.end(),
                             [&](const SetAsideTile& tile) {
                                 return tile.owner == c.player &&
                                        tile.tile == *state_.tokiLuckyTile[c.player];
                             });
            if (reserved == state_.setAside.end()) {
                throw std::logic_error("Toki lucky tile is missing");
            }
            Game resumed = *this;
            size_t index = static_cast<size_t>(reserved - state_.setAside.begin());
            resumed.state_.pendingDrawSource = PendingDrawSource{
                {TileZone::SetAside, index, -1}, state_.pendingReplacement};
            resumed.state_.history.push_back({c, {}, {}, false, false});
            resumed.applyInternal({Action::Draw, c.player, {}}, true);
            state_ = std::move(resumed.state_);
            return;
        }
        if (c.action == Action::TokiSwap) {
            bool onTurn = c.player >= 0 && c.player < 4 &&
                c.player == state_.currentPlayer &&
                (state_.phase == Phase::Draw || state_.phase == Phase::Discard ||
                 (state_.phase == Phase::Choice && state_.choice &&
                  (state_.choice->resumePhase == Phase::Draw ||
                   state_.choice->resumePhase == Phase::Discard)));
            if (!onTurn || !c.tile || !c.consumed.empty() || !c.choice.empty() ||
                !cardAvailable(state_, c.player, onjoujiTokiCard) ||
                !state_.tokiLuckyTile[c.player] ||
                state_.players[c.player].riichi ||
                state_.tokiLastSwapDiscardCount[c.player] ==
                    static_cast<int>(state_.players[c.player].discardHistory.size())) {
                throw std::invalid_argument("Toki reserve swap unavailable");
            }
            const Hand& hand = state_.players[c.player].hand;
            std::vector<TileId>::const_iterator held =
                std::find(hand.concealed.begin(), hand.concealed.end(), *c.tile);
            std::vector<SetAsideTile>::const_iterator reserved =
                std::find_if(state_.setAside.begin(), state_.setAside.end(),
                             [&](const SetAsideTile& tile) {
                                 return tile.owner == c.player &&
                                        tile.tile == *state_.tokiLuckyTile[c.player];
                             });
            if (held == hand.concealed.end() || reserved == state_.setAside.end()) {
                throw std::invalid_argument("Toki swap tiles are unavailable");
            }
            size_t handIndex = static_cast<size_t>(held - hand.concealed.begin());
            size_t reserveIndex = static_cast<size_t>(reserved - state_.setAside.begin());
            GameState next = state_;
            swapTiles(next, {TileZone::ConcealedHand, handIndex, c.player},
                      {TileZone::SetAside, reserveIndex, c.player});
            next.tokiLuckyTile[c.player] = *c.tile;
            next.tokiLastSwapDiscardCount[c.player] =
                static_cast<int>(next.players[c.player].discardHistory.size());
            if (!preventionResolved) {
                std::optional<int> naruka = narukaSeat(state_);
                if (naruka) {
                    GameState proposal = state_;
                    proposal.phase = Phase::Prevention;
                    proposal.prevention = PreventionWindow{PreventionKind::TileSwap,
                        *naruka, c, state_.phase};
                    validateIntegrity(proposal);
                    state_ = std::move(proposal);
                    return;
                }
            }
            next.history.push_back({c, *c.tile, {}, false, false});
            validateIntegrity(next);
            state_ = std::move(next);
            return;
        }
        if (c.action == Action::YuukiExchange) {
            if (c.player < 0 || c.player >= 4 || c.tile || !c.choice.empty() ||
                c.consumed.size() != 4 || state_.phase != Phase::Discard ||
                c.player != state_.currentPlayer || state_.roundWind != 27 ||
                !cardAvailable(state_, c.player, kataokaYuukiCard) ||
                state_.yuukiExchanged[c.player] ||
                !state_.players[c.player].discardHistory.empty() ||
                state_.players[c.player].riichi || state_.wall.live().size() < 4) {
                throw std::invalid_argument("Yuuki exchange unavailable");
            }
            const Hand& hand = state_.players[c.player].hand;
            std::set<TileId> unique(c.consumed.begin(), c.consumed.end());
            if (unique.size() != 4) {
                throw std::invalid_argument("Yuuki must choose four distinct tiles");
            }
            std::vector<TileLocation> sources;
            for (TileId tile : c.consumed) {
                std::vector<TileId>::const_iterator held =
                    std::find(hand.concealed.begin(), hand.concealed.end(), tile);
                if (held == hand.concealed.end()) {
                    throw std::invalid_argument("Yuuki tile is not concealed");
                }
                sources.push_back({TileZone::ConcealedHand,
                                   static_cast<size_t>(held - hand.concealed.begin()),
                                   c.player});
            }
            GameState next = state_;
            returnTilesToLiveEnd(next, sources);
            Hand& received = next.players[c.player].hand;
            for (int index = 0; index < 4; ++index) {
                TileId tile = next.wall.draw();
                received.concealed.push_back(tile);
                received.drawn = tile;
                next.history.push_back({Command{Action::Draw, c.player, {}}, tile,
                                        TileLocation{TileZone::LiveWall, 0},
                                        false, false});
            }
            next.yuukiExchanged[c.player] = true;
            next.replacementDraw = false;
            next.lastLiveDraw = false;
            next.history.push_back({c, {}, {}, false, false});
            validateIntegrity(next);
            state_ = std::move(next);
            return;
        }
        if (c.action == Action::YoshikoPairDraw) {
            if (c.player < 0 || c.player >= 4 || c.tile || !c.choice.empty() ||
                c.consumed.size() != 2 || c.consumed[0] == c.consumed[1] ||
                tileType(c.consumed[0]) != tileType(c.consumed[1]) ||
                state_.phase != Phase::Draw || c.player != state_.currentPlayer ||
                !cardAvailable(state_, c.player, kainouYoshikoCard) ||
                state_.players[c.player].riichi || state_.pendingReplacement ||
                state_.pendingDrawSource ||
                !state_.matanoDrawQueue[c.player].empty() ||
                state_.wall.live().size() < 3) {
                throw std::invalid_argument("Yoshiko pair draw unavailable");
            }
            const Hand& held = state_.players[c.player].hand;
            for (TileId tile : c.consumed) {
                if (std::find(held.concealed.begin(), held.concealed.end(), tile) ==
                    held.concealed.end()) {
                    throw std::invalid_argument("Yoshiko pair tile is not concealed");
                }
            }
            GameState next = state_;
            Hand& hand = next.players[c.player].hand;
            std::vector<OffTurnEvent> events;
            for (TileId tile : c.consumed) {
                hand.concealed.erase(std::find(hand.concealed.begin(),
                                               hand.concealed.end(), tile));
                next.players[c.player].pond.push_back({tile, false, true, false, true});
                next.players[c.player].discardHistory.push_back(
                    {tile, false, true, false, true});
                next.players[c.player].discardedTypes.push_back(tileType(tile));
                if (!next.firstSecondRowTile &&
                    next.players[c.player].pond.size() == 12) {
                    next.firstSecondRowTile = tile;
                }
                events.push_back({OffTurnEventKind::Discard, c.player, std::nullopt,
                                  tile, Action::YoshikoPairDraw, false});
            }
            rebuildFuritenTiles(next);
            next.openingInterrupted = true;
            next.history.push_back({c, {}, {}, false, false});
            for (int index = 0; index < 3; ++index) {
                TileId drawn = next.wall.draw();
                hand.concealed.push_back(drawn);
                hand.drawn = drawn;
                next.history.push_back({Command{Action::Draw, c.player, {}}, drawn,
                                        TileLocation{TileZone::LiveWall, 0},
                                        false, next.wall.empty()});
            }
            next.phase = Phase::Discard;
            next.lastLiveDraw = next.wall.empty();
            next.replacementDraw = false;
            dispatchOffTurnEvents(next, std::move(events), TimingPoint::BeforeDiscard);
            validateIntegrity(next);
            state_ = std::move(next);
            return;
        }
        if (c.player >= 0 && c.player < 4 && !state_.meldLegal[c.player] &&
            (isCall(c.action) || c.action == Action::Win ||
             c.action == Action::Ankan || c.action == Action::Shouminkan ||
             c.action == Action::Anchan || c.action == Action::Shouminchan ||
             c.action == Action::Shouminpon)) {
            throw std::invalid_argument("Dead Hand cannot win or call tiles");
        }
        if (cardAvailable(state_, c.player, maseYuukoCard) &&
            (c.action == Action::Pon || c.action == Action::PastPon ||
             c.action == Action::Daiminkan || c.action == Action::Chan ||
             c.action == Action::Ankan || c.action == Action::Anchan ||
             c.action == Action::Shouminkan || c.action == Action::Shouminchan ||
             c.action == Action::Shouminpon)) {
            throw std::invalid_argument("Mase cannot call pon or kan");
        }
        if (c.action == Action::DeclareLeftHand) {
            if (c.player < 0 || c.player >= 4 || c.tile || !c.consumed.empty() ||
                !c.choice.empty() || state_.phase == Phase::Ended ||
                !cardAvailable(state_, c.player, mayaYukikoCard) ||
                state_.mayaLeftHandUsed[c.player]) {
                throw std::invalid_argument("Invalid left-hand declaration");
            }
            GameState next = state_;
            next.mayaLeftHandUsed[c.player] = true;
            next.mayaLeftHandActive[c.player] = true;
            next.history.push_back({c, {}, {}, false, false});
            validateIntegrity(next);
            state_ = std::move(next);
            return;
        }
        if (c.player >= 0 && c.player < 4 && state_.phase == Phase::Discard &&
            state_.mairuPeekedTile[c.player] &&
            ((c.action != Action::Discard && c.action != Action::DiscardFaceDown &&
              c.action != Action::Riichi) ||
             c.tile != state_.mairuPeekedTile[c.player])) {
            throw std::invalid_argument("Mairu must discard the peeked tile");
        }
        if (state_.phase == Phase::Prevention) {
            const PreventionWindow& window = *state_.prevention;
            if (c.player != window.responder || c.tile || !c.consumed.empty() ||
                !c.choice.empty() ||
                (c.action != Action::Prevent && c.action != Action::Pass)) {
                throw std::invalid_argument("Invalid prevention response");
            }
            bool prevented = c.action == Action::Prevent;
            Game resumed = *this;
            GameState& next = resumed.state_;
            PreventionWindow proposal = window;
            next.prevention.reset();
            next.phase = proposal.kind == PreventionKind::Call ? Phase::Reaction
                         : proposal.kind == PreventionKind::TileSwap
                             ? proposal.resumePhase
                                                                      : Phase::Discard;
            if (prevented) {
                if (!cardAvailable(next, c.player, motouchiNarukaCard) ||
                    next.players[c.player].score < 1000 ||
                    next.cardBetPot > std::numeric_limits<int>::max() - 1000) {
                    throw std::invalid_argument("Naruka cannot pay to prevent");
                }
                next.players[c.player].score -= 1000;
                next.cardBetPot += 1000;
                if (proposal.kind == PreventionKind::Call) {
                    next.reaction->callsPrevented = true;
                    for (std::optional<Command>& response : next.reaction->responses) {
                        if (response && isCall(response->action)) {
                            response->action = Action::Pass;
                            response->tile.reset();
                            response->consumed.clear();
                        }
                    }
                }
            }
            next.history.push_back({c, {}, {}, false, false, proposal.proposed});
            if (prevented && proposal.proposed.action == Action::TokiSwap) {
                state_ = std::move(resumed.state_);
                return;
            }
            if (prevented && proposal.proposed.action == Action::Choose &&
                proposal.proposed.choice.rfind("awai:swap:", 0) == 0) {
                resumed.advanceChoice(next);
                validateIntegrity(next);
                state_ = std::move(next);
                return;
            }
            Command continuation = proposal.proposed;
            if (prevented) {
                if (proposal.kind == PreventionKind::FaceDownDiscard) {
                    if (continuation.action == Action::Riichi) {
                        next.momokoFaceUpOverride = true;
                    } else {
                        continuation.action = Action::Discard;
                    }
                } else if (proposal.kind == PreventionKind::TileSwap ||
                           isCall(continuation.action)) {
                    continuation = {Action::Pass, proposal.proposed.player, {}};
                    if (proposal.resumePhase == Phase::Funakubo) {
                        continuation.choice = "funakubo:complete";
                    }
                }
            }
            resumed.applyInternal(continuation, true);
            state_ = std::move(resumed.state_);
            return;
        }
        if (state_.phase == Phase::Funakubo) {
            if (!state_.funakubo || c.player < 0 || c.player >= 4 || c.tile ||
                (c.action != Action::Choose &&
                 !(preventionResolved && c.action == Action::Pass))) {
                throw std::invalid_argument("Invalid Funakubo response");
            }
            GameState next = state_;
            FunakuboWindow& window = *next.funakubo;
            if (preventionResolved && c.action == Action::Pass &&
                c.choice == "funakubo:complete" && c.player == window.owner &&
                c.consumed.empty()) {
                finishFunakubo(next, false);
            } else if (c.choice == "funakubo:decline" &&
                       c.action == Action::Choose) {
                if (!c.consumed.empty() || next.players[c.player].score < 1500 ||
                    (c.player != window.owner &&
                     next.players[window.owner].score >
                         std::numeric_limits<int>::max() - 1500)) {
                    throw std::invalid_argument("Funakubo refusal requires 1,500 points");
                }
                if (c.player != window.owner) {
                    next.players[c.player].score -= 1500;
                    next.players[window.owner].score += 1500;
                    next.funakuboPayments.push_back({c.player, window.owner, 1500});
                }
                next.history.push_back({c, {}, {}, false, false});
                finishFunakubo(next, false);
            } else if (c.choice == "funakubo:tiles") {
                if (c.player != window.first && c.player != window.second) {
                    throw std::invalid_argument("Player was not selected by Funakubo");
                }
                if (window.selections[c.player] || c.consumed.size() != 3 ||
                    std::set<TileId>(c.consumed.begin(), c.consumed.end()).size() != 3) {
                    throw std::invalid_argument("Funakubo requires three distinct tiles");
                }
                const std::vector<TileId>& hand = next.players[c.player].hand.concealed;
                for (TileId tile : c.consumed) {
                    if (tile == flowerTileId ||
                        std::find(hand.begin(), hand.end(), tile) == hand.end()) {
                        throw std::invalid_argument("Funakubo tile is not in hand");
                    }
                }
                window.selections[c.player] =
                    std::array<TileId, 3>{c.consumed[0], c.consumed[1], c.consumed[2]};
                next.history.push_back({c, {}, {}, false, false});
                if (window.selections[window.first] &&
                    window.selections[window.second]) {
                    std::optional<int> naruka = narukaSeat(next);
                    if (naruka) {
                        next.phase = Phase::Prevention;
                        next.prevention = PreventionWindow{
                            PreventionKind::TileSwap, *naruka,
                            {Action::Choose, window.owner, {}, {}, "funakubo:complete"},
                            Phase::Funakubo};
                    } else {
                        finishFunakubo(next, true);
                    }
                }
            } else if (c.choice == "funakubo:complete" && preventionResolved &&
                       c.player == window.owner && c.consumed.empty() &&
                       window.selections[window.first] &&
                       window.selections[window.second]) {
                finishFunakubo(next, true);
            } else {
                throw std::invalid_argument("Unknown Funakubo response");
            }
            validateIntegrity(next);
            state_ = std::move(next);
            return;
        }
        if (state_.phase == Phase::Choice) {
            const ChoiceWindow& window = *state_.choice;
            if (c.action == Action::Pass && !window.options.empty() &&
                window.options.front().rfind("nanpo:", 0) == 0) {
                throw std::invalid_argument("Nanpo's South effect is mandatory");
            }
            if (c.action == Action::Pass && !window.options.empty() &&
                window.options.front() == "miharu:manzu" &&
                state_.players[window.player].discardHistory.size() == 6) {
                throw std::invalid_argument("Miharu must declare a suit before her seventh discard");
            }
            if (c.action == Action::Pass && !window.options.empty() &&
                window.options.front() == "kasumi:manzu") {
                throw std::invalid_argument("Kasumi must declare a category");
            }
            if (c.action == Action::Pass && !window.options.empty() &&
                window.options.front().rfind("sumire:", 0) == 0 &&
                window.point == TimingPoint::BeforeDiscard &&
                state_.players[c.player].discardHistory.empty()) {
                throw std::invalid_argument("Sumire must choose an opponent");
            }
            if (c.action == Action::Pass && !window.options.empty() &&
                window.options.front().rfind("hiroko:", 0) == 0) {
                throw std::invalid_argument("Hiroko's pass is mandatory");
            }
            bool ryuukaDeclaration = !window.options.empty() &&
                window.options.front() == "ryuuka:declare" &&
                c.choice.rfind("ryuuka:declare:", 0) == 0;
            if (c.action == Action::Pass && !window.options.empty() &&
                (window.options.front().rfind("awai:", 0) == 0 ||
                 window.options.front().rfind("ryuuka:", 0) == 0)) {
                throw std::invalid_argument("Card choice is mandatory");
            }
            if (c.player != window.player || c.tile || !c.consumed.empty() ||
                (c.action != Action::Pass && c.action != Action::Choose) ||
                (c.action == Action::Pass && !c.choice.empty()) ||
                (c.action == Action::Choose && !ryuukaDeclaration &&
                 std::find(window.options.begin(), window.options.end(), c.choice) ==
                     window.options.end())) {
                throw std::invalid_argument("Invalid timing choice");
            }
            GameState next = state_;
            if (window.point != TimingPoint::OffTurnEvent &&
                window.policy == timing_.size()) {
                if (window.options.front().rfind("funakubo:", 0) == 0) {
                    if (c.action == Action::Choose) {
                        if (c.choice.size() != 12 || c.choice[10] != ':') {
                            throw std::logic_error("Invalid Funakubo pair option");
                        }
                        int first = c.choice[9] - '0';
                        int second = c.choice[11] - '0';
                        int milestone = next.players[c.player].discardHistory.empty() ? 0 : 1;
                        next.funakuboUsed[c.player][milestone] = true;
                        next.funakubo = FunakuboWindow{c.player, first, second, {}, window};
                        next.choice.reset();
                        next.phase = Phase::Funakubo;
                        next.history.push_back({c, {}, {}, false, false});
                        validateIntegrity(next);
                        state_ = std::move(next);
                        return;
                    }
                } else if (window.options.front() == "jun:face-down") {
                    next.junIppatsuChoicePending = false;
                    if (c.action == Action::Choose) {
                        next.pendingExtraTurnPlayer.reset();
                        next.junFaceDownChoice = true;
                    }
                } else {
                    next.duelDecided[c.player] = true;
                    if (c.action == Action::Choose) {
                        int rival = c.choice.back() - '0';
                        next.duel = DuelState{c.player, rival};
                    }
                }
            } else if (c.action == Action::Choose) {
                if (!preventionResolved &&
                    timing_[window.policy]->proposesTileSwap(state_, window.point,
                                                               c.player, c.choice)) {
                    std::optional<int> naruka = narukaSeat(state_);
                    if (naruka) {
                        GameState probe = state_;
                        if (window.point == TimingPoint::OffTurnEvent) {
                            timing_[window.policy]->resolveEvent(
                                probe, *state_.offTurnEvent, c.player, c.choice);
                        } else {
                            timing_[window.policy]->resolve(probe, window.point,
                                                            c.player, c.choice);
                        }
                        rebuildFuritenTiles(probe);
                        refreshMeldLegality(probe);
                        if (probe.phase != Phase::Choice || !probe.choice ||
                            probe.choice->point != window.point ||
                            probe.choice->anchor != window.anchor ||
                            probe.choice->nextSlot != window.nextSlot ||
                            probe.choice->player != window.player ||
                            probe.choice->policy != window.policy ||
                            probe.choice->resumePhase != window.resumePhase ||
                            probe.choice->options != window.options) {
                            throw std::logic_error("Timing effect changed its own window");
                        }
                        validateIntegrity(probe);
                        next.phase = Phase::Prevention;
                        next.prevention = PreventionWindow{PreventionKind::TileSwap, *naruka, c};
                        validateIntegrity(next);
                        state_ = std::move(next);
                        return;
                    }
                }
                if (window.point == TimingPoint::OffTurnEvent) {
                    timing_[window.policy]->resolveEvent(next, *state_.offTurnEvent,
                                                         c.player, c.choice);
                } else {
                    timing_[window.policy]->resolve(next, window.point, c.player, c.choice);
                }
                rebuildFuritenTiles(next);
                refreshMeldLegality(next);
                if (next.phase != Phase::Choice || !next.choice ||
                    next.choice->point != window.point ||
                    next.choice->anchor != window.anchor ||
                    next.choice->nextSlot != window.nextSlot ||
                    next.choice->player != window.player ||
                    next.choice->policy != window.policy ||
                    next.choice->resumePhase != window.resumePhase ||
                    next.choice->options != window.options ||
                    (window.point == TimingPoint::OffTurnEvent &&
                     (!next.offTurnEvent || !state_.offTurnEvent ||
                      next.offTurnEvent->kind != state_.offTurnEvent->kind ||
                      next.offTurnEvent->actor != state_.offTurnEvent->actor ||
                      next.offTurnEvent->sourcePlayer != state_.offTurnEvent->sourcePlayer ||
                      next.offTurnEvent->tile != state_.offTurnEvent->tile ||
                      next.offTurnEvent->action != state_.offTurnEvent->action ||
                      next.offTurnEvent->faceDown != state_.offTurnEvent->faceDown))) {
                    throw std::logic_error("Timing effect changed its own window");
                }
            }
            next.history.push_back({c, {}, {}, false, false});
            advanceChoice(next);
            validateIntegrity(next);
            state_ = std::move(next);
            return;
        }
        if (state_.phase == Phase::DrawReveal) {
            if (c.player < 0 || c.player >= 4 || c.tile || !c.consumed.empty() ||
                !c.choice.empty() || state_.drawReveal->responded[c.player] ||
                (c.action != Action::ShowTenpai && c.action != Action::Pass)) {
                throw std::invalid_argument("Invalid tenpai declaration");
            }
            GameState next = state_;
            next.drawReveal->responded[c.player] = true;
            next.drawReveal->show[c.player] = c.action == Action::ShowTenpai;
            next.history.push_back({c, {}, {}, false, false});
            if (std::all_of(next.drawReveal->responded.begin(),
                            next.drawReveal->responded.end(),
                            [](bool responded) { return responded; })) {
                settleDraw(next, EndReason::ExhaustiveDraw);
            }
            validateIntegrity(next);
            state_ = std::move(next);
            return;
        }
        if (c.action == Action::Call) {
            throw std::logic_error("Generic calls are not implemented");
        }
        if (state_.phase == Phase::Reaction) {
            std::vector<Command> options = legalReactions(c.player);
            auto matches = [&](const Command& option) {
                std::vector<TileId> a = option.consumed, b = c.consumed;
                std::sort(a.begin(), a.end());
                std::sort(b.begin(), b.end());
                return c.action == option.action && c.tile == option.tile &&
                       c.choice == option.choice && a == b;
            };
            if (std::none_of(options.begin(), options.end(), matches)) {
                throw std::invalid_argument("Invalid reaction");
            }
            bool finalResponse = true;
            bool anyCall = isCall(c.action);
            for (int player = 0; player < 4; ++player) {
                if (player == state_.reaction->discarder || player == c.player) {
                    continue;
                }
                finalResponse &= state_.reaction->responses[player].has_value();
                anyCall |= state_.reaction->responses[player] &&
                           isCall(state_.reaction->responses[player]->action);
            }
            if (!preventionResolved && finalResponse && anyCall &&
                state_.reaction->kind == ReactionKind::Discard &&
                narukaSeat(state_) == state_.reaction->discarder) {
                GameState next = state_;
                if (c.action == Action::Daiminkan &&
                    !next.reaction->haoKanPaid[c.player]) {
                    payHaoKan(next, c.player, c.action, next.reaction->discarder);
                    next.reaction->haoKanPaid[c.player] = true;
                }
                next.phase = Phase::Prevention;
                next.prevention = PreventionWindow{PreventionKind::Call,
                                                   state_.reaction->discarder, c};
                validateIntegrity(next);
                state_ = std::move(next);
                return;
            }
            GameState next = state_;
            if (c.action == Action::Daiminkan &&
                !next.reaction->haoKanPaid[c.player]) {
                payHaoKan(next, c.player, c.action, next.reaction->discarder);
                next.reaction->haoKanPaid[c.player] = true;
            }
            if (next.mode == GameMode::Saki && c.action == Action::Pass &&
                next.players[c.player].riichi &&
                next.reaction->kind == ReactionKind::Discard &&
                next.players[next.reaction->discarder].pond.back().faceUp &&
                !saeRestricts(next, c.player) &&
                !makoRequiresTenpaiDeclaration(next, c.player) &&
                !cardAvailable(next, c.player, atagoHiroeCard)) {
                next.riichiPassedTypes[c.player][tileType(next.reaction->tile)] = true;
            }
            bool declinedWin = c.action != Action::Win &&
                std::any_of(options.begin(), options.end(), [](const Command& option) {
                    return option.action == Action::Win;
                });
            if (c.action != Action::Win && !declinedWin &&
                !saeRestricts(state_, c.player) &&
                !makoRequiresTenpaiDeclaration(state_, c.player) &&
                (state_.reaction->kind != ReactionKind::Discard ||
                 state_.players[state_.reaction->discarder].pond.back().faceUp)) {
                for (TileId tile : reactionWinTiles(state_, *state_.reaction,
                                                     c.player)) {
                    if (!structurallyComplete(state_, c.player, tile, false)) {
                        continue;
                    }
                    if (state_.reaction->kind == ReactionKind::Ankan ||
                        state_.reaction->kind == ReactionKind::Anchan) {
                        try {
                            WinContext context = winContext(state_, c.player,
                                                            state_.reaction->discarder,
                                                            tile, false);
                            ScoreResult score = scoreWin(state_, context);
                            bool kokushi = std::any_of(
                                score.yaku.begin(), score.yaku.end(), [](const Yaku& yaku) {
                                    return yaku.name == "kokushi musou";
                                });
                            if (!kokushi) {
                                continue;
                            }
                        } catch (const std::invalid_argument&) {
                            continue;
                        }
                    }
                    declinedWin = true;
                    break;
                }
            }
            if (declinedWin) {
                Player& player = next.players[c.player];
                if (!(next.reaction->kind == ReactionKind::Shouminkan &&
                      cardAvailable(next, next.reaction->discarder,
                                    oohoshiAwaiCard))) {
                    if (player.riichi) {
                        player.riichiFuriten = true;
                    } else {
                        player.temporaryFuriten = true;
                    }
                }
            }
            next.reaction->responses[c.player] = c;
            next.history.push_back({c, c.tile, {}, false, false});
            bool complete = true;
            for (int p = 0; p < 4; ++p) {
                if (p != next.reaction->discarder && !next.reaction->responses[p]) {
                    complete = false;
                }
            }
            if (complete) {
                ReactionWindow window = *next.reaction;
                int highestPriority = std::numeric_limits<int>::min();
                if (window.kind == ReactionKind::Discard) {
                    for (int distance = 1; distance < 4; ++distance) {
                        const Command& response =
                            *window.responses[(window.discarder + distance) % 4];
                        if (response.action != Action::Pass) {
                            highestPriority = std::max(
                                highestPriority, reactions_->priority(next, response));
                        }
                    }
                }
                size_t winsBefore = next.wins.size();
                int winningGroup = next.wins.empty()
                    ? 0 : next.wins.back().winningGroup + 1;
                bool anyRon = false;
                for (int distance = 1; distance < 4; ++distance) {
                    const Command& response = *window.responses[(window.discarder + distance) % 4];
                    if (response.action == Action::Win) {
                        if (window.kind != ReactionKind::Discard ||
                            reactions_->priority(next, response) == highestPriority) {
                            std::optional<TileId> historicalRonTile;
                            TileId scoringTile = *response.tile;
                            if (response.choice.rfind("sumire:", 0) == 0) {
                                historicalRonTile = *response.tile;
                                std::optional<TileId> candidate = historicalScoringTile(
                                    next, response.player, *historicalRonTile);
                                if (!candidate) {
                                    throw std::logic_error("Historical ron tile is unavailable");
                                }
                                scoringTile = *candidate;
                            }
                            settleWin(next, response.player, window.discarder,
                                      scoringTile, false, historicalRonTile,
                                      false, !anyRon);
                            anyRon = true;
                        } else if (next.players[response.player].riichi) {
                            next.players[response.player].riichiFuriten = true;
                        } else {
                            next.players[response.player].temporaryFuriten = true;
                        }
                    }
                }
                if (anyRon) {
                    for (size_t index = winsBefore; index < next.wins.size(); ++index) {
                        next.wins[index].winningGroup = winningGroup;
                    }
                    next.reaction.reset();
                    next.pendingExtraTurnPlayer.reset();
                    next.pendingExtraTurnSource.reset();
                    next.pendingTurnInterruption.reset();
                    if (next.wins.size() == winsBefore + 1 &&
                        cardAvailable(next, next.wins.back().winner,
                                      niemannLottaCard)) {
                        int lotta = next.wins.back().winner;
                        next.retired[lotta] = true;
                        next.openingInterrupted = true;
                        next.turnIsExtra = false;
                        next.turnAdvanceDiscarder.reset();
                        next.callThisTurn.reset();
                        next.forbiddenDiscards.clear();
                        if (activeCount(next) > 1) {
                            if (next.wall.empty()) {
                                beginExhaustiveDraw(next);
                            } else {
                                next.currentPlayer = nextActive(next, lotta);
                                next.phase = Phase::Draw;
                                next.replacementDraw = false;
                                next.lastLiveDraw = false;
                                startCheckpoint(next, TimingPoint::BeforeDraw);
                            }
                            validateIntegrity(next);
                            state_ = std::move(next);
                            return;
                        }
                    }
                    next.phase = Phase::Ended;
                    next.endReason = EndReason::Win;
                    finalizeRound(next);
                    validateIntegrity(next);
                    state_ = std::move(next);
                    return;
                }
                std::vector<OffTurnEvent> resolvedEvents;
                if (window.pendingRiichi) {
                    resolvedEvents.push_back({OffTurnEventKind::RiichiAccepted,
                                              window.discarder, std::nullopt,
                                              window.tile, Action::Riichi, false});
                }
                if (window.kind != ReactionKind::Discard) {
                    next.reaction.reset();
                    if (window.kind == ReactionKind::Kita) {
                        next.callThisTurn = Action::Kita;
                        next.pendingReplacement = true;
                        next.replacementDraw = false;
                        next.phase = Phase::Draw;
                        dispatchOffTurnEvents(next,
                            {{OffTurnEventKind::CallResolved, window.discarder,
                              std::nullopt, window.tile, Action::Kita, false}},
                            TimingPoint::BeforeReplacementDraw);
                        validateIntegrity(next);
                        state_ = std::move(next);
                        return;
                    }
                    completeKan(next, *window.kanCommand, -1);
                    dispatchOffTurnEvents(next,
                        {{OffTurnEventKind::CallResolved, window.discarder,
                          std::nullopt, window.tile, window.kanCommand->action, false}},
                        TimingPoint::AfterReaction);
                    validateIntegrity(next);
                    state_ = std::move(next);
                    return;
                }
                if (window.pendingRiichi) {
                    Player& declarer = next.players[window.discarder];
                    if (cardAvailable(next, window.discarder, anetaiToyoneCard)) {
                        next.toyoneChasingRiichi[window.discarder] =
                            std::any_of(next.players.begin(), next.players.end(),
                                        [&](const Player& opponent) {
                                            return &opponent != &declarer && opponent.riichi;
                                        });
                    }
                    declarer.score -= window.riichiBet;
                    next.riichiPot += window.riichiBet;
                    declarer.riichi = true;
                    declarer.doubleRiichi = window.doubleRiichi;
                    declarer.ippatsu = true;
                    next.hanadaExtraUra[window.discarder] = window.hanadaExtraUra;
                    next.ikedaInazumaActive[window.discarder] = window.ikedaInazuma;
                    next.ikedaInazumaUsed[window.discarder] |= window.ikedaInazuma;
                    int declarations = 0;
                    for (const Player& player : next.players) {
                        declarations += player.riichi;
                    }
                    if (declarations == 4) {
                        next.reaction.reset();
                        next.pendingTurnInterruption.reset();
                        next.endAfterOffTurnEvents = EndReason::FourRiichi;
                        dispatchOffTurnEvents(next, std::move(resolvedEvents));
                        validateIntegrity(next);
                        state_ = std::move(next);
                        return;
                    }
                }
                next.activeIndicators += next.pendingIndicators;
                next.pendingIndicators = 0;
                if (window.pendingRiichi &&
                    cardAvailable(next, window.discarder, ryuumonbuchiToukaCard)) {
                    next.toukaGuaranteedDraw[window.discarder] =
                        toukaGuaranteedRiichi(next, window.discarder);
                }
                if (next.fourKansPending) {
                    next.fourKansPending = false;
                    next.reaction.reset();
                    next.pendingTurnInterruption.reset();
                    next.endAfterOffTurnEvents = EndReason::FourKans;
                    dispatchOffTurnEvents(next, std::move(resolvedEvents));
                    validateIntegrity(next);
                    state_ = std::move(next);
                    return;
                }
                std::optional<Command> winner;
                for (int distance = 1; distance < 4; ++distance) {
                    const Command& response = *window.responses[(window.discarder + distance) % 4];
                    if (response.action != Action::Pass &&
                        reactions_->priority(next, response) == highestPriority &&
                        (!winner || reactions_->priority(next, response) >
                                        reactions_->priority(next, *winner))) {
                        winner = response;
                    }
                }
                if (winner && next.pendingTurnInterruption &&
                    cardAvailable(next, next.pendingTurnInterruption->player,
                                  yaeKobashiriCard) &&
                    next.yaeIishantenDeclared[next.pendingTurnInterruption->player] &&
                    reactions_->priority(next, *winner) < 15) {
                    winner.reset();
                }
                next.reaction.reset();
                if (winner) {
                    bool pastPon = winner->action == Action::PastPon;
                    TileId claimedTile = pastPon ? *winner->tile : window.tile;
                    Command resolvedCall = *winner;
                    if (pastPon) {
                        resolvedCall.action = Action::Pon;
                    }
                    bool wasClosed = closedHand(next.players[winner->player].hand);
                    bool brokeIppatsu = std::any_of(
                        next.players.begin(), next.players.end(),
                        [](const Player& player) { return player.ippatsu; });
                    next.pendingExtraTurnPlayer.reset();
                    next.pendingExtraTurnSource.reset();
                    next.pendingTurnInterruption.reset();
                    resolvedEvents.push_back({OffTurnEventKind::CallResolved,
                                              winner->player, window.discarder,
                                              claimedTile, resolvedCall.action, false});
                    if (winner->action == Action::Daiminkan || winner->action == Action::Chan) {
                        completeKan(next, *winner, window.discarder);
                        applySuccessfulCallEffects(next, *winner, window.discarder,
                                                   wasClosed, brokeIppatsu);
                        dispatchOffTurnEvents(next, std::move(resolvedEvents),
                                              TimingPoint::AfterReaction);
                        validateIntegrity(next);
                        state_ = std::move(next);
                        return;
                    }
                    for (Player& player : next.players) {
                        player.ippatsu = false;
                    }
                    next.openingInterrupted = true;
                    Hand& hand = next.players[winner->player].hand;
                    recordPaoOnCall(next, resolvedCall, window.discarder);
                    if (winner->action == Action::ClosedChii) {
                        if (cardAvailable(next, winner->player, mayaYukikoCard) &&
                            !next.mayaLeftHandActive[winner->player]) {
                            next.mayaLeftHandUsed[winner->player] = true;
                            next.mayaLeftHandActive[winner->player] = true;
                        }
                        hand.concealed.push_back(window.tile);
                        next.closedChiiTiles[winner->player].push_back(
                            {window.tile, window.discarder});
                        next.visibility.tileRevealTo[window.tile] = 0x0f;
                        next.visibility.tileHideFrom[window.tile] = 0;
                    } else {
                        Meld meld;
                        meld.kind = resolvedCall.action == Action::Pon ? MeldKind::Triplet
                                    : winner->action == Action::Po ? MeldKind::Pair
                                                                    : MeldKind::Sequence;
                        meld.sourcePlayer = window.discarder;
                        meld.calledTile = claimedTile;
                        meld.tiles = winner->consumed;
                        meld.tiles.push_back(claimedTile);
                        for (TileId id : winner->consumed) {
                            hand.concealed.erase(
                                std::find(hand.concealed.begin(), hand.concealed.end(), id));
                        }
                        hand.melds.push_back(std::move(meld));
                    }
                    if (pastPon) {
                        std::vector<Discard>& pond = next.players[window.discarder].pond;
                        auto old = std::find_if(pond.begin(), pond.end() - 1,
                                                [&](const Discard& discard) {
                                                    return discard.tile == claimedTile;
                                                });
                        if (old == pond.end() - 1) {
                            throw std::logic_error("Yuu's older Chun is unavailable");
                        }
                        pond.erase(old);
                        auto history = std::find_if(
                            next.players[window.discarder].discardHistory.begin(),
                            next.players[window.discarder].discardHistory.end(),
                            [&](const Discard& discard) {
                                return discard.tile == claimedTile;
                            });
                        history->claimed = true;
                    } else {
                        next.players[window.discarder].pond.pop_back();
                        next.players[window.discarder].discardHistory.back().claimed = true;
                    }
                    recordClaim(next, claimedTile, window.discarder);
                    if ((winner->action == Action::Chii ||
                         winner->action == Action::ClosedChii) &&
                        cardAvailable(next, winner->player, mayaYukikoCard)) {
                        next.mayaChiiSources[winner->player] |=
                            static_cast<std::uint8_t>(1u << window.discarder);
                    }
                    refreshMeldLegality(next);
                    if (!next.meldLegal[winner->player]) {
                        throw std::invalid_argument("Player cannot form this meld");
                    }
                    applySuccessfulCallEffects(next, resolvedCall, window.discarder,
                                               wasClosed, brokeIppatsu);
                    next.currentPlayer = winner->player;
                    next.turnIsExtra = false;
                    next.extraTurnCooldown[winner->player] = false;
                    next.phase = Phase::Discard;
                    // Forbid immediate exchange of the called tile or the other sequence endpoint.
                    next.forbiddenDiscards =
                        cardAvailable(next, winner->player, anetaiToyoneCard)
                            ? std::vector<int>{} : std::vector<int>{tileType(window.tile)};
                    if (!cardAvailable(next, winner->player, anetaiToyoneCard) &&
                        (winner->action == Action::Chii ||
                         winner->action == Action::ClosedChii)) {
                        for (int type = 0; type < 34; ++type) {
                            std::array<int, 3> t = {type, tileType(winner->consumed[0]),
                                                    tileType(winner->consumed[1])};
                            std::sort(t.begin(), t.end());
                            SequenceRule rule = sequenceRuleFor(
                                next, winner->player, next.players[winner->player].hand);
                            if (isSequence(t, rule)) {
                                next.forbiddenDiscards.push_back(type);
                            }
                        }
                    }
                } else {
                    bool fourWinds = !next.openingInterrupted;
                    int wind = -1;
                    for (const Player& player : next.players) {
                        if (player.discardHistory.size() != 1) {
                            fourWinds = false;
                            break;
                        }
                        int type = tileType(player.discardHistory.front().tile);
                        if (type < 27 || type > 30 || (wind >= 0 && type != wind)) {
                            fourWinds = false;
                            break;
                        }
                        wind = type;
                    }
                    if (fourWinds) {
                        next.pendingTurnInterruption.reset();
                        if (resolvedEvents.empty()) {
                            settleDraw(next, EndReason::FourWinds);
                        } else {
                            next.endAfterOffTurnEvents = EndReason::FourWinds;
                            dispatchOffTurnEvents(next, std::move(resolvedEvents));
                        }
                        validateIntegrity(next);
                        state_ = std::move(next);
                        return;
                    }
                    next.currentPlayer = nextActive(next, window.discarder);
                    next.phase = Phase::Draw;
                    next.turnIsExtra = false;
                    next.turnAdvanceDiscarder = window.discarder;
                    next.replacementDraw = false;
                }
                dispatchOffTurnEvents(next, std::move(resolvedEvents),
                                      TimingPoint::AfterReaction);
                if (next.turnAdvanceDiscarder && !next.choice) {
                    finishTurnAdvance(next);
                }
            }
            validateIntegrity(next);
            state_ = std::move(next);
            return;
        }
        if (c.action == Action::Anchan) {
            std::vector<Command> options = legalKans(c.player);
            std::vector<TileId> requested = c.consumed;
            std::sort(requested.begin(), requested.end());
            bool allowed = std::any_of(options.begin(), options.end(), [&](const Command& option) {
                std::vector<TileId> available = option.consumed;
                std::sort(available.begin(), available.end());
                return option.action == Action::Anchan && option.tile == c.tile &&
                       available == requested;
            });
            if (!allowed) {
                throw std::invalid_argument("Invalid Anchan declaration");
            }
            GameState next = state_;
            Hand& hand = next.players[c.player].hand;
            if (hand.drawn && structurallyComplete(state_, c.player, *hand.drawn, true)) {
                if (next.players[c.player].riichi) {
                    next.players[c.player].riichiFuriten = true;
                } else {
                    next.players[c.player].temporaryFuriten = true;
                }
            }
            for (Player& player : next.players) {
                player.ippatsu = false;
            }
            next.openingInterrupted = true;
            ReactionWindow window(c.player, *c.tile);
            window.kind = ReactionKind::Anchan;
            window.kanCommand = c;
            next.reaction = std::move(window);
            retireReactionSeats(next);
            next.phase = Phase::Reaction;
            next.history.push_back({c, c.tile, {}, false, false});
            validateIntegrity(next);
            state_ = std::move(next);
            return;
        }
        if (c.action == Action::Shouminpon) {
            if (c.player < 0 || c.player >= 4 || c.player != state_.currentPlayer ||
                state_.phase != Phase::Discard || !c.tile || !c.consumed.empty() ||
                !c.choice.empty() || state_.players[c.player].riichi ||
                !cardAvailable(state_, c.player, kakuraKurumiCard)) {
                throw std::invalid_argument("Invalid Shouminpon");
            }
            GameState next = state_;
            Hand& hand = next.players[c.player].hand;
            auto tile = std::find(hand.concealed.begin(), hand.concealed.end(), *c.tile);
            auto pair = std::find_if(hand.melds.begin(), hand.melds.end(),
                                     [&](const Meld& meld) {
                                         return meld.kind == MeldKind::Pair &&
                                                tileType(meld.tiles.front()) == tileType(*c.tile);
                                     });
            if (tile == hand.concealed.end() || pair == hand.melds.end()) {
                throw std::invalid_argument("No matching Po for Shouminpon");
            }
            for (const std::shared_ptr<const ActionPolicy>& policy : policies_) {
                validatePolicy(state_, *policy, c);
            }
            pair->kind = MeldKind::Triplet;
            pair->tiles.push_back(*c.tile);
            hand.concealed.erase(tile);
            if (hand.drawn == c.tile) {
                hand.drawn.reset();
            }
            next.openingInterrupted = true;
            for (Player& player : next.players) {
                player.ippatsu = false;
            }
            refreshMeldLegality(next);
            if (!next.meldLegal[c.player]) {
                throw std::invalid_argument("Invalid upgraded meld");
            }
            if (cardAvailable(next, c.player, someyaMakoCard) &&
                !next.extraTurnCooldown[c.player] && !next.wall.empty() &&
                (tileType(*c.tile) == 32 ||
                 (tileType(*c.tile) >= 18 && tileType(*c.tile) < 27))) {
                next.pendingExtraTurnPlayer = c.player;
            }
            next.history.push_back({c, c.tile, {}, false, false});
            dispatchOffTurnEvents(next,
                {{OffTurnEventKind::CallResolved, c.player, std::nullopt,
                  c.tile, c.action, false}}, TimingPoint::BeforeDiscard);
            validateIntegrity(next);
            state_ = std::move(next);
            return;
        }
        if (c.action == Action::Ankan || c.action == Action::Shouminkan ||
            c.action == Action::Shouminchan) {
            std::vector<Command> options = legalKans(c.player);
            auto matches = [&](const Command& option) {
                std::vector<TileId> requested = c.consumed;
                std::vector<TileId> available = option.consumed;
                std::sort(requested.begin(), requested.end());
                std::sort(available.begin(), available.end());
                return c.action == option.action && c.tile == option.tile && requested == available;
            };
            if (std::none_of(options.begin(), options.end(), matches)) {
                throw std::invalid_argument("Invalid kan declaration");
            }
            GameState next = state_;
            Hand& hand = next.players[c.player].hand;
            payHaoKan(next, c.player, c.action, -1);
            if (hand.drawn && structurallyComplete(state_, c.player, *hand.drawn, true)) {
                if (next.players[c.player].riichi) {
                    next.players[c.player].riichiFuriten = true;
                } else {
                    next.players[c.player].temporaryFuriten = true;
                }
            }
            for (Player& player : next.players) {
                player.ippatsu = false;
            }
            next.openingInterrupted = true;
            ReactionWindow window(c.player, *c.tile);
            window.kind = c.action == Action::Ankan ? ReactionKind::Ankan
                                                   : ReactionKind::Shouminkan;
            window.kanCommand = c;
            next.reaction = std::move(window);
            retireReactionSeats(next);
            next.phase = Phase::Reaction;
            next.history.push_back({c, c.tile, {}, false, false});
            validateIntegrity(next);
            state_ = std::move(next);
            return;
        }
        if (c.action == Action::Kita) {
            std::vector<TileId> options = legalKita(c.player);
            if (!c.tile || !c.consumed.empty() || !c.choice.empty() ||
                std::find(options.begin(), options.end(), *c.tile) == options.end()) {
                throw std::invalid_argument("Invalid Kita declaration");
            }
            GameState next = state_;
            Hand& hand = next.players[c.player].hand;
            if (hand.drawn && structurallyComplete(state_, c.player, *hand.drawn, true)) {
                if (next.players[c.player].riichi) {
                    next.players[c.player].riichiFuriten = true;
                } else {
                    next.players[c.player].temporaryFuriten = true;
                }
            }
            hand.concealed.erase(std::find(hand.concealed.begin(), hand.concealed.end(), *c.tile));
            hand.drawn.reset();
            next.kitaTiles[c.player].push_back(*c.tile);
            next.visibility.tileRevealTo[*c.tile] = 0x0f;
            next.visibility.tileHideFrom[*c.tile] = 0;
            for (Player& player : next.players) {
                player.ippatsu = false;
            }
            next.openingInterrupted = true;
            ReactionWindow window(c.player, *c.tile);
            window.kind = ReactionKind::Kita;
            next.reaction = std::move(window);
            retireReactionSeats(next);
            next.phase = Phase::Reaction;
            next.history.push_back({c, c.tile, {}, false, false});
            validateIntegrity(next);
            state_ = std::move(next);
            return;
        }
        if (!c.consumed.empty()) {
            throw std::invalid_argument("Unexpected consumed tiles");
        }
        if (c.player < 0 || c.player >= 4 || c.player != state_.currentPlayer ||
            state_.phase == Phase::Ended) {
            throw std::invalid_argument("Player cannot act now");
        }
        if (c.action == Action::Draw && (state_.phase != Phase::Draw || c.tile)) {
            throw std::invalid_argument("Invalid draw command");
        }
        if ((c.action == Action::Discard || c.action == Action::DiscardFaceDown ||
             c.action == Action::Riichi ||
             c.action == Action::DeclareIishanten) &&
            (state_.phase != Phase::Discard || !c.tile)) {
            throw std::invalid_argument("Invalid discard command");
        }
        if (state_.phase == Phase::Discard &&
            state_.yaeIishantenDeclared[c.player] &&
            !state_.players[c.player].riichi) {
            if (state_.yaeMustRiichi[c.player] && c.action != Action::Riichi) {
                throw std::invalid_argument("Yae must declare riichi after claiming tenpai");
            }
            if ((c.action == Action::Discard ||
                 c.action == Action::DiscardFaceDown) &&
                c.tile != state_.players[c.player].hand.drawn) {
                throw std::invalid_argument("Yae must tsumogiri until riichi");
            }
        }
        if (c.action == Action::DeclareIishanten) {
            if (!cardAvailable(state_, c.player, yaeKobashiriCard) ||
                state_.yaeIishantenDeclared[c.player] ||
                state_.players[c.player].riichi || !c.choice.empty() ||
                !closedHand(state_.players[c.player].hand)) {
                throw std::invalid_argument("Yae iishanten declaration unavailable");
            }
            Hand after = state_.players[c.player].hand;
            std::vector<TileId>::iterator tile =
                std::find(after.concealed.begin(), after.concealed.end(), *c.tile);
            if (tile == after.concealed.end()) {
                throw std::invalid_argument("Yae declaration tile is not in hand");
            }
            after.concealed.erase(tile);
            after.drawn.reset();
            if (handRules_->distance(after) != 1) {
                throw std::invalid_argument("Yae declaration must leave iishanten");
            }
        }
        if ((c.action == Action::Discard || c.action == Action::DiscardFaceDown) &&
            cardAvailable(state_, c.player, haoHuiyuCard) &&
            state_.players[c.player].discardHistory.empty() &&
            !state_.haoSuit[c.player]) {
            throw std::invalid_argument("Hao must declare a suit before her first discard");
        }
        if ((c.action == Action::Discard || c.action == Action::DiscardFaceDown ||
             c.action == Action::Riichi) &&
            cardAvailable(state_, c.player, yoshitomeMiharuCard) &&
            !state_.miharuSuit[c.player] &&
            state_.players[c.player].discardHistory.size() == 6) {
            throw std::invalid_argument("Miharu must declare a suit before her seventh discard");
        }
        if (c.action == Action::Discard && !preventionResolved &&
            momokoFaceDownRequired(state_, c.player)) {
            c.action = Action::DiscardFaceDown;
        }
        if (c.action == Action::DiscardFaceDown) {
            if (!faceDownAllowed(state_, c.player, *c.tile, policies_)) {
                throw std::invalid_argument("Facedown discard is not permitted");
            }
        }
        if (c.action == Action::Riichi) {
            if (cardAvailable(state_, c.player, usuzawaSaeCard) &&
                (c.choice.size() != 5 || c.choice.rfind("sae:", 0) != 0 ||
                 c.choice[4] < '0' || c.choice[4] > '3' ||
                 c.choice[4] - '0' == c.player)) {
                throw std::invalid_argument("Sae must choose an opponent for riichi");
            }
            std::vector<TileId> choices = legalRiichiDiscards(c.player, c.choice);
            if (std::find(choices.begin(), choices.end(), *c.tile) == choices.end()) {
                throw std::invalid_argument("Invalid riichi declaration or discard");
            }
        }
        if (c.action == Action::Discard || c.action == Action::DiscardFaceDown) {
            if (!c.choice.empty() && c.choice != "mako:tenpai") {
                throw std::invalid_argument("Invalid discard declaration");
            }
            if (c.choice == "mako:tenpai") {
                std::vector<TileId> choices = legalTenpaiDeclarationDiscards(c.player);
                if (std::find(choices.begin(), choices.end(), *c.tile) == choices.end()) {
                    throw std::invalid_argument("Tenpai declaration requires a tenpai discard");
                }
            }
        }
        if (c.action == Action::NineTerminals && (c.tile || !canNineTerminals(c.player))) {
            throw std::invalid_argument("Invalid nine-terminals declaration");
        }
        if (c.action == Action::Win &&
            (state_.phase != Phase::Discard || !state_.players[c.player].hand.drawn ||
             c.tile != state_.players[c.player].hand.drawn ||
             !structurallyComplete(state_, c.player, *c.tile, true))) {
            throw std::invalid_argument("Invalid tsumo declaration");
        }
        for (const std::shared_ptr<const ActionPolicy>& policy : policies_) {
            validatePolicy(state_, *policy, c);
        }
        if (c.action == Action::Win) {
            WinContext context = winContext(state_, c.player, c.player, *c.tile, true);
            if (!scoreWin(state_, context).eligible) {
                throw std::invalid_argument("Winning hand is not eligible");
            }
        }
        if ((c.action == Action::DiscardFaceDown ||
             (c.action == Action::Riichi &&
              momokoFaceDownRequired(state_, c.player))) &&
            !preventionResolved) {
            const Hand& hand = state_.players[c.player].hand;
            if (std::find(hand.concealed.begin(), hand.concealed.end(), *c.tile) ==
                    hand.concealed.end() ||
                std::find(state_.forbiddenDiscards.begin(), state_.forbiddenDiscards.end(),
                          tileType(*c.tile)) != state_.forbiddenDiscards.end() ||
                (state_.players[c.player].riichi && hand.drawn != c.tile)) {
                throw std::invalid_argument("Invalid facedown discard tile");
            }
            std::optional<int> naruka = narukaSeat(state_);
            if (naruka) {
                GameState proposed = state_;
                proposed.phase = Phase::Prevention;
                proposed.prevention = PreventionWindow{PreventionKind::FaceDownDiscard,
                                                       *naruka, c};
                validateIntegrity(proposed);
                state_ = std::move(proposed);
                return;
            }
        }
        GameState next = state_; // All checks and mutations happen before authoritative commit.
        if (c.action == Action::Riichi &&
            cardAvailable(next, c.player, takeiHisaCard)) {
            std::vector<TileId> choices = legalRiichiDiscards(c.player, c.choice);
            auto afterDiscard = [&](TileId discard) {
                Hand result = state_.players[c.player].hand;
                result.concealed.erase(std::find(result.concealed.begin(),
                                                 result.concealed.end(), discard));
                result.drawn.reset();
                return result;
            };
            Hand chosenHand = afterDiscard(*c.tile);
            std::vector<int> chosenWaits = waitsFor(state_, c.player, chosenHand);
            std::pair<int, int> chosenRank{
                static_cast<int>(chosenWaits.size()),
                hisaWaitQuality(state_, c.player, chosenHand, chosenWaits)};
            bool worse = false;
            std::array<bool, 34> otherWaits{};
            for (TileId alternative : choices) {
                if (alternative == *c.tile) {
                    continue;
                }
                Hand alternativeHand = afterDiscard(alternative);
                std::vector<int> waits = waitsFor(state_, c.player, alternativeHand);
                std::pair<int, int> rank{
                    static_cast<int>(waits.size()),
                    hisaWaitQuality(state_, c.player, alternativeHand, waits)};
                worse |= rank > chosenRank;
                for (int type : waits) {
                    otherWaits[type] = true;
                }
            }
            if (worse) {
                for (int type : chosenWaits) {
                    otherWaits[type] = false;
                }
                next.hisaAdditionalWaits[c.player] = otherWaits;
            }
        }
        if (c.action == Action::Riichi && next.duel &&
            c.player != next.duel->initiator && c.player != next.duel->rival) {
            next.duel.reset();
        }
        Hand& hand = next.players[c.player].hand;
        std::optional<TileId> tile;
        std::optional<TileLocation> drawSource;
        if (c.action == Action::Draw) {
            bool lottaFirstDraw = next.mode == GameMode::Saki &&
                !next.lottaFirstDrawPassed[c.player] &&
                next.players[c.player].discardHistory.empty() &&
                !next.pendingReplacement;
            next.lottaFirstDrawPassed[c.player] = next.mode == GameMode::Saki;
            if (lottaFirstDraw &&
                cardAvailable(next, c.player, niemannLottaCard)) {
                if (next.flowerCreated) {
                    throw std::logic_error("Flower already drawn");
                }
                next.flowerCreated = true;
                tile = flowerTileId;
                next.replacementDraw = false;
                next.lastLiveDraw = false;
            } else if (!next.matanoDrawQueue[c.player].empty()) {
                TileId reserved = next.matanoDrawQueue[c.player].front();
                auto found = std::find_if(next.setAside.begin(), next.setAside.end(),
                                          [&](const SetAsideTile& item) {
                                              return item.tile == reserved &&
                                                     item.owner == c.player;
                                          });
                if (found == next.setAside.end()) {
                    throw std::logic_error("Matano reserved tile is missing");
                }
                size_t index = static_cast<size_t>(found - next.setAside.begin());
                drawSource = TileLocation{TileZone::SetAside, index, -1};
                tile = takeDrawSource(next, *drawSource, c.player);
                next.matanoDrawQueue[c.player].erase(
                    next.matanoDrawQueue[c.player].begin());
                if (next.pendingReplacement) {
                    next.wall.skipReplacement();
                }
                next.replacementDraw = next.pendingReplacement;
                next.lastLiveDraw = false;
            } else if (next.pendingDrawSource) {
                TileLocation source = next.pendingDrawSource->location;
                drawSource = source;
                tile = takeDrawSource(next, source, c.player);
                bool awaiDraw = next.awaiPendingDraw[c.player];
                if (awaiDraw) {
                    next.awaiPendingDraw[c.player] = false;
                }
                std::vector<TileId>& ryuukaReserve = next.ryuukaReserve[c.player];
                std::vector<TileId>::iterator reserved =
                    std::find(ryuukaReserve.begin(), ryuukaReserve.end(), *tile);
                bool ryuukaDraw = reserved != ryuukaReserve.end();
                if (ryuukaDraw) {
                    ryuukaReserve.erase(reserved);
                }
                if (cardAvailable(next, c.player, shibuyaTakamiCard) &&
                    source.zone == TileZone::Pond && source.player == c.player) {
                    next.takamiPondDraw = tile;
                }
                if (next.pendingReplacement) {
                    if ((source.zone == TileZone::SetAside &&
                         next.tokiLuckyTile[c.player] == tile) ||
                        awaiDraw || ryuukaDraw) {
                        next.wall.skipReplacement();
                    } else {
                        next.wall.appendLiveEndToDeadEnd();
                    }
                }
                if (source.zone == TileZone::SetAside &&
                    next.tokiLuckyTile[c.player] == tile) {
                    next.tokiLuckyTile[c.player].reset();
                }
                next.replacementDraw = next.pendingDrawSource->countsAsRinshan;
                next.lastLiveDraw = (source.zone == TileZone::LiveWall || awaiDraw) &&
                                    !next.pendingReplacement && next.wall.empty();
            } else if (next.pendingReplacement) {
                drawSource = TileLocation{TileZone::Replacement, 0};
                tile = next.wall.drawReplacement();
                next.replacementDraw = true;
                next.lastLiveDraw = false;
            } else {
                drawSource = TileLocation{TileZone::LiveWall, 0};
                tile = next.wall.draw();
                next.replacementDraw = false;
                next.lastLiveDraw = next.wall.empty();
            }
            next.pendingDrawSource.reset();
            next.pendingReplacement = false;
            hand.concealed.push_back(*tile);
            hand.drawn = tile;
            next.toukaGuaranteedTile[c.player].reset();
            if (next.toukaGuaranteedDraw[c.player] && drawSource &&
                drawSource->zone == TileZone::LiveWall && !next.replacementDraw) {
                next.toukaGuaranteedTile[c.player] = tile;
                next.toukaGuaranteedDraw[c.player] = false;
            }
            next.hiroeIppatsuDraw[c.player].reset();
            next.hiroeIppatsuEligible[c.player] = 0;
            if (next.players[c.player].ippatsu) {
                for (int hiroe = 0; hiroe < 4; ++hiroe) {
                    if (hiroe == c.player ||
                        !cardAvailable(next, hiroe, atagoHiroeCard) ||
                        next.players[hiroe].riichi ||
                        !closedHand(next.players[hiroe].hand) ||
                        next.players[c.player].score <= next.players[hiroe].score) {
                        continue;
                    }
                    try {
                        if (!waitsFor(next, hiroe,
                                      next.players[hiroe].hand).empty()) {
                            next.hiroeIppatsuDraw[c.player] = tile;
                            next.hiroeIppatsuEligible[c.player] |=
                                static_cast<std::uint8_t>(1u << hiroe);
                        }
                    } catch (const std::invalid_argument&) {
                    }
                }
            }
            next.phase = Phase::Discard;
        } else if (c.action == Action::Win) {
            int winningGroup = next.wins.empty()
                ? 0 : next.wins.back().winningGroup + 1;
            settleWin(next, c.player, c.player, *c.tile, true);
            next.wins.back().winningGroup = winningGroup;
            if (cardAvailable(next, c.player, niemannLottaCard)) {
                next.retired[c.player] = true;
                next.openingInterrupted = true;
                next.turnIsExtra = false;
                next.turnAdvanceDiscarder.reset();
                next.pendingExtraTurnPlayer.reset();
                next.pendingExtraTurnSource.reset();
                next.callThisTurn.reset();
                next.forbiddenDiscards.clear();
                if (activeCount(next) > 1) {
                    if (next.wall.empty()) {
                        beginExhaustiveDraw(next);
                    } else {
                        next.currentPlayer = nextActive(next, c.player);
                        next.phase = Phase::Draw;
                        next.replacementDraw = false;
                        next.lastLiveDraw = false;
                        startCheckpoint(next, TimingPoint::BeforeDraw);
                    }
                } else {
                    next.phase = Phase::Ended;
                    next.endReason = EndReason::Win;
                    finalizeRound(next);
                }
            } else {
                next.phase = Phase::Ended;
                next.endReason = EndReason::Win;
                finalizeRound(next);
            }
            tile = c.tile;
        } else if (c.action == Action::NineTerminals) {
            settleDraw(next, EndReason::NineTerminals);
        } else if (c.action == Action::Discard ||
                   c.action == Action::DiscardFaceDown || c.action == Action::Riichi ||
                   c.action == Action::DeclareIishanten) {
            if (c.tile == flowerTileId) {
                throw std::invalid_argument("Flower cannot be discarded");
            }
            if (c.action == Action::DeclareIishanten) {
                next.yaeIishantenDeclared[c.player] = true;
            }
            if (c.action == Action::Riichi &&
                next.yaeIishantenDeclared[c.player]) {
                next.yaeDrawRiichi[c.player] = !next.yaeMustRiichi[c.player];
                next.yaeMustRiichi[c.player] = false;
            }
            if (next.takamiPondDraw == c.tile) {
                throw std::invalid_argument("Takami must discard a different tile");
            }
            auto it = std::find(hand.concealed.begin(), hand.concealed.end(), *c.tile);
            if (it == hand.concealed.end()) {
                throw std::invalid_argument("Tile is not in hand");
            }
            if (std::find(next.forbiddenDiscards.begin(), next.forbiddenDiscards.end(),
                          tileType(*c.tile)) != next.forbiddenDiscards.end()) {
                throw std::invalid_argument("Immediate tile exchange after calling is forbidden");
            }
            if ((next.players[c.player].riichi || next.kinueBetPlaced[c.player]) &&
                hand.drawn != c.tile) {
                throw std::invalid_argument("Riichi hand must discard the drawn tile");
            }
            next.forbiddenDiscards.clear();
            next.mairuPeekedTile[c.player].reset();
            next.takamiPondDraw.reset();
            if (hand.drawn && structurallyComplete(state_, c.player, *hand.drawn, true)) {
                if (next.players[c.player].riichi) {
                    next.players[c.player].riichiFuriten = true;
                } else {
                    next.players[c.player].temporaryFuriten = true;
                }
            }
            tile = c.tile;
            if (c.action != Action::Riichi &&
                !next.players[c.player].riichi &&
                cardAvailable(next, c.player, matsumiKuroCard)) {
                for (int index = 0; index < next.activeIndicators; ++index) {
                    if (tileType(*tile) == indicatedDora(next.wall.indicator(index))) {
                        next.kuroDoraLost[c.player] = true;
                        break;
                    }
                }
            }
            if (c.action == Action::Riichi &&
                next.nellyPreviousDealIn[c.player] &&
                cardAvailable(next, c.player, nellyVirsaladzeCard)) {
                size_t turn = next.players[c.player].discardHistory.size() + 1;
                next.nellyRiichiBonus[c.player] = turn <= 6 ? 2 : turn <= 8 ? 1 : 0;
            }
            bool faceUp = c.action != Action::DiscardFaceDown &&
                          (c.action != Action::Riichi ||
                           !momokoFaceDownRequired(next, c.player) ||
                           next.momokoFaceUpOverride);
            next.momokoFaceUpOverride = false;
            if (!faceUp && cardAvailable(next, c.player, sawamuraTomokiCard)) {
                int faceDownCount = static_cast<int>(std::count_if(
                    next.players[c.player].pond.begin(), next.players[c.player].pond.end(),
                    [](const Discard& discard) { return !discard.faceUp; }));
                int cost = 100 * faceDownCount;
                next.players[c.player].score -= cost;
                next.cardBetPot += cost;
            }
            Discard discard{*tile, hand.drawn == tile, faceUp};
            discard.riichiDeclaration = c.action == Action::Riichi;
            next.players[c.player].pond.push_back(discard);
            next.players[c.player].discardHistory.push_back(discard);
            next.sawayaExtraTurnTile[c.player].reset();
            size_t discardCount = next.players[c.player].discardHistory.size();
            if (cardAvailable(next, c.player, shishiharaSawayaCard) &&
                (discardCount == 1 || discardCount == 7 || discardCount == 13)) {
                int type = tileType(*tile);
                if (type >= 27 || type % 9 == 0 || type % 9 == 8) {
                    if (!next.wall.empty()) {
                        TileId revealed = next.wall.live().front();
                        next.visibility.tileRevealTo[revealed] = 0x0f;
                        next.visibility.tileHideFrom[revealed] = 0;
                        int revealedType = tileType(revealed);
                        if (revealedType < 27 && revealedType % 9 > 0 &&
                            revealedType % 9 < 8) {
                            next.sawayaExtraTurnTile[c.player] = revealed;
                        }
                    }
                } else {
                    int bet = 100 * (type % 9 + 1);
                    if (next.cardBetPot > std::numeric_limits<int>::max() - 3 * bet) {
                        throw std::overflow_error("Sawaya bet overflow");
                    }
                    for (int other = 0; other < 4; ++other) {
                        if (other != c.player) {
                            next.players[other].score -= bet;
                        }
                    }
                    next.cardBetPot += 3 * bet;
                }
            }
            if (next.mode == GameMode::Saki && !next.firstSecondRowTile &&
                next.players[c.player].pond.size() == 12) {
                next.firstSecondRowTile = *tile;
            }
            next.junIppatsuChoicePending = false;
            next.junFaceDownChoice = false;
            next.players[c.player].discardedTypes.push_back(tileType(*tile));
            next.shiromiFaceDownExtra[c.player] = false;
            if (next.mode == GameMode::Saki &&
                (c.choice == "mako:tenpai" || c.action == Action::Riichi)) {
                next.makoTenpaiDeclared[c.player] = true;
            }
            if (c.action == Action::Riichi &&
                cardAvailable(next, c.player, usuzawaSaeCard)) {
                next.saeTarget[c.player] = c.choice[4] - '0';
            }
            rebuildFuritenTiles(next);
            bool rinshanTsumogiri = next.replacementDraw &&
                                    hand.drawn == *tile;
            hand.concealed.erase(it);
            hand.drawn.reset();
            next.players[c.player].temporaryFuriten = false;
            bool lastLiveTile = next.lastLiveDraw;
            next.replacementDraw = false;
            next.lastLiveDraw = false;
            if (next.players[c.player].riichi) {
                next.players[c.player].ippatsu = false;
            }
            bool doubleRiichi =
                next.players[c.player].discardHistory.size() == 1 && !next.openingInterrupted;
            next.reaction =
                ReactionWindow(c.player, *tile, c.action == Action::Riichi, doubleRiichi);
            retireReactionSeats(next);
            next.reaction->lastLiveTile = lastLiveTile;
            if (rinshanTsumogiri && faceUp) {
                next.reaction->rinshanTsumogiriTile = *tile;
            }
            next.shiromiSafeDiscard[c.player] = false;
            if (faceUp && cardAvailable(next, c.player, kosegawaShiromiCard) &&
                closedHand(next.players[c.player].hand)) {
                for (int opponent = 0; opponent < 4; ++opponent) {
                    if (opponent != c.player && next.players[opponent].riichi &&
                        shiromiSafeAgainst(next, c.player, opponent,
                                           tileType(*tile))) {
                        next.shiromiSafeDiscard[c.player] = true;
                        break;
                    }
                }
            }
            if (c.action == Action::Riichi && c.choice == "hanada:half") {
                next.reaction->riichiBet = next.players[c.player].score / 2;
                next.reaction->hanadaExtraUra = hanadaIndicatorCount(next, c.player);
            } else if (c.action == Action::Riichi && c.choice == "ikeda:inazuma") {
                next.reaction->riichiBet = 5000;
                next.reaction->ikedaInazuma = true;
            }
            next.phase = Phase::Reaction;
        } else {
            throw std::invalid_argument("Unknown action");
        }
        next.history.push_back({c, tile, drawSource,
                                c.action == Action::Draw && next.replacementDraw,
                                c.action == Action::Draw && next.lastLiveDraw});
        if (c.action == Action::Draw) {
            startCheckpoint(next, TimingPoint::BeforeDiscard);
        } else if (c.action == Action::Discard ||
                   c.action == Action::DiscardFaceDown || c.action == Action::Riichi ||
                   c.action == Action::DeclareIishanten) {
            startCheckpoint(next, TimingPoint::AfterDiscard);
        }
        validateIntegrity(next);
        state_ = std::move(next);
    }
} // namespace riichi
