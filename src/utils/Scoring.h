#pragma once
#include "../Hand.h"
#include "Analysis.h"
#include "Yaku.h"
#include <memory>
#include <string>
#include <vector>
namespace riichi {
    struct GameState;
    class HandRules;
    struct ScoringRules {
        bool openTanyao = true;
        bool stackYakuman = true;
        bool doubleYakumanVariants = true;
        bool countedYakuman = true;
        bool kiriageMangan = false;
        int doubleWindPairFu = 4;
        std::vector<TileId> redFives = {16, 52, 88};
    };
    // The hand supplied to score includes the winning tile, even for ron.
    // Event flags are caller assertions; the round controller must establish them.
    struct WinContext {
        int winner = 0;
        int source = 1; // Ron discarder; use winner for tsumo.
        bool tsumo = false;
        bool replacementDraw = false;
        std::optional<TileId> winningTile;
        int dealer = 0;
        int roundWind = 27;
        int seatWind = 27;
        bool riichi = false;
        bool doubleRiichi = false;
        bool ippatsu = false;
        bool chankan = false;
        bool lastTile = false; // Haitei on tsumo, houtei on ron.
        bool heavenlyHand = false;
        bool earthlyHand = false;
        bool kurumiOpenChiitoitsu = false;
        bool tomokiYaku = false;
        bool nodokaYaku = false;
        bool takimiYaku = false;
        bool makoOpenYaku = false;
        bool hiroeFuritenRon = false;
        bool shiromiReverseDora = false;
        bool hisaSingleWait = false;
        bool toukaDealerPayment = false;
        bool haoCard = false;
        int kuroDoraMultiplier = 1;
        int kitaDora = 0;
        bool shizunoExtraUra = false;
        int hanadaExtraUra = 0;
        bool ikedaLastPlace = false;
        bool ikedaInazuma = false;
        bool komakiRevealed = false;
        bool kaoriHonorSequences = false;
        SequenceRule sequenceRule = SequenceRule::Ordinary;
        bool specialConcealedSequences = true;
        bool kaoriNoYaku = false;
        bool matanoSankoutsu = false;
        bool hatsumiWindYaku = false;
        int hatsumiOtherWindMelds = 0;
        bool yoshikoUumensai = false;
        int arataWaitHan = 0;
        bool yuanInterpretationAllowed = false;
        bool sakiWindsAsWest = false;
        bool toyoneChasingRiichi = false;
        bool toyoneShiiaruRaotai = false;
        bool toyoneRiichiDiscard = false;
        int toyonePotHan = 0;
        bool mokoShiisuupuutaa = false;
        bool yaeDrawRiichi = false;
        bool ryuukaActive = false;
        std::vector<std::string> ryuukaDeclaredYaku;
        std::optional<TileId> yuanChunAsFive;
        std::optional<TileId> historicalRonTile;
        // If set, this physical winning tile is wild for Saki's guaranteed-win rules.
        std::optional<TileId> jokerTile;
        std::vector<TileId> doraIndicators;
        std::vector<TileId> uraIndicators;
    };
    struct FuItem {
        std::string reason;
        int fu;
    };
    enum class Limit { None, Mangan, Haneman, Baiman, Sanbaiman, CountedYakuman, Yakuman };
    struct ScoreResult {
        std::vector<Yaku> yaku;
        int fu = 0;
        int basePoints = 0;
        int yakuHan = 0; // A double-yakuman yaku contributes 26 for Saki effects.
        int doraHan = 0;
        int uraHan = 0;
        int redHan = 0;
        int abilityHan = 0;
        int han = 0;
        int yakuman = 0;
        bool eligible = false;
        Limit limit = Limit::None;
        std::vector<FuItem> fuBreakdown;
        Decomposition decomposition;
        std::optional<int> jokerIdentity;
        std::optional<int> flowerIdentity;
        bool yuanChunAsFive = false;
        int yuanBonusItems = 0;
    };
    struct Payment {
        int from;
        int to;
        int points;
    };
    class ScoringPolicy {
        ScoringRules rules_;
        std::shared_ptr<const HandRules> handRules_;
        ScoreResult scoreAssigned(const Hand&, const WinContext&,
                                  std::optional<int> jokerIdentity) const;

    public:
        // Interpreted concealed counts drive structural yaku and indicator dora.
        // Po and Chan use their shared structural and yaku rules. Other alternate
        // tile mappings must override HandRules::completions consistently; exotic
        // group/yaku semantics require a scoring policy override as well.
        explicit ScoringPolicy(ScoringRules rules = {},
                               std::shared_ptr<const HandRules> handRules = nullptr);
        virtual ~ScoringPolicy() = default;
        virtual ScoreResult score(const Hand&, const WinContext&) const;
        // Copies the winner's hand and adds an absent ron tile; does not mutate state
        // or establish permission to win from the current game phase.
        virtual ScoreResult score(const GameState&, const WinContext&) const;
        virtual std::vector<Payment> payments(const WinContext&, const ScoreResult&) const;
        virtual std::vector<Payment> settle(const GameState&, const WinContext&,
                                            const ScoreResult&) const;
        // One qualified recipient; eligibility and simultaneous qualifiers belong to round rules.
        virtual std::vector<Payment> nagashiManganPayments(int winner, int dealer) const;
    };
} // namespace riichi
