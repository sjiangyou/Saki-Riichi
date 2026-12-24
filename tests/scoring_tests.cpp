#include "utils/Scoring.h"
#include "Hand.h"
#include "Game.h"
#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace riichi;

namespace {
    void check(bool condition, const std::string& label) {
        if (!condition) {
            throw std::runtime_error(label);
        }
    }

    template <typename F> void rejects(F action, const std::string& label) {
        bool rejected = false;
        try {
            action();
        } catch (const std::exception&) {
            rejected = true;
        }
        check(rejected, label);
    }

    std::vector<int> types(const std::string& notation) {
        std::vector<int> result;
        std::string digits;
        for (char c : notation) {
            if (c >= '1' && c <= '9') {
                digits += c;
                continue;
            }
            int offset = c == 'm' ? 0 : c == 'p' ? 9 : c == 's' ? 18 : c == 'z' ? 27 : -1;
            if (offset < 0 || digits.empty()) {
                throw std::runtime_error("Bad test notation: " + notation);
            }
            for (char digit : digits) {
                int type = offset + digit - '1';
                check(type < 34, "Bad honor notation");
                result.push_back(type);
            }
            digits.clear();
        }
        check(digits.empty(), "Unterminated notation");
        return result;
    }

    struct Fixed {
        std::string tiles;
        bool concealed = false;
    };

    Hand hand(const std::string& concealed, std::vector<Fixed> fixed = {}) {
        Hand result;
        std::array<int, 34> copies{};
        auto allocate = [&](const std::string& notation) {
            std::vector<TileId> ids;
            for (int type : types(notation)) {
                check(copies[type] < 4, "Fixture has a fifth tile");
                ids.push_back(static_cast<TileId>(4 * type + copies[type]++));
            }
            return ids;
        };
        result.concealed = allocate(concealed);
        for (const Fixed& item : fixed) {
            Meld meld;
            meld.tiles = allocate(item.tiles);
            meld.concealed = item.concealed;
            meld.kind = meld.tiles.size() == 4                               ? MeldKind::Quad
                        : tileType(meld.tiles[0]) == tileType(meld.tiles[1]) ? MeldKind::Triplet
                                                                             : MeldKind::Sequence;
            if (!meld.concealed) {
                meld.sourcePlayer = 2;
                meld.calledTile = meld.tiles.front();
            }
            result.melds.push_back(meld);
        }
        return result;
    }

    const Yaku* find(const ScoreResult& result, const std::string& name) {
        for (const Yaku& yaku : result.yaku) {
            if (yaku.name == name) {
                return &yaku;
            }
        }
        return nullptr;
    }

    void has(const ScoreResult& result, const std::string& name, int han) {
        const Yaku* yaku = find(result, name);
        check(yaku && yaku->han == han, "Expected " + name + " worth " + std::to_string(han));
    }
} // namespace

namespace {
    WinContext context(const Hand& value, const std::string& win, bool tsumo = false,
                       bool dealer = false) {
        WinContext result;
        result.winner = dealer ? 0 : 1;
        result.dealer = 0;
        result.source = tsumo ? result.winner : 2;
        result.tsumo = tsumo;
        result.seatWind = dealer ? 27 : 28;
        int type = types(win).at(0);
        auto tile = std::find_if(value.concealed.begin(), value.concealed.end(), [&](TileId id) {
            return tileType(id) == type;
        });
        check(tile != value.concealed.end(), "Winning tile absent from fixture");
        result.winningTile = *tile;
        return result;
    }

    ScoringPolicy ordinary() {
        ScoringRules rules;
        rules.redFives.clear();
        return ScoringPolicy(rules);
    }

    void payment(const std::vector<Payment>& values, int from, int to, int points) {
        auto it = std::find_if(values.begin(), values.end(), [&](const Payment& item) {
            return item.from == from && item.to == to && item.points == points;
        });
        check(it != values.end(), "Expected payment " + std::to_string(points));
    }

    void cardScores() {
        ScoringPolicy policy = ordinary();
        GameState state{0};
        state.mode = GameMode::Saki;
        state.activeCards[1] = sawamuraTomokiCard;

        Hand h = hand("123456m23455p678s");
        state.players[1].hand = h;
        WinContext c = context(h, "6m", true);
        ScoreResult r = policy.score(state, c);
        has(r, "menzen tsumo", 2);

        h = hand("123123m456p789s55z");
        state.players[1].hand = h;
        c = context(h, "6p");
        r = policy.score(state, c);
        has(r, "iipeikou", 2);

        h = hand("112233m445566p77s");
        state.players[1].hand = h;
        c = context(h, "1m");
        r = policy.score(state, c);
        check(r.yakuman == 1 && r.basePoints == 8000 && r.yaku.size() == 1,
              "Tomoki's ryanpeikou is a single yakuman");
        has(r, "ryanpeikou", 13);
        state.activeCards[0] = meganDavinCard;
        state.duel = DuelState{0, 1};
        has(policy.score(state, c), "ryanpeikou", 3);

        state.activeCards[1] = haramuraNodokaCard;
        state.duel.reset();
        h = hand("234456m23455p678s");
        state.players[1].hand = h;
        c = context(h, "6m");
        r = policy.score(state, c);
        has(r, "tanyao", 2);
        has(r, "pinfu", 2);
        h = hand("456m23455p678s", {{"234m"}});
        state.players[1].hand = h;
        c = context(h, "6m");
        has(policy.score(state, c), "tanyao", 1);
        state.duel = DuelState{0, 1};
        h = hand("234456m23455p678s");
        state.players[1].hand = h;
        c = context(h, "6m");
        has(policy.score(state, c), "tanyao", 1);
        has(policy.score(state, c), "pinfu", 1);

        state.duel.reset();
        state.activeCards[1] = takimiHaruCard;
        h = hand("34555m333456p567s");
        state.players[1].hand = h;
        c = context(h, "5m");
        r = policy.score(state, c);
        has(r, "super tanyao", 2);
        check(!find(r, "tanyao") && r.eligible && r.yaku.size() == 1,
              "Super Tanyao replaces Tanyao and qualifies the win");
        state.activeCards[1].reset();
        r = policy.score(state, c);
        has(r, "tanyao", 1);
        check(!find(r, "super tanyao"), "Super Tanyao requires Takimi");
    }

    void basicScores() {
        ScoringPolicy policy = ordinary();
        Hand h = hand("123456m23455p678s");
        WinContext c = context(h, "6m");
        ScoreResult r = policy.score(h, c);
        has(r, "pinfu", 1);
        check(r.eligible && r.han == 1 && r.fu == 30 && r.basePoints == 240,
              "Pinfu ron is 1 han 30 fu");
        payment(policy.payments(c, r), 2, 1, 1000);
        c = context(h, "6m", false, true);
        payment(policy.payments(c, policy.score(h, c)), 2, 0, 1500);
        c = context(h, "6m", true);
        r = policy.score(h, c);
        has(r, "menzen tsumo", 1);
        check(r.han == 2 && r.fu == 20 && r.basePoints == 320, "Pinfu tsumo fu exception");
        std::vector<Payment> transfers = policy.payments(c, r);
        check(transfers.size() == 3, "Tsumo has three payers");
        payment(transfers, 0, 1, 700);
        payment(transfers, 2, 1, 400);
        payment(transfers, 3, 1, 400);
        c = context(h, "6m", true, true);
        transfers = policy.payments(c, policy.score(h, c));
        for (int payer : {1, 2, 3}) {
            payment(transfers, payer, 0, 700);
        }

        h = hand("1122m3344p5566s77z");
        r = policy.score(h, context(h, "7z"));
        has(r, "chiitoitsu", 2);
        check(r.han == 2 && r.fu == 25 && r.basePoints == 400, "Seven pairs fixed fu");
        payment(policy.payments(context(h, "7z"), r), 2, 1, 1600);

        h = hand("112233m445566p77s");
        r = policy.score(h, context(h, "1m"));
        has(r, "ryanpeikou", 3);
        has(r, "pinfu", 1);
        check(!find(r, "chiitoitsu") && !find(r, "iipeikou") && r.basePoints == 1920,
              "Best decomposition uses ryanpeikou, with no double counting");

        h = hand("123m123p123s111z2m5z");
        c = context(h, "5z");
        c.jokerTile = c.winningTile;
        r = policy.score(h, c);
        check(r.eligible && r.jokerIdentity == 1 && r.redHan == 0,
              "Guaranteed tile takes the best completing identity and is not aka dora");

        h = hand("456m23455p678s", {{"234m"}});
        r = policy.score(h, context(h, "6m"));
        check(r.han == 1 && r.fu == 30, "Open tanyao and open hand minimum fu");
        has(r, "tanyao", 1);
        ScoringRules noOpen;
        noOpen.redFives.clear();
        noOpen.openTanyao = false;
        check(!ScoringPolicy(noOpen).score(h, context(h, "6m")).eligible,
              "Open tanyao configurable");

        h = hand("123m456p678s55z", {{"234m"}});
        c = context(h, "3m");
        c.doraIndicators = {static_cast<TileId>(31 * 4 + 2)}; // White indicates green, absent.
        r = policy.score(h, c);
        check(!r.eligible && r.basePoints == 0, "Structurally complete no-yaku hand");
        c.doraIndicators = {static_cast<TileId>(33 * 4)}; // Red indicates white pair.
        r = policy.score(h, c);
        check(!r.eligible && r.doraHan == 2, "Dora cannot supply a yaku");
        rejects(
            [&] {
                policy.payments(c, r);
            },
            "Cannot pay a no-yaku hand");
    }

    void ordinaryYaku() {
        ScoringPolicy policy = ordinary();
        struct Example {
            std::string concealed;
            std::vector<Fixed> fixed;
            std::string win;
            std::string yaku;
            int han;
            bool tsumo = false;
        };
        const std::vector<Example> examples = {
            {"123123m456p789s55z", {}, "6p", "iipeikou", 1},
            {"222m444p666s55z", {{"888m"}}, "6s", "toitoi", 2},
            {"222m444p666s55z", {{"888m"}}, "6s", "sanankou", 2, true},
            {"123m123p123789s55z", {}, "9s", "sanshoku doujun", 2},
            {"123p123789s55z", {{"123m"}}, "9s", "sanshoku doujun", 1},
            {"222m222p222678s55z", {}, "8s", "sanshoku doukou", 2},
            {"123456789m234p55z", {}, "4p", "ittsuu", 2},
            {"456789m234p55z", {{"123m"}}, "4p", "ittsuu", 1},
            {"123m789p111s55z", {{"789s"}}, "3m", "chanta", 1},
            {"123m789p111789s55z", {}, "3m", "chanta", 2},
            {"123m789p111789s99m", {}, "3m", "junchan", 3},
            {"123m789p111s99m", {{"789s"}}, "3m", "junchan", 2},
            {"111m999p111s55z", {{"999s"}}, "5z", "honroutou", 2},
            {"123m456p55566677z", {}, "7z", "shousangen", 2},
            {"123456789m11155z", {}, "6m", "honitsu", 3},
            {"456789m11155z", {{"123m"}}, "6m", "honitsu", 2},
            {"12345667899922m", {}, "6m", "chinitsu", 6},
            {"45667899922m", {{"123m"}}, "6m", "chinitsu", 5},
            {"123m55z", {{"1111p"}, {"2222s"}, {"3333p"}}, "3m", "sankantsu", 2}};
        for (const Example& example : examples) {
            Hand h = hand(example.concealed, example.fixed);
            ScoreResult r = policy.score(h, context(h, example.win, example.tsumo));
            has(r, example.yaku, example.han);
        }
        // The triplet completed by ron is open for fu and concealed-triplet yaku.
        Hand h = hand("222m444p666s55z", {{"888m"}});
        ScoreResult r = policy.score(h, context(h, "6s"));
        check(!find(r, "sanankou") && r.fu == 40, "Ron triplet is open for fu and sanankou");
        h = hand("123m456p789s11155z");
        r = policy.score(h, context(h, "6p"));
        check(r.yakuHan == 1 && r.fu == 40, "Round-wind yakuhai");
        h = hand("123m456p789s22255z");
        r = policy.score(h, context(h, "6p"));
        check(r.yakuHan == 1, "Seat-wind yakuhai");
        h = hand("123m456p789s55511z");
        WinContext c = context(h, "6p", false, true);
        r = policy.score(h, c);
        int pairFu = 0;
        for (const FuItem& item : r.fuBreakdown) {
            if (item.reason.find("pair") != std::string::npos) {
                pairFu += item.fu;
            }
        }
        check(pairFu == 4, "Double-wind pair is four fu");
    }

    void yakuman() {
        ScoringPolicy policy = ordinary();
        struct Example {
            std::string concealed;
            std::vector<Fixed> fixed;
            std::string win;
            std::string yaku;
            bool tsumo = false;
        };
        const std::vector<Example> examples = {
            {"19m19p19s12345677z", {}, "7z", "kokushi musou"},
            {"222444m666p888s55z", {}, "5z", "suuankou"},
            {"222444m666p888s55z", {}, "8s", "suuankou", true},
            {"123m22p555666777z", {}, "3m", "daisangen"},
            {"123m11122233344z", {}, "3m", "shousuushii"},
            {"55m111222333444z", {}, "5m", "daisuushii"},
            {"11122233355566z", {}, "6z", "tsuuiisou"},
            {"111999m111999p11s", {}, "1s", "chinroutou"},
            {"222333444666s66z", {}, "6z", "ryuuiisou"},
            {"11123456789995m", {}, "5m", "chuuren poutou"},
            {"55z", {{"1111m"}, {"2222p"}, {"3333s"}, {"4444m"}}, "5z", "suukantsu"}};
        for (const Example& example : examples) {
            Hand h = hand(example.concealed, example.fixed);
            WinContext c = context(h, example.win, example.tsumo);
            ScoreResult r = policy.score(h, c);
            const Yaku* expectedYaku = find(r, example.yaku);
            check(expectedYaku && expectedYaku->han == 13 * expectedYaku->yakuman,
                  "Expected yakuman yaku with Saki han value");
            check(r.eligible && r.yakuman >= 1 && r.basePoints == 8000 * r.yakuman,
                  "Yakuman pays explicit multiple, independent of han");
            int expectedYakumanHan = 0;
            for (const Yaku& item : r.yaku) {
                expectedYakumanHan += 13 * item.yakuman;
                check(item.han == 13 * item.yakuman, "Yakuman han reflects its multiplier");
            }
            check(r.yakuHan == expectedYakumanHan, "Yakuman yaku expose 13 or 26 han for Saki");
        }
        Hand h = hand("55m111222333444z");
        WinContext c = context(h, "5m");
        ScoreResult r = policy.score(h, c);
        check(r.yakuman == 4 && r.yakuHan == 52 && r.basePoints == 32000,
              "Daisuushii and suuankou double variants stack");
        payment(policy.payments(c, r), 2, 1, 128000);
        ScoringRules single;
        single.redFives.clear();
        single.stackYakuman = false;
        r = ScoringPolicy(single).score(h, c);
        check(r.basePoints == 8000, "Yakuman stacking configurable");

        h = hand("19m19p19s1234567z");
        h.concealed.push_back(109);
        c = context(h, "1z");
        c.winningTile = 109;
        check(h.concealed.size() == 14, "Thirteen-sided kokushi fixture has fourteen tiles");
        r = policy.score(h, c);
        check(r.yakuman == 2, "Thirteen-sided kokushi is double yakuman");
        h = hand("19m19p19s12345677z");
        c = context(h, "1m");
        r = policy.score(h, c);
        check(r.yakuman == 1, "Single kokushi wait remains single yakuman");

        h = hand("222444m666p888s55z");
        c = context(h, "5z");
        r = policy.score(h, c);
        check(r.yakuman == 2, "Suuankou tanki is double yakuman");
        h = hand("222444m666p888s55z");
        c = context(h, "8s", true);
        check(policy.score(h, c).yakuman == 1, "Suuankou shanpon tsumo is single yakuman");

        h = hand("11123456789995m");
        c = context(h, "5m");
        check(policy.score(h, c).yakuman == 2, "Junsei chuuren is double yakuman");

        h = hand("123456m23455p678s");
        c = context(h, "6m", true, true);
        c.heavenlyHand = true;
        r = policy.score(h, c);
        has(r, "tenhou", 13);
        c = context(h, "6m", true);
        c.earthlyHand = true;
        r = policy.score(h, c);
        has(r, "chiihou", 13);

        h = hand("19m19p19s12345677z");
        c = context(h, "1m", true);
        check(policy.score(h, c).yakuman == 1,
              "Non-thirteen-sided kokushi is single yakuman");
        c.heavenlyHand = true;
        r = policy.score(h, c);
        check(r.yakuman == 3 && find(r, "kokushi musou")->yakuman == 2,
              "Tenhou makes kokushi's wait variant pure and stacks");
        ScoringRules noDouble;
        noDouble.doubleYakumanVariants = false;
        check(ScoringPolicy(noDouble).score(h, c).yakuman == 2,
              "Tenhou respects disabled double-yakuman variants");

        h = hand("222444m666p888s55z");
        c = context(h, "8s", true);
        check(policy.score(h, c).yakuman == 1,
              "Shanpon tsumo suuankou is normally single yakuman");
        c.heavenlyHand = true;
        r = policy.score(h, c);
        check(r.yakuman == 3 && find(r, "suuankou")->yakuman == 2,
              "Tenhou makes suuankou's wait variant pure and stacks");

        h = hand("11123456789995m");
        c = context(h, "1m", true);
        check(policy.score(h, c).yakuman == 1,
              "Non-pure-wait chuuren is single yakuman");
        c.heavenlyHand = true;
        r = policy.score(h, c);
        check(r.yakuman == 3 && find(r, "chuuren poutou")->yakuman == 2,
              "Tenhou makes chuuren's wait variant pure and stacks");
    }

    void situationalAndBonus() {
        ScoringPolicy policy = ordinary();
        Hand h = hand("123456m23455p678s");
        WinContext c = context(h, "6m");
        c.riichi = true;
        c.ippatsu = true;
        ScoreResult r = policy.score(h, c);
        has(r, "riichi", 1);
        has(r, "ippatsu", 1);
        check(r.han == 3 && r.fu == 30 && r.basePoints == 960, "Riichi ippatsu pinfu");
        c.doubleRiichi = true;
        r = policy.score(h, c);
        has(r, "double riichi", 2);
        check(!find(r, "riichi"), "Double riichi replaces riichi");
        c = context(h, "6m");
        c.chankan = true;
        has(policy.score(h, c), "chankan", 1);
        c = context(h, "6m");
        c.lastTile = true;
        has(policy.score(h, c), "houtei", 1);
        c = context(h, "6m", true);
        c.lastTile = true;
        has(policy.score(h, c), "haitei", 1);
        h = hand("123m456p678s55z", {{"8888p", true}});
        c = context(h, "3m", true);
        c.replacementDraw = true;
        has(policy.score(h, c), "rinshan kaihou", 1);

        // Indicator 4p -> 5p (two copies), 9m -> 1m (one), North -> East.
        h = hand("123456m23455p678s");
        c = context(h, "6m");
        c.doraIndicators = {49, 32};
        r = policy.score(h, c);
        check(r.doraHan == 3 && r.han == 4 && r.basePoints == 1920,
              "Suit dora and nine-to-one wrap");
        c.riichi = true;
        c.uraIndicators = {50, 33};
        r = policy.score(h, c);
        check(r.doraHan == 3 && r.uraHan == 3 && r.han == 8 && r.basePoints == 4000,
              "Ura dora counted separately under riichi");
        c = context(h, "6m");
        ScoreResult red = ScoringPolicy().score(h, c);
        check(red.redHan == 2 && red.han == 3, "One red physical five per suit by default");
        c.uraIndicators = {49};
        rejects(
            [&] {
                policy.score(h, c);
            },
            "Ura indicators without riichi rejected");

        h = hand("123m456p789s11155z");
        c = context(h, "6p");
        c.doraIndicators = {120};
        check(policy.score(h, c).doraHan == 3, "North indicator wraps to East");
        c.doraIndicators = {132};
        check(policy.score(h, c).doraHan == 2, "Red dragon indicator wraps to white");
    }

    void limitsAndInvalid() {
        ScoringPolicy policy = ordinary();
        Hand h = hand("123456m23455p678s");
        WinContext c = context(h, "6m");
        // Riichi, double riichi and ippatsu provide controlled 30-fu values.
        c.riichi = true;
        c.ippatsu = true;
        c.doubleRiichi = true;
        ScoreResult r = policy.score(h, c);
        check(r.han == 4 && r.basePoints == 1920 && r.limit == Limit::None,
              "No kiriage: 4 han 30 fu stays below mangan");
        ScoringRules kiriage;
        kiriage.redFives.clear();
        kiriage.kiriageMangan = true;
        check(ScoringPolicy(kiriage).score(h, c).basePoints == 2000, "Kiriage configuration");
        // Each unused physical 4p indicator contributes two dora.
        c.doraIndicators = {49};
        r = policy.score(h, c);
        check(r.han == 6 && r.basePoints == 3000 && r.limit == Limit::Haneman, "Haneman");
        c.doraIndicators.push_back(50);
        r = policy.score(h, c);
        check(r.han == 8 && r.basePoints == 4000 && r.limit == Limit::Baiman, "Baiman");
        c.doraIndicators.push_back(51);
        c.doraIndicators.push_back(32);
        r = policy.score(h, c);
        check(r.han == 11 && r.basePoints == 6000 && r.limit == Limit::Sanbaiman, "Sanbaiman");
        c.uraIndicators = {13, 14, 120, 121};
        r = policy.score(h, c);
        check(r.han == 13 && r.basePoints == 8000 && r.limit == Limit::CountedYakuman &&
                  r.yakuman == 0,
              "Counted yakuman is distinct from yakuman yaku");
        ScoringRules capped;
        capped.redFives.clear();
        capped.countedYakuman = false;
        check(ScoringPolicy(capped).score(h, c).basePoints == 6000, "Counted yakuman option");

        c = context(h, "6m");
        Hand malformed = h;
        malformed.concealed[1] = malformed.concealed[0];
        rejects(
            [&] {
                policy.score(malformed, c);
            },
            "Duplicate physical tile rejected");
        malformed = h;
        malformed.concealed.pop_back();
        rejects(
            [&] {
                policy.score(malformed, c);
            },
            "Incomplete hand rejected");
        c.winningTile = 135;
        rejects(
            [&] {
                policy.score(h, c);
            },
            "Winning tile must be in concealed hand");
        c = context(h, "6m");
        c.ippatsu = true;
        rejects(
            [&] {
                policy.score(h, c);
            },
            "Ippatsu requires riichi");
        c = context(h, "6m");
        c.seatWind = 30;
        rejects(
            [&] {
                policy.score(h, c);
            },
            "Seat wind must match dealer rotation");
        c = context(h, "6m", true);
        c.chankan = true;
        rejects(
            [&] {
                policy.score(h, c);
            },
            "Chankan cannot be tsumo");
        h = hand("456m23455p678s", {{"234m"}});
        c = context(h, "6m");
        c.riichi = true;
        rejects(
            [&] {
                policy.score(h, c);
            },
            "Open hand cannot declare riichi");

        std::vector<Payment> transfers = policy.nagashiManganPayments(1, 0);
        check(transfers.size() == 3, "Nagashi mangan three payments");
        payment(transfers, 0, 1, 4000);
        payment(transfers, 2, 1, 2000);
        payment(transfers, 3, 1, 2000);
        transfers = policy.nagashiManganPayments(0, 0);
        for (int payer : {1, 2, 3}) {
            payment(transfers, payer, 0, 4000);
        }
        rejects(
            [&] {
                policy.nagashiManganPayments(4, 0);
            },
            "Nagashi invalid seat");
    }
} // namespace

int main() {
    try {
        std::cerr << "basic\n";
        basicScores();
        cardScores();
        std::cerr << "ordinary\n";
        ordinaryYaku();
        std::cerr << "yakuman\n";
        yakuman();
        std::cerr << "situational\n";
        situationalAndBonus();
        std::cerr << "limits\n";
        limitsAndInvalid();
        std::cout << "All scoring checks passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
