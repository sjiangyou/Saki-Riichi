#include "Scoring.h"
#include "../Game.h"
#include <algorithm>
#include <map>
#include <array>
#include <numeric>
#include <set>
#include <stdexcept>
#include <tuple>
namespace riichi {
    namespace {
        int interpretedType(TileId tile, const WinContext& context) {
            int type = tileType(tile);
            return context.sakiWindsAsWest && type >= 27 && type <= 30 ? 29 : type;
        }
        bool terminal(int type) {
            return type < 27 && (type % 9 == 0 || type % 9 == 8);
        }
        bool outside(int type) {
            return type >= 27 || terminal(type);
        }
        void seats(const WinContext& c) {
            if (c.winner < 0 || c.winner > 3 || c.source < 0 || c.source > 3 || c.dealer < 0 ||
                c.dealer > 3 || (c.tsumo ? c.source != c.winner : c.source == c.winner)) {
                throw std::invalid_argument("Invalid win seats or source");
            }
        }
        void validate(const Hand& hand, const WinContext& c) {
            seats(c);
            if (c.winningTile == flowerTileId ||
                std::find(hand.concealed.begin(), hand.concealed.end(),
                          flowerTileId) != hand.concealed.end()) {
                throw std::invalid_argument("Flower needs a scoring identity");
            }
            if (!c.winningTile || std::find(hand.concealed.begin(), hand.concealed.end(),
                                            *c.winningTile) == hand.concealed.end()) {
                throw std::invalid_argument("Completed hand must contain the winning tile");
            }
            if (c.roundWind < 27 || c.roundWind > 30 ||
                c.seatWind != 27 + (c.winner - c.dealer + 4) % 4) {
                throw std::invalid_argument("Invalid wind context");
            }
            bool closed = std::all_of(hand.melds.begin(), hand.melds.end(), [](const Meld& m) {
                return m.concealed;
            });
            if (((c.riichi || c.doubleRiichi) && !closed) ||
                (c.ippatsu && !(c.riichi || c.doubleRiichi)) ||
                (c.ikedaInazuma && !c.riichi) ||
                (c.replacementDraw && (!c.tsumo || c.lastTile || c.ippatsu)) ||
                (c.chankan && (c.tsumo || c.lastTile)) ||
                (c.heavenlyHand && !c.tsumo) ||
                (c.earthlyHand && !c.tsumo) ||
                (c.heavenlyHand && c.earthlyHand) ||
                ((c.heavenlyHand || c.earthlyHand) && c.chankan)) {
                throw std::invalid_argument("Inconsistent win event context");
            }
            if (c.replacementDraw &&
                std::none_of(hand.melds.begin(), hand.melds.end(), [](const Meld& m) {
                    return m.kind == MeldKind::Quad || m.kind == MeldKind::SequenceQuad;
                })) {
                throw std::invalid_argument("Replacement win requires a kan");
            }
            if (c.doraIndicators.size() > 7 || c.hanadaExtraUra < 0 ||
                (!c.uraIndicators.empty() &&
                 !(c.riichi || c.doubleRiichi || c.yoshikoUumensai ||
                   c.toyoneShiiaruRaotai || c.mokoShiisuupuutaa)) ||
                (!c.uraIndicators.empty() &&
                 (c.uraIndicators.size() < c.doraIndicators.size() ||
                  c.uraIndicators.size() > c.doraIndicators.size() +
                      (c.shizunoExtraUra ? 2 : 0) + c.hanadaExtraUra)) ||
                c.kuroDoraMultiplier < 0 || c.kuroDoraMultiplier > 2) {
                throw std::invalid_argument("Invalid active indicator count");
            }
            std::set<TileId> physical;
            auto insert = [&](TileId id) {
                tileType(id);
                if (!physical.insert(id).second) {
                    throw std::invalid_argument("Duplicate physical tile in scoring input");
                }
            };
            for (TileId id : hand.concealed) {
                insert(id);
            }
            for (const Meld& meld : hand.melds) {
                for (TileId id : meld.tiles) {
                    insert(id);
                }
            }
            for (TileId id : c.doraIndicators) {
                insert(id);
            }
            for (TileId id : c.uraIndicators) {
                insert(id);
            }
            if (hand.drawn && std::find(hand.concealed.begin(), hand.concealed.end(),
                                        *hand.drawn) == hand.concealed.end()) {
                throw std::invalid_argument("Drawn tile is not held");
            }
            if (c.tsumo && hand.drawn && hand.drawn != c.winningTile) {
                throw std::invalid_argument("Winning tile conflicts with the drawn tile");
            }
        }
        int doraType(TileId id) {
            int t = tileType(id);
            if (t < 27) {
                return t / 9 * 9 + (t + 1) % 9;
            }
            return t < 31 ? 27 + (t - 26) % 4 : 31 + (t - 30) % 3;
        }
        int reverseDoraType(TileId id) {
            int type = tileType(id);
            if (type < 27) {
                return type / 9 * 9 + (type + 8) % 9;
            }
            return type < 31 ? 27 + (type - 28 + 4) % 4
                             : 31 + (type - 32 + 3) % 3;
        }
        int rounded(int points) {
            return (points + 99) / 100 * 100;
        }
        void value(ScoreResult& r, const ScoringRules& rules) {
            r.yakuHan = 0;
            r.yakuman = 0;
            for (const Yaku& y : r.yaku) {
                r.yakuHan += y.han;
                r.yakuman += y.yakuman;
            }
            r.eligible = !r.yaku.empty();
            r.han = r.yakuHan + r.doraHan + r.uraHan + r.redHan + r.abilityHan;
            if (!r.eligible) {
                return;
            }
            if (r.yakuman) {
                r.limit = Limit::Yakuman;
                r.basePoints = 8000 * (rules.stackYakuman ? r.yakuman : 1);
            } else if (r.han >= 13 && rules.countedYakuman) {
                r.limit = Limit::CountedYakuman;
                r.basePoints = 8000;
            } else if (r.han >= 11) {
                r.limit = Limit::Sanbaiman;
                r.basePoints = 6000;
            } else if (r.han >= 8) {
                r.limit = Limit::Baiman;
                r.basePoints = 4000;
            } else if (r.han >= 6) {
                r.limit = Limit::Haneman;
                r.basePoints = 3000;
            } else {
                int raw = r.fu * (1 << (r.han + 2));
                if (r.han >= 5 || raw >= 2000 || (rules.kiriageMangan && raw == 1920)) {
                    r.limit = Limit::Mangan;
                    r.basePoints = 2000;
                } else {
                    r.basePoints = raw;
                }
            }
        }
        ScoreResult evaluate(const Counts& all, const Decomposition& d, bool closed,
                             const WinContext& c, const ScoringRules& rules,
                             int winningType) {
            ScoreResult r;
            r.decomposition = d;
            auto yaku = [&](const std::string& name, int han) {
                if (c.ikedaLastPlace && han == 1) {
                    han = 2;
                }
                r.yaku.push_back({name, han, 0});
            };
            auto yakuman = [&](const std::string& name, int multiplier = 1) {
                r.yaku.push_back({name, 13 * multiplier, multiplier});
            };
            auto allMatch = [&](auto predicate) {
                for (int t = 0; t < 34; ++t) {
                    if (all[t] && !predicate(t)) {
                        return false;
                    }
                }
                return true;
            };
            int quads = 0, triplets = 0, concealedTriplets = 0, dragons = 0, winds = 0;
            std::array<int, 34> sequences{}, chans{}, sets{};
            std::map<std::array<int, 3>, int> sequenceCounts;
            for (int i = 0; i < static_cast<int>(d.groups.size()); ++i) {
                const Group& g = d.groups[i];
                if (g.kind == MeldKind::Sequence) {
                    ++sequenceCounts[g.sequenceTypes];
                    if (isSequence(g.sequenceTypes)) {
                        ++sequences[g.type];
                    }
                } else if (g.kind == MeldKind::SequenceQuad) {
                    ++chans[g.type];
                    ++quads;
                } else {
                    ++triplets;
                    ++sets[g.type];
                    quads += g.kind == MeldKind::Quad;
                    bool concealedSet = g.concealed && (c.tsumo || i != d.winningGroup);
                    concealedTriplets += concealedSet;
                    dragons += g.type >= 31;
                    winds += g.type >= 27 && g.type <= 30;
                }
            }
            if (d.shape == HandShape::ThirteenOrphans) {
                bool thirteenSided = true;
                for (int type = 0; type < 34; ++type) {
                    bool orphan = type >= 27 || terminal(type);
                    if (all[type] - (type == winningType ? 1 : 0) !=
                        (orphan ? 1 : 0)) {
                        thirteenSided = false;
                    }
                }
                yakuman("kokushi musou",
                        rules.doubleYakumanVariants && (thirteenSided || c.heavenlyHand) ? 2 : 1);
            }
            if (concealedTriplets == 4) {
                yakuman("suuankou",
                        rules.doubleYakumanVariants &&
                                (d.wait == WaitShape::Tanki || c.heavenlyHand) ? 2 : 1);
            }
            if (dragons == 3) {
                yakuman("daisangen");
            }
            if (winds == 4 && !c.sakiWindsAsWest) {
                yakuman("daisuushii", rules.doubleYakumanVariants ? 2 : 1);
            } else if (winds == 3 && d.pair >= 27 && d.pair <= 30 &&
                       !c.sakiWindsAsWest) {
                yakuman("shousuushii");
            }
            if (allMatch([](int t) {
                    return t >= 27;
                })) {
                yakuman("tsuuiisou");
            }
            if (allMatch([](int t) {
                    return terminal(t);
                })) {
                yakuman("chinroutou");
            }
            if (allMatch([](int t) {
                    return t == 19 || t == 20 || t == 21 || t == 23 || t == 25 || t == 32;
                })) {
                yakuman("ryuuiisou");
            }
            if (quads == 4) {
                yakuman("suukantsu");
            }
            int suit = -1;
            bool oneSuit = true, honors = false;
            for (int t = 0; t < 34; ++t) {
                if (!all[t]) {
                    continue;
                }
                if (t >= 27) {
                    honors = true;
                } else if (suit == -1) {
                    suit = t / 9;
                } else if (suit != t / 9) {
                    oneSuit = false;
                }
            }
            bool noFixed = std::none_of(d.groups.begin(), d.groups.end(), [](const Group& g) {
                return g.fixed;
            });
            if (closed && noFixed && oneSuit && !honors && suit >= 0) {
                bool chuuren = all[suit * 9] >= 3 && all[suit * 9 + 8] >= 3;
                for (int n = 1; n <= 7; ++n) {
                    chuuren &= all[suit * 9 + n] >= 1;
                }
                if (chuuren) {
                    Counts base{};
                    base[suit * 9] = 3;
                    base[suit * 9 + 8] = 3;
                    for (int n = 1; n <= 7; ++n) {
                        base[suit * 9 + n] = 1;
                    }
                    bool pureWait = true;
                    for (int type = suit * 9; type < suit * 9 + 9; ++type) {
                        pureWait &=
                            all[type] - (type == winningType ? 1 : 0) == base[type];
                    }
                    yakuman("chuuren poutou",
                            rules.doubleYakumanVariants && (pureWait || c.heavenlyHand) ? 2 : 1);
                }
            }
            if (c.heavenlyHand) {
                yakuman("tenhou");
            }
            if (c.earthlyHand) {
                yakuman("chiihou");
            }
            if (!r.yaku.empty()) {
                if (c.hiroeFuritenRon) {
                    yaku("hiroe furiten ron", 1);
                }
                return r;
            }
            if (c.hiroeFuritenRon) {
                yaku("hiroe furiten ron", 1);
            }
            if (c.hisaSingleWait) {
                yaku("hisa single wait", 2);
            }
            if (c.ikedaInazuma) {
                yaku("inazuma riichi", 5);
            } else if (c.doubleRiichi) {
                yaku("double riichi", c.komakiRevealed ? 4 : 2);
            } else if (c.riichi) {
                yaku("riichi", c.komakiRevealed || c.toyoneChasingRiichi ||
                      c.yaeDrawRiichi ? 2 : 1);
            }
            if (c.ippatsu) {
                yaku("ippatsu", c.komakiRevealed ? 2 : 1);
            }
            if (c.tsumo && closed) {
                yaku("menzen tsumo", c.tomokiYaku ? 2 : 1);
            }
            if (c.replacementDraw) {
                yaku("rinshan kaihou", 1);
            }
            if (c.chankan) {
                yaku("chankan", 1);
            }
            if (c.lastTile) {
                yaku(c.tsumo ? "haitei" : "houtei", 1);
            }
            if (c.toyoneShiiaruRaotai && d.wait == WaitShape::Tanki &&
                d.groups.size() == 4 &&
                std::all_of(d.groups.begin(), d.groups.end(),
                            [](const Group& group) { return group.fixed && !group.concealed; })) {
                yaku("shiiaru raotai", 2);
            }
            if (d.shape == HandShape::Shiisuupuutaa) {
                yaku("shiisuupuutaa", 2);
                r.fu = 25;
                r.fuBreakdown.push_back({"shiisuupuutaa", 25});
                return r;
            }
            if (c.yoshikoUumensai) {
                yaku("uumensai", 3);
            }
            bool superTanyao = c.takimiYaku && allMatch([](int t) {
                return t < 27 && t % 9 >= 2 && t % 9 <= 6;
            });
            if (superTanyao) {
                yaku("super tanyao", 2);
            } else if ((closed || rules.openTanyao) && allMatch([](int t) {
                           return !outside(t);
                       })) {
                yaku("tanyao", closed && c.nodokaYaku ? 2 : 1);
            }
            if (oneSuit && suit >= 0) {
                yaku(honors ? "honitsu" : "chinitsu",
                     honors ? (closed || c.makoOpenYaku ? 3 : 2)
                            : (closed || c.makoOpenYaku ? 6 : 5));
            }
            if (allMatch([](int t) {
                    return outside(t);
                })) {
                yaku("honroutou", 2);
            }
            if (d.shape == HandShape::SevenPairs) {
                yaku("chiitoitsu", closed || c.kurumiOpenChiitoitsu ? 2 : 1);
                r.fu = 25;
                r.fuBreakdown.push_back({"seven pairs", 25});
                return r;
            }
            int pairFu = (d.pair >= 31 ? 2 : 0);
            if (d.pair == c.seatWind && d.pair == c.roundWind) {
                pairFu += rules.doubleWindPairFu;
            } else if (d.pair == c.seatWind || d.pair == c.roundWind) {
                pairFu += 2;
            }
            bool pinfu = closed && triplets == 0 && pairFu == 0 && d.wait == WaitShape::Ryanmen;
            if (pinfu) {
                yaku("pinfu", c.nodokaYaku ? 2 : 1);
            }
            int sequencePairs = 0;
            for (const std::pair<const std::array<int, 3>, int>& entry : sequenceCounts) {
                int count = entry.second;
                sequencePairs += count / 2;
            }
            for (int count : chans) {
                sequencePairs += count / 2;
            }
            if (closed && sequencePairs) {
                if (sequencePairs == 2 && c.tomokiYaku) {
                    r.yaku.clear();
                    yakuman("ryanpeikou");
                    return r;
                }
                yaku(sequencePairs == 2 ? "ryanpeikou" : "iipeikou",
                     sequencePairs == 2 ? 3 : (c.tomokiYaku ? 2 : 1));
            }
            for (int t = 31; t < 34; ++t) {
                if (sets[t]) {
                    yaku(std::string("yakuhai ") +
                             std::array<const char*, 3>{"white", "green", "red"}[t - 31],
                         1);
                }
            }
            if (sets[c.seatWind]) {
                for (int set = 0; set < (c.sakiWindsAsWest ? sets[c.seatWind] : 1);
                     ++set) {
                    yaku("yakuhai seat wind", 1);
                }
            }
            if (sets[c.roundWind]) {
                for (int set = 0; set < (c.sakiWindsAsWest ? sets[c.roundWind] : 1);
                     ++set) {
                    yaku("yakuhai round wind", 1);
                }
            }
            if (triplets == 4) {
                yaku("toitoi", 2);
            }
            if (c.matanoSankoutsu && triplets >= 3) {
                yaku("sankoutsu", closed ? 2 : 1);
            } else if (!c.matanoSankoutsu && concealedTriplets == 3) {
                yaku("sanankou", 2);
            }
            if (quads == 3) {
                yaku("sankantsu", 2);
            }
            if (dragons == 2 && d.pair >= 31) {
                yaku("shousangen", 2);
            }
            for (const std::pair<const std::array<int, 3>, int>& entry : sequenceCounts) {
                const std::array<int, 3>& pattern = entry.first;
                if (pattern[0] < 9 &&
                    sequenceCounts.contains({pattern[0] + 9, pattern[1] + 9,
                                             pattern[2] + 9}) &&
                    sequenceCounts.contains({pattern[0] + 18, pattern[1] + 18,
                                             pattern[2] + 18})) {
                    yaku("sanshoku doujun", closed || c.makoOpenYaku ? 2 : 1);
                    break;
                }
            }
            for (int n = 0; n < 6; ++n) {
                if (chans[n] && chans[9 + n] && chans[18 + n]) {
                    yaku("sanshoku doujun", closed || c.makoOpenYaku ? 2 : 1);
                    break;
                }
            }
            for (int n = 0; n < 9; ++n) {
                if (sets[n] && sets[9 + n] && sets[18 + n]) {
                    yaku("sanshoku doukou", 2);
                    break;
                }
            }
            for (int s = 0; s < 3; ++s) {
                if (sequences[9 * s] && sequences[9 * s + 3] && sequences[9 * s + 6]) {
                    yaku("ittsuu", closed || c.makoOpenYaku ? 2 : 1);
                    break;
                }
            }
            bool allOutside = outside(d.pair), hasSequence = false;
            for (const Group& g : d.groups) {
                if (g.kind == MeldKind::Sequence || g.kind == MeldKind::SequenceQuad) {
                    hasSequence = true;
                    if (g.kind == MeldKind::Sequence) {
                        allOutside &= std::any_of(
                            g.sequenceTypes.begin(), g.sequenceTypes.end(),
                            [](int type) { return type < 27 && terminal(type); });
                    } else {
                        allOutside &= g.type % 9 == 0 || g.type % 9 == 5;
                    }
                } else {
                    allOutside &= outside(g.type);
                }
            }
            if (allOutside && hasSequence) {
                yaku(honors ? "chanta" : "junchan",
                     honors ? (closed || c.makoOpenYaku ? 2 : 1)
                            : (closed || c.makoOpenYaku ? 3 : 2));
            }
            auto fu = [&](const std::string& reason, int amount) {
                if (amount) {
                    r.fuBreakdown.push_back({reason, amount});
                    r.fu += amount;
                }
            };
            fu("base", 20);
            if (pinfu && c.tsumo) {
                return r;
            }
            fu("closed ron", closed && !c.tsumo ? 10 : 0);
            fu("tsumo", c.tsumo ? 2 : 0);
            fu("value pair", pairFu);
            fu("wait", d.wait == WaitShape::Tanki || d.wait == WaitShape::Kanchan ||
                               d.wait == WaitShape::Penchan
                           ? 2
                           : 0);
            for (int i = 0; i < static_cast<int>(d.groups.size()); ++i) {
                const Group& g = d.groups[i];
                if (g.kind == MeldKind::Sequence || g.kind == MeldKind::SequenceQuad) {
                    continue;
                }
                bool concealedSet = g.concealed && (c.tsumo || i != d.winningGroup);
                int amount = 2 * (concealedSet ? 2 : 1) * (outside(g.type) ? 2 : 1) *
                             (g.kind == MeldKind::Quad ? 4 : 1);
                fu(g.kind == MeldKind::Quad ? "quad" : "triplet", amount);
            }
            if (r.fu == 20 && !closed) {
                fu("open hand minimum", 10);
            }
            fu("rounding", (r.fu + 9) / 10 * 10 - r.fu);
            return r;
        }
    } // namespace
    ScoringPolicy::ScoringPolicy(ScoringRules rules, std::shared_ptr<const HandRules> handRules)
        : rules_(std::move(rules)),
          handRules_(handRules ? std::move(handRules) : std::make_shared<HandRules>()) {
        if (rules_.doubleWindPairFu != 2 && rules_.doubleWindPairFu != 4) {
            throw std::invalid_argument("Double wind pair fu must be 2 or 4");
        }
        std::set<TileId> reds;
        for (TileId id : rules_.redFives) {
            int t = tileType(id);
            if (id >= ordinaryTileCount || t >= 27 || t % 9 != 4 ||
                !reds.insert(id).second) {
                throw std::invalid_argument("Invalid red five configuration");
            }
        }
    }
    ScoreResult ScoringPolicy::score(const Hand& hand, const WinContext& c) const {
        if (!c.jokerTile && !c.yuanInterpretationAllowed) {
            return scoreAssigned(hand, c, std::nullopt);
        }
        if (c.jokerTile && c.jokerTile != c.winningTile) {
            throw std::invalid_argument("Only the physical winning tile may be a joker");
        }
        std::vector<std::optional<TileId>> interpretations = {std::nullopt};
        if (c.yuanInterpretationAllowed) {
            for (TileId tile : hand.concealed) {
                if (tileType(tile) == 32 && tile != c.jokerTile) {
                    interpretations.push_back(tile);
                }
            }
        }
        ScoreResult best;
        bool found = false;
        auto rank = [&](const ScoreResult& result) {
            long long receipt = 0;
            if (result.eligible) {
                for (const Payment& payment : payments(c, result)) {
                    receipt += payment.points;
                }
                if (c.yuanInterpretationAllowed) {
                    receipt += 1000LL * result.yuanBonusItems * (c.tsumo ? 3 : 1);
                }
            }
            return std::tuple{receipt, result.yakuman, result.han, result.fu,
                              -result.jokerIdentity.value_or(-1),
                              -static_cast<int>(result.yuanChunAsFive)};
        };
        for (std::optional<TileId> yuanTile : interpretations) {
            WinContext assignment = c;
            assignment.yuanChunAsFive = yuanTile;
            int identities = c.jokerTile ? 34 : 1;
            for (int identity = 0; identity < identities; ++identity) {
                try {
                    ScoreResult candidate = scoreAssigned(
                        hand, assignment,
                        c.jokerTile ? std::optional<int>(identity) : std::nullopt);
                    if (!found || rank(candidate) > rank(best)) {
                        best = std::move(candidate);
                        found = true;
                    }
                } catch (const std::invalid_argument&) {
                    // This assignment does not complete the hand.
                }
            }
        }
        if (!found) {
            if (c.jokerTile) {
                throw std::invalid_argument("Guaranteed tile cannot complete the hand");
            }
            throw std::invalid_argument("Yuan interpretation cannot complete the hand");
        }
        return best;
    }
    ScoreResult ScoringPolicy::scoreAssigned(const Hand& hand, const WinContext& c,
                                             std::optional<int> jokerIdentity) const {
        validate(hand, c);
        if (jokerIdentity && (!c.jokerTile || c.jokerTile != c.winningTile ||
                              *jokerIdentity < 0 || *jokerIdentity >= 34)) {
            throw std::invalid_argument("Invalid guaranteed-tile scoring context");
        }
        if (c.yuanChunAsFive &&
            (!c.yuanInterpretationAllowed || tileType(*c.yuanChunAsFive) != 32 ||
             std::find(hand.concealed.begin(), hand.concealed.end(), *c.yuanChunAsFive) ==
                 hand.concealed.end() || c.yuanChunAsFive == c.jokerTile)) {
            throw std::invalid_argument("Invalid Yuan Chun interpretation");
        }
        int winningType = jokerIdentity.value_or(
            c.yuanChunAsFive == c.winningTile ? 13 :
            interpretedType(*c.winningTile, c));
        auto interpretedCounts = [&]() {
            Counts counts = handRules_->interpret(hand);
            if (c.sakiWindsAsWest) {
                for (int type : {27, 28, 30}) {
                    counts[29] += counts[type];
                    counts[type] = 0;
                }
            }
            if (c.yuanChunAsFive) {
                --counts[32];
                ++counts[13];
            }
            return counts;
        };
        std::vector<Decomposition> decompositions;
        if (c.sequenceRule != SequenceRule::Ordinary || c.kaoriHonorSequences ||
            c.yuanChunAsFive || c.sakiWindsAsWest || c.mokoShiisuupuutaa) {
            Counts counts = interpretedCounts();
            if (jokerIdentity) {
                int physicalType = interpretedType(*c.jokerTile, c);
                if (physicalType != winningType) {
                    --counts[physicalType];
                    ++counts[winningType];
                }
            }
            SequenceRule rule = c.sequenceRule == SequenceRule::Ordinary
                                    ? SequenceRule::Honor : c.sequenceRule;
            decompositions = winningDecompositions(counts, hand.melds, winningType, rule,
                                                    c.specialConcealedSequences,
                                                    c.sakiWindsAsWest,
                                                    c.mokoShiisuupuutaa);
        } else if (jokerIdentity) {
            decompositions = handRules_->completionsWithJoker(hand, *c.jokerTile,
                                                              winningType);
        } else {
            decompositions = handRules_->completions(hand, winningType);
        }
        if (decompositions.empty()) {
            throw std::invalid_argument("Hand is not structurally complete");
        }
        Counts all = interpretedCounts();
        if (jokerIdentity) {
            int physicalType = interpretedType(*c.jokerTile, c);
            if (physicalType != winningType) {
                if (all[physicalType] <= 0) {
                    throw std::invalid_argument("Joker tile is not in interpreted hand");
                }
                --all[physicalType];
                ++all[winningType];
            }
        }
        std::vector<TileId> physical = hand.concealed;
        bool closed = true;
        for (const Meld& m : hand.melds) {
            closed &= m.concealed;
            for (TileId id : m.tiles) {
                ++all[interpretedType(id, c)];
                physical.push_back(id);
            }
        }
        int dora = 0, ura = 0, red = 0;
        for (TileId id : c.doraIndicators) {
            dora += all[doraType(id)];
            if (c.shiromiReverseDora) {
                dora += all[reverseDoraType(id)];
            }
        }
        if (c.riichi || c.doubleRiichi || c.yoshikoUumensai ||
            c.toyoneShiiaruRaotai || c.mokoShiisuupuutaa) {
            for (TileId id : c.uraIndicators) {
                ura += all[doraType(id)];
            }
        }
        for (TileId id : physical) {
            if (jokerIdentity && id == *c.jokerTile) {
                continue;
            }
            red += std::find(rules_.redFives.begin(), rules_.redFives.end(), id) !=
                   rules_.redFives.end();
        }
        red += c.yuanChunAsFive.has_value();
        if (c.historicalRonTile && c.winningTile &&
            *c.historicalRonTile != *c.winningTile) {
            red += std::find(rules_.redFives.begin(), rules_.redFives.end(),
                             *c.historicalRonTile) != rules_.redFives.end();
            red -= std::find(rules_.redFives.begin(), rules_.redFives.end(),
                             *c.winningTile) != rules_.redFives.end();
        }
        if (c.haoCard) {
            dora = 0;
            ura = 0;
            red = 0;
        }
        ScoreResult best;
        bool first = true;
        auto rank = [&](const ScoreResult& r) {
            int receipt = 0;
            if (r.eligible) {
                for (const Payment& p : payments(c, r)) {
                    receipt += p.points;
                }
            }
            return std::tuple{receipt, r.yakuman, r.han, r.fu};
        };
        for (const Decomposition& d : decompositions) {
            ScoreResult r = evaluate(all, d, closed, c, rules_, winningType);
            r.jokerIdentity = jokerIdentity;
            r.yuanChunAsFive = c.yuanChunAsFive.has_value();
            if (c.yuanInterpretationAllowed) {
                r.yuanBonusItems = static_cast<int>(c.yuanChunAsFive.has_value()) +
                                   red + ura + static_cast<int>(c.ippatsu);
            }
            // Yakuman retain their 13-han card value but receive no ordinary bonus han.
            bool yakuman = std::any_of(r.yaku.begin(), r.yaku.end(), [](const Yaku& y) {
                return y.yakuman > 0;
            });
            if (!yakuman || c.ryuukaActive) {
                r.doraHan = dora * c.kuroDoraMultiplier + c.kitaDora;
                r.uraHan = ura;
                r.redHan = red;
            }
            if (c.kaoriNoYaku && r.yaku.empty()) {
                // Kaori's exception accepts dora-only hands and supplies one han
                // only when all ordinary bonus han are zero.
                r.yaku.push_back({"kaori no-yaku allowance", 0, 0});
                if (r.doraHan + r.uraHan + r.redHan == 0) {
                    r.abilityHan = 1;
                }
            }
            if (c.hatsumiWindYaku && !yakuman) {
                int windHan = c.hatsumiOtherWindMelds;
                if (d.pairFixed && d.pair >= 27 && d.pair <= 30) {
                    ++windHan;
                }
                for (const Group& group : d.groups) {
                    if (group.type < 27 || group.type > 30) {
                        continue;
                    }
                    if (group.kind == MeldKind::Sequence ||
                        group.kind == MeldKind::SequenceQuad) {
                        ++windHan;
                    } else if ((group.kind == MeldKind::Triplet ||
                                group.kind == MeldKind::Quad) &&
                               group.type != c.roundWind &&
                               group.type != c.seatWind) {
                        ++windHan;
                    } else if ((group.kind == MeldKind::Triplet ||
                                group.kind == MeldKind::Quad) &&
                               group.type == c.seatWind &&
                               group.type != c.roundWind) {
                        ++windHan;
                    }
                }
                if (windHan > 0) {
                    r.yaku.push_back({"hatsumi wind melds", windHan, 0});
                }
            }
            if (c.toyoneRiichiDiscard && !yakuman &&
                (c.riichi || std::any_of(r.yaku.begin(), r.yaku.end(),
                                        [](const Yaku& yaku) {
                                            return yaku.name == "shiiaru raotai";
                                        }))) {
                r.abilityHan += c.toyonePotHan;
            }
            bool ryuukaMatches = true;
            if (c.ryuukaActive) {
                for (const std::string& declared : c.ryuukaDeclaredYaku) {
                    ryuukaMatches &= std::any_of(r.yaku.begin(), r.yaku.end(),
                        [&](const Yaku& yaku) { return yaku.name == declared; });
                }
                r.yaku.erase(std::remove_if(r.yaku.begin(), r.yaku.end(),
                    [&](const Yaku& yaku) {
                        return yaku.name != "menzen tsumo" &&
                            std::find(c.ryuukaDeclaredYaku.begin(),
                                      c.ryuukaDeclaredYaku.end(), yaku.name) ==
                                c.ryuukaDeclaredYaku.end();
                    }), r.yaku.end());
                if (c.tsumo) {
                    ++r.abilityHan;
                }
            }
            value(r, rules_);
            if (!ryuukaMatches || (c.ryuukaActive && c.ryuukaDeclaredYaku.empty())) {
                r.eligible = false;
            }
            if (first || rank(r) > rank(best)) {
                best = std::move(r);
                first = false;
            }
        }
        return best;
    }
    ScoreResult ScoringPolicy::score(const GameState& state, const WinContext& c) const {
        seats(c);
        WinContext context = c;
        context.ryuukaActive = state.mode == GameMode::Saki &&
            effectiveCard(state, c.winner) == shimizudaniRyuukaCard &&
            !cardSuppressed(state, c.winner);
        if (context.ryuukaActive) {
            context.ryuukaDeclaredYaku = state.ryuukaDeclaredYaku[c.winner];
        }
        bool hao = state.mode == GameMode::Saki &&
            effectiveCard(state, c.winner) == haoHuiyuCard &&
            !cardSuppressed(state, c.winner);
        context.haoCard = hao;
        bool ikeda = state.mode == GameMode::Saki &&
            effectiveCard(state, c.winner) == ikedaKanaCard &&
            !cardSuppressed(state, c.winner);
        if (ikeda) {
            context.ikedaLastPlace = true;
            for (int player = 0; player < 4; ++player) {
                if (player != c.winner &&
                    state.players[c.winner].score >= state.players[player].score) {
                    context.ikedaLastPlace = false;
                }
            }
        }
        context.ikedaInazuma = state.mode == GameMode::Saki &&
            state.ikedaInazumaActive[c.winner];
        context.kurumiOpenChiitoitsu =
            state.mode == GameMode::Saki &&
            effectiveCard(state, c.winner) == kakuraKurumiCard &&
            !cardSuppressed(state, c.winner);
        context.tomokiYaku =
            state.mode == GameMode::Saki &&
            effectiveCard(state, c.winner) == sawamuraTomokiCard &&
            !cardSuppressed(state, c.winner);
        context.nodokaYaku =
            state.mode == GameMode::Saki &&
            effectiveCard(state, c.winner) == haramuraNodokaCard &&
            !cardSuppressed(state, c.winner);
        context.takimiYaku =
            state.mode == GameMode::Saki &&
            effectiveCard(state, c.winner) == takimiHaruCard &&
            !cardSuppressed(state, c.winner);
        context.makoOpenYaku =
            state.mode == GameMode::Saki &&
            effectiveCard(state, c.winner) == someyaMakoCard &&
            !cardSuppressed(state, c.winner);
        context.shiromiReverseDora =
            state.mode == GameMode::Saki &&
            effectiveCard(state, c.winner) == kosegawaShiromiCard &&
            !cardSuppressed(state, c.winner) &&
            std::all_of(state.players[c.winner].hand.melds.begin(),
                        state.players[c.winner].hand.melds.end(),
                        [](const Meld& meld) { return meld.concealed; });
        context.hisaSingleWait = c.hisaSingleWait;
        context.toukaDealerPayment = c.toukaDealerPayment;
        context.yuanInterpretationAllowed =
            state.mode == GameMode::Saki &&
            effectiveCard(state, c.winner) == iwadateYuanCard &&
            !cardSuppressed(state, c.winner);
        context.sakiWindsAsWest = state.mode == GameMode::Saki &&
            effectiveCard(state, c.winner) == miyanagaSakiCard &&
            !cardSuppressed(state, c.winner);
        bool toyone = state.mode == GameMode::Saki &&
            effectiveCard(state, c.winner) == anetaiToyoneCard &&
            !cardSuppressed(state, c.winner);
        context.toyoneChasingRiichi = toyone &&
            state.toyoneChasingRiichi[c.winner];
        context.toyoneShiiaruRaotai = toyone &&
            state.players[c.winner].hand.melds.size() == 4 &&
            std::all_of(state.players[c.winner].hand.melds.begin(),
                        state.players[c.winner].hand.melds.end(),
                        [](const Meld& meld) { return !meld.concealed; });
        context.toyoneRiichiDiscard = toyone && !c.tsumo &&
            state.players[c.source].riichi;
        context.toyonePotHan = static_cast<int>(
            (static_cast<long long>(state.riichiPot) + state.cardBetPot) / 1000);
        context.mokoShiisuupuutaa = state.mode == GameMode::Saki &&
            effectiveCard(state, c.winner) == tsuikiMokoCard &&
            !cardSuppressed(state, c.winner) &&
            state.players[c.winner].hand.melds.empty();
        if (context.mokoShiisuupuutaa) {
            Counts counts = state.players[c.winner].hand.counts();
            if (!c.tsumo && c.winningTile) {
                ++counts[tileType(*c.winningTile)];
            }
            context.mokoShiisuupuutaa = isShiisuupuutaa(counts);
        }
        context.yaeDrawRiichi = state.mode == GameMode::Saki &&
            effectiveCard(state, c.winner) == yaeKobashiriCard &&
            !cardSuppressed(state, c.winner) &&
            state.yaeDrawRiichi[c.winner];
        context.komakiRevealed = state.mode == GameMode::Saki &&
            effectiveCard(state, c.winner) == jindaiKomakiCard &&
            !cardSuppressed(state, c.winner) && state.komakiRevealed[c.winner];
        context.kaoriNoYaku = state.mode == GameMode::Saki &&
            effectiveCard(state, c.winner) == senooKaoriCard &&
            !cardSuppressed(state, c.winner);
        context.matanoSankoutsu = state.mode == GameMode::Saki &&
            effectiveCard(state, c.winner) == matanoSeikoCard &&
            !cardSuppressed(state, c.winner);
        context.hatsumiWindYaku = state.mode == GameMode::Saki &&
            effectiveCard(state, c.winner) == usuzumiHatsumiCard &&
            !cardSuppressed(state, c.winner);
        if (context.hatsumiWindYaku) {
            for (int player = 0; player < 4; ++player) {
                if (player == c.winner) {
                    continue;
                }
                for (const Meld& meld : state.players[player].hand.melds) {
                    if (!meld.tiles.empty() &&
                        std::all_of(meld.tiles.begin(), meld.tiles.end(), [](TileId tile) {
                            int type = tileType(tile);
                            return type >= 27 && type <= 30;
                        })) {
                        ++context.hatsumiOtherWindMelds;
                    }
                }
            }
        }
        bool specialMeld = std::any_of(
            state.players[c.winner].hand.melds.begin(),
            state.players[c.winner].hand.melds.end(), [](const Meld& meld) {
                if (meld.kind != MeldKind::Sequence || meld.tiles.size() != 3) {
                    return false;
                }
                std::array<int, 3> types = {tileType(meld.tiles[0]),
                                            tileType(meld.tiles[1]),
                                            tileType(meld.tiles[2])};
                std::sort(types.begin(), types.end());
                return !isSequence(types);
            });
        context.sequenceRule = SequenceRule::Ordinary;
        if (state.mode == GameMode::Saki &&
            (!cardSuppressed(state, c.winner) || specialMeld)) {
            std::optional<CardId> card = effectiveCard(state, c.winner);
            context.sequenceRule = card == senooKaoriCard ? SequenceRule::Honor
                                 : card == maseYuukoCard ? SequenceRule::Wrapping
                                 : card == eguchiSeraCard ? SequenceRule::Arithmetic
                                                           : SequenceRule::Ordinary;
        }
        context.kaoriHonorSequences = context.sequenceRule == SequenceRule::Honor;
        context.specialConcealedSequences = !cardSuppressed(state, c.winner);
        Hand hand = state.players[c.winner].hand;
        if (!c.tsumo && c.winningTile &&
            std::find(hand.concealed.begin(), hand.concealed.end(), *c.winningTile) ==
                hand.concealed.end()) {
            hand.concealed.push_back(*c.winningTile);
        }
        ScoreResult result = score(hand, context);
        if (hao && result.yaku.empty()) {
            result.eligible = true;
            result.basePoints = 250;
            result.han = 0;
            result.doraHan = 0;
            result.uraHan = 0;
            result.redHan = 0;
            return result;
        }
        if (!result.eligible || state.mode != GameMode::Saki) {
            return result;
        }
        if (hao) {
            result.doraHan = 0;
            result.uraHan = 0;
            result.redHan = 0;
            std::array<int, 34> owned{};
            for (TileId tile : hand.concealed) {
                ++owned[tileType(tile)];
            }
            for (const Meld& meld : hand.melds) {
                for (TileId tile : meld.tiles) {
                    ++owned[tileType(tile)];
                }
            }
            for (int count : owned) {
                result.abilityHan += count == 4;
            }
        }
        if (effectiveCard(state, c.winner) == maseYuukoCard &&
            !cardSuppressed(state, c.winner)) {
            std::array<int, 34> pondTypes{};
            for (const Discard& discard : state.players[c.winner].pond) {
                ++pondTypes[tileType(discard.tile)];
            }
            for (int count : pondTypes) {
                result.abilityHan += count >= 3;
            }
        }
        if (context.matanoSankoutsu) {
            int openPons = 0;
            for (const Meld& meld : hand.melds) {
                openPons += !meld.concealed &&
                    (meld.kind == MeldKind::Triplet || meld.kind == MeldKind::Quad);
            }
            result.abilityHan += std::max(0, openPons - 1);
        }
        bool yuu = effectiveCard(state, c.winner) == matsumiYuuCard &&
                   !cardSuppressed(state, c.winner);
        if (yuu) {
            int redTiles = 0;
            auto isRedType = [](TileId tile) {
                int type = tileType(tile);
                return type < 9 ||
                       (type >= 9 && type < 18 &&
                        std::string("135679").find('1' + type - 9) != std::string::npos) ||
                       (type >= 18 && type < 27 &&
                        std::string("1579").find('1' + type - 18) != std::string::npos) ||
                       type == 33;
            };
            for (TileId tile : hand.concealed) {
                redTiles += isRedType(tile);
            }
            for (const Meld& meld : hand.melds) {
                for (TileId tile : meld.tiles) {
                    redTiles += isRedType(tile);
                }
            }
            result.abilityHan += redTiles >= 14 ? 4 : redTiles >= 13 ? 3 :
                                 redTiles >= 11 ? 2 : redTiles >= 9 ? 1 : 0;
        }
        bool kasumi = effectiveCard(state, c.winner) == iwatoKasumiCard &&
                      !cardSuppressed(state, c.winner) &&
                      state.kasumiSuit[c.winner].has_value();
        if (kasumi) {
            int visibleCount = 0;
            int category = *state.kasumiSuit[c.winner];
            for (int owner = 0; owner < 4; ++owner) {
                if (owner == c.winner) {
                    continue;
                }
                const Hand& opponent = state.players[owner].hand;
                for (TileId tile : opponent.concealed) {
                    int type = tileType(tile);
                    bool publicTile = state.visibility.tileRevealTo[tile] == 0x0f &&
                                      state.visibility.tileHideFrom[tile] == 0;
                    bool publicHand = state.visibility.handRevealTo[owner] == 0x0f &&
                                      state.visibility.handHideFrom[owner] == 0;
                    if ((type < 27 ? type / 9 : 3) == category &&
                        (publicTile || publicHand)) {
                        ++visibleCount;
                    }
                }
                for (const Meld& meld : opponent.melds) {
                    for (TileId tile : meld.tiles) {
                        int type = tileType(tile);
                        visibleCount += (type < 27 ? type / 9 : 3) == category;
                    }
                }
            }
            result.abilityHan += visibleCount / 5;
        }
        bool mairu = effectiveCard(state, c.winner) == shirouzuMairuCard &&
                     !cardSuppressed(state, c.winner);
        if (mairu && state.mairuFaceDown[c.winner]) {
            ++result.abilityHan;
        }
        bool tomoe = effectiveCard(state, c.winner) == karijukuTomoeCard &&
                     !cardSuppressed(state, c.winner);
        if (tomoe && c.tsumo && c.winningTile && tileType(*c.winningTile) == 31) {
            result.abilityHan += 2;
        }
        bool yumi = effectiveCard(state, c.winner) == kajikiYumiCard &&
                    !cardSuppressed(state, c.winner);
        if (yumi) {
            int faceDown = 0;
            for (int owner = 0; owner < 4; ++owner) {
                if (owner == c.winner) {
                    continue;
                }
                for (const Discard& discard : state.players[owner].pond) {
                    faceDown += !discard.faceUp;
                }
            }
            result.abilityHan += faceDown / 2;
        }
        if (effectiveCard(state, c.winner) == sagimoriArataCard &&
            !cardSuppressed(state, c.winner)) {
            int pinzu = 0;
            for (TileId tile : hand.concealed) {
                int type = tileType(tile);
                pinzu += type >= 9 && type < 18;
            }
            for (const Meld& meld : hand.melds) {
                for (TileId tile : meld.tiles) {
                    int type = tileType(tile);
                    pinzu += type >= 9 && type < 18;
                }
            }
            result.abilityHan += pinzu >= 11 ? 3 : pinzu >= 9 ? 2 :
                                 pinzu >= 6 ? 1 : 0;
            result.abilityHan += c.arataWaitHan;
        }
        bool miharu = effectiveCard(state, c.winner) == yoshitomeMiharuCard &&
                      !cardSuppressed(state, c.winner) && state.miharuSuit[c.winner];
        if (miharu) {
            int suit = *state.miharuSuit[c.winner];
            bool containsSuit = std::any_of(hand.concealed.begin(), hand.concealed.end(),
                                            [&](TileId tile) {
                                                int type = tileType(tile);
                                                return type < 27 && type / 9 == suit;
                                            });
            for (const Meld& meld : hand.melds) {
                containsSuit |= std::any_of(meld.tiles.begin(), meld.tiles.end(),
                                            [&](TileId tile) {
                                                int type = tileType(tile);
                                                return type < 27 && type / 9 == suit;
                                            });
            }
            if (!containsSuit) {
                result.abilityHan += state.miharuFirstDiscardChoice[c.winner] ? 2 : 1;
            }
        }
        if (effectiveCard(state, c.winner) == shishiharaSawayaCard &&
            !cardSuppressed(state, c.winner) && state.players[c.winner].riichi) {
            long long bets = static_cast<long long>(state.riichiPot) + state.cardBetPot;
            result.abilityHan += static_cast<int>(bets / 2000);
        }
        bool himeko = state.activeCards[c.winner] == tsurutaHimekoCard &&
                      !cardSuppressed(state, c.winner);
        if (himeko) {
            int naturalHan = result.yakuHan + result.doraHan + result.uraHan +
                             result.redHan + result.abilityHan;
            result.abilityHan += std::max(0, state.himekoMinimumHan[c.winner] - naturalHan);
        }
        result.abilityHan += state.nellyRiichiBonus[c.winner];
        value(result, rules_);
        if (state.mode == GameMode::Saki &&
            effectiveCard(state, c.winner) == ryuumonbuchiToukaCard &&
            !cardSuppressed(state, c.winner) && c.winner == c.dealer &&
            result.yakuman == 0 && result.eligible) {
            switch (result.limit) {
                case Limit::Mangan:
                    result.limit = Limit::Haneman;
                    result.basePoints = 3000;
                    break;
                case Limit::Haneman:
                    result.limit = Limit::Baiman;
                    result.basePoints = 4000;
                    break;
                case Limit::Baiman:
                    result.limit = Limit::Sanbaiman;
                    result.basePoints = 6000;
                    break;
                case Limit::Sanbaiman:
                    result.limit = Limit::CountedYakuman;
                    result.basePoints = 8000;
                    break;
                default:
                    break;
            }
        }
        return result;
    }
    std::vector<Payment> ScoringPolicy::payments(const WinContext& c, const ScoreResult& r) const {
        seats(c);
        if (!r.eligible || r.basePoints <= 0 || r.basePoints > 8000 * 16) {
            throw std::invalid_argument("Payments require an eligible score");
        }
        if (!c.tsumo) {
            if (c.haoCard && r.yaku.empty()) {
                return {{c.source, c.winner, 1000}};
            }
            return {{c.source, c.winner, rounded(r.basePoints *
                (c.winner == c.dealer || c.toukaDealerPayment ? 6 : 4))}};
        }
        if (c.haoCard) {
            int ron = r.yaku.empty() ? 1000 :
                rounded(r.basePoints * (c.winner == c.dealer ? 6 : 4));
            std::vector<Payment> result;
            for (int payer = 0; payer < 4; ++payer) {
                if (payer != c.winner) {
                    result.push_back({payer, c.winner, ron + 1000});
                }
            }
            return result;
        }
        std::vector<Payment> result;
        for (int p = 0; p < 4; ++p) {
            if (p != c.winner) {
                result.push_back(
                    {p, c.winner,
                     rounded(r.basePoints *
                         (c.winner == c.dealer || c.toukaDealerPayment || p == c.dealer ? 2 : 1))});
            }
        }
        return result;
    }
    std::vector<Payment> ScoringPolicy::settle(const GameState&, const WinContext& c,
                                               const ScoreResult& r) const {
        return payments(c, r);
    }
    std::vector<Payment> ScoringPolicy::nagashiManganPayments(int winner, int dealer) const {
        WinContext c;
        c.winner = winner;
        c.source = winner;
        c.dealer = dealer;
        c.tsumo = true;
        ScoreResult r;
        r.eligible = true;
        r.basePoints = 2000;
        r.limit = Limit::Mangan;
        return payments(c, r);
    }
} // namespace riichi
