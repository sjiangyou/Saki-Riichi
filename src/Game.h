#pragma once
#include "Cards.h"
#include "Player.h"
#include "TileSwap.h"
#include "Wall.h"
#include "utils/Shanten.h"
#include "utils/Analysis.h"
#include "utils/Scoring.h"
#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <memory>
#include <string>
namespace riichi {
    enum class GameMode { Ordinary, Saki };
    enum class Phase { Draw, Discard, Reaction, Choice, Funakubo, Prevention, DrawReveal, Ended };
    enum class TimingPoint {
        BeforeDraw,
        BeforeReplacementDraw,
        BeforeDiscard,
        AfterReaction,
        AfterDiscard,
        OffTurnEvent
    };
    enum class EndReason {
        None,
        Win,
        ExhaustiveDraw,
        FourRiichi,
        FourKans,
        NineTerminals,
        FourWinds
    };
    struct WaitYakuPreview {
        int type;
        bool noYaku;
    };
    enum class Action {
        Draw,
        Discard,
        DiscardFaceDown,
        Call,
        Win,
        Pass,
        Chii,
        Pon,
        PastPon,
        Po,
        Chan,
        ClosedChii,
        DeclareLeftHand,
        Riichi,
        DeclareIishanten,
        Ankan,
        Kita,
        Anchan,
        Daiminkan,
        Shouminkan,
        Shouminchan,
        Shouminpon,
        NineTerminals,
        Choose,
        ShowTenpai,
        Prevent,
        YuukiExchange,
        TokiPeek,
        TokiArrange,
        TokiSwap,
        TokiDraw,
        YoshikoPairDraw
    };
    enum class ReactionKind { Discard, Ankan, Shouminkan, Anchan, Kita };
    enum class PaoKind { Daisangen, Daisuushii, Suukantsu };
    struct Command {
        Action action;
        int player;
        std::optional<TileId> tile;
        std::vector<TileId> consumed = {};
        std::string choice = {};
    };
    enum class OffTurnEventKind {
        Discard,
        PondTileFlipped,
        RiichiDeclared,
        RiichiAccepted,
        CallResolved,
        ExtraTurnStarted
    };
    struct OffTurnEvent {
        OffTurnEventKind kind;
        int actor;
        std::optional<int> sourcePlayer;
        std::optional<TileId> tile;
        std::optional<Action> action;
        bool faceDown = false;
    };
    struct Event {
        Event(Command action, std::optional<TileId> physicalTile,
              std::optional<TileLocation> source, bool rinshan, bool lastLive,
              std::optional<Command> proposedAction = std::nullopt)
            : command(std::move(action)), tile(physicalTile), drawSource(source),
              countsAsRinshan(rinshan), lastLiveDraw(lastLive),
              proposed(std::move(proposedAction)) {
        }
        Command command;
        std::optional<TileId> tile;
        // Location immediately before a draw; its index is historical.
        std::optional<TileLocation> drawSource;
        bool countsAsRinshan = false;
        bool lastLiveDraw = false;
        std::optional<Command> proposed;
    };
    struct ReactionWindow {
        ReactionWindow(int source, TileId offeredTile, bool riichiDeclaration = false,
                       bool firstUninterruptedDiscard = false)
            : discarder(source), tile(offeredTile), pendingRiichi(riichiDeclaration),
              doubleRiichi(firstUninterruptedDiscard) {
        }
        int discarder;
        TileId tile;
        std::array<std::optional<Command>, 4> responses;
        std::array<bool, 4> haoKanPaid{};
        bool pendingRiichi = false;
        bool doubleRiichi = false;
        ReactionKind kind = ReactionKind::Discard;
        std::optional<Command> kanCommand;
        bool lastLiveTile = false;
        std::optional<TileId> rinshanTsumogiriTile;
        bool callsPrevented = false;
        int riichiBet = 1000;
        int hanadaExtraUra = 0;
        bool ikedaInazuma = false;
    };
    struct WinOutcome {
        int winner;
        int source;
        bool tsumo;
        ScoreResult score;
        std::vector<Payment> payments;
        int riichiPotAward = 0;
        int cardBetPotAward = 0;
        std::vector<PaoKind> appliedPao;
        // Winners from one simultaneous resolution share a group. Later Saki
        // effects may settle additional groups without changing dealer rules.
        int winningGroup = 0;
        TileId winningTile = 0;
    };
    struct HitomiValue {
        int total = 0;
        std::vector<Payment> payments;
    };
    struct PaoLiability {
        int beneficiary;
        int liablePlayer;
        PaoKind kind;
    };
    struct RoundSettlement {
        EndReason reason;
        int dealer;
        int roundWind;
        int honbaCount;
        std::array<int, 4> finalScores{};
        int riichiPotRemaining = 0;
        int cardBetPotRemaining = 0;
        int riichiPotAward = 0;
        int cardBetPotAward = 0;
        std::vector<Payment> payments;
        std::optional<int> nellyPotRecipient;
        int nellyRiichiPotAward = 0;
        int nellyCardBetPotAward = 0;
    };
    struct DrawOutcome {
        EndReason reason;
        std::array<bool, 4> tenpai{};
        std::array<bool, 4> nagashi{};
        std::vector<Payment> payments;
        std::array<bool, 4> structuralTenpai{};
        std::array<bool, 4> chombo{};
        // Only waits for hands counted as shown tenpai are retained publicly.
        std::array<std::vector<int>, 4> shownWaits{};
    };
    struct ClaimRecord {
        TileId tile;
        int sourcePlayer;
    };
    struct ClosedChiiRecord {
        TileId tile;
        int sourcePlayer;
    };
    struct DrawRevealWindow {
        std::array<bool, 4> structuralTenpai{};
        std::array<bool, 4> show{};
        std::array<bool, 4> responded{};
    };
    struct VisibilityState {
        std::array<std::uint8_t, 137> tileRevealTo{};
        std::array<std::uint8_t, 137> tileHideFrom{};
        std::array<std::uint8_t, 4> handRevealTo{};
        std::array<std::uint8_t, 4> handHideFrom{};
    };
    struct ChoiceWindow {
        TimingPoint point;
        Phase resumePhase;
        int anchor;
        size_t nextSlot = 0;
        int player = -1;
        size_t policy = 0;
        std::vector<std::string> options;
    };
    struct FunakuboWindow {
        int owner;
        int first;
        int second;
        std::array<std::optional<std::array<TileId, 3>>, 4> selections{};
        ChoiceWindow resumeChoice;
    };
    struct DuelState {
        int initiator;
        int rival;
    };
    enum class PreventionKind { Call, FaceDownDiscard, TileSwap };
    struct PreventionWindow {
        PreventionKind kind;
        int responder;
        Command proposed;
        Phase resumePhase = Phase::Choice;
    };
    struct PendingTurnInterruption {
        int player;
        int discarder;
    };
    struct SetAsideTile {
        TileId tile;
        int owner;
        bool faceUp = false;
    };
    struct PendingDrawSource {
        TileLocation location;
        bool countsAsRinshan = false;
    };
    struct NanpoReturn {
        int player;
        std::optional<TileId> originalDrawn;
        std::array<TileId, 2> extraTiles;
        bool originalLastLive = false;
        bool originalReplacement = false;
        std::array<bool, 2> extraLastLive{};
    };
    struct GameState {
        explicit GameState(std::uint32_t seed) : wall(seed) {
        }
        explicit GameState(Wall initialWall) : wall(std::move(initialWall)) {
        }
        Wall wall;
        GameMode mode = GameMode::Ordinary;
        std::array<Player, 4> players;
        std::array<std::optional<CardId>, 4> activeCards{};
        // A borrowed card can supply effects while remaining owned by another seat.
        std::array<std::optional<CardId>, 4> borrowedCards{};
        std::array<std::optional<int>, 4> kasumiSuit{};
        std::array<bool, 4> mairuFaceDown{};
        std::array<int, 4> mihokoPeekUsedAtDiscardCount{-1, -1, -1, -1};
        std::array<int, 4> mihokoHandsSeenAtDiscardCount{-1, -1, -1, -1};
        std::array<std::optional<TileId>, 4> satohaPeekedTile{};
        std::array<bool, 4> kinueBetPlaced{};
        std::array<std::optional<int>, 4> saeTarget{};
        std::array<bool, 4> makoTenpaiDeclared{};
        std::array<std::array<bool, 34>, 4> riichiPassedTypes{};
        std::array<std::optional<TileId>, 4> hiroeIppatsuDraw{};
        std::array<std::uint8_t, 4> hiroeIppatsuEligible{};
        std::array<bool, 4> shiromiSafeDiscard{};
        std::array<bool, 4> shiromiFaceDownExtra{};
        std::array<bool, 4> toukaGuaranteedDraw{};
        std::array<std::optional<TileId>, 4> toukaGuaranteedTile{};
        std::array<std::array<bool, 34>, 4> hisaAdditionalWaits{};
        std::array<std::optional<int>, 4> haoSuit{};
        std::vector<Payment> haoKanPayments;
        std::array<int, 4> mairuExtraTurns{};
        std::array<std::optional<TileId>, 4> mairuPeekedTile{};
        std::array<int, 4> himekoMinimumHan{};
        std::array<bool, 4> kuroDoraLost{};
        std::array<bool, 4> komakiRevealed{};
        std::array<std::optional<int>, 4> miharuSuit{};
        std::array<bool, 4> miharuFirstDiscardChoice{};
        std::array<bool, 4> mayaLeftHandUsed{};
        std::array<bool, 4> mayaLeftHandActive{};
        std::array<std::uint8_t, 4> mayaChiiSources{};
        std::array<std::vector<ClosedChiiRecord>, 4> closedChiiTiles{};
        std::array<std::vector<TileId>, 4> matanoDrawQueue{};
        std::array<std::vector<TileId>, 4> awaiRevealed{};
        std::array<std::uint8_t, 4> awaiSwappedPositions{};
        std::array<std::uint8_t, 4> awaiSwappedIndicators{};
        std::array<bool, 4> awaiPendingDraw{};
        std::array<bool, 4> ryuukaPrepared{};
        std::array<std::vector<TileId>, 4> ryuukaReserve{};
        std::array<std::vector<std::string>, 4> ryuukaDeclaredYaku{};
        std::optional<NanpoReturn> nanpoReturn;
        std::optional<TileId> firstSecondRowTile;
        bool hirokoHaipaiPassed = false;
        bool hirokoCardsPassed = false;
        std::array<std::vector<TileId>, 4> mairuHiddenTiles{};
        std::array<bool, 4> nellyPreviousDealIn{};
        std::array<int, 4> nellyRiichiBonus{};
        std::array<int, 4> hanadaExtraUra{};
        std::array<bool, 4> hanadaZeroUsed{};
        std::array<bool, 4> ikedaInazumaUsed{};
        std::array<bool, 4> ikedaInazumaActive{};
        std::array<bool, 4> toyoneChasingRiichi{};
        std::array<bool, 4> sueharaWallRotated{};
        std::array<std::vector<TileId>, 4> kitaTiles{};
        std::vector<TileId> kanbaraRevealedDora;
        std::vector<TileId> kanbaraRevealedUra;
        std::array<bool, 4> yaeIishantenDeclared{};
        std::array<bool, 4> yaeMustRiichi{};
        std::array<bool, 4> yaeDrawRiichi{};
        std::array<std::optional<int>, 4> yaeMarkedPlayer{};
        std::array<std::array<bool, 2>, 4> funakuboUsed{};
        std::optional<FunakuboWindow> funakubo;
        std::vector<Payment> funakuboPayments;
        std::array<std::array<bool, 4>, 4> hitomiSwappedFrom{};
        std::array<int, 4> hitomiPriorN{};
        std::array<std::vector<Payment>, 4> hitomiPriorPayments{};
        std::array<bool, 4> yuukiExchanged{};
        std::array<bool, 4> tokiUsed{};
        std::array<std::optional<TileId>, 4> tokiLuckyTile{};
        std::array<int, 4> tokiLastSwapDiscardCount{-1, -1, -1, -1};
        std::array<bool, 4> hasWonHand{};
        std::array<int, 4> arataLastSwapDiscardCount{-1, -1, -1, -1};
        std::array<std::optional<int>, 4> sumireTarget{};
        std::optional<int> tokiPendingPlayer;
        std::optional<std::array<TileId, 6>> tokiPreview;
        std::optional<int> nellyPotRecipient;
        int nellyRiichiPotAward = 0;
        int nellyCardBetPotAward = 0;
        std::vector<Payment> nellyPayments;
        bool momokoFaceUpOverride = false;
        std::optional<DuelState> duel;
        std::array<bool, 4> duelDecided{};
        std::optional<PreventionWindow> prevention;
        std::optional<OffTurnEvent> offTurnEvent;
        std::vector<OffTurnEvent> pendingOffTurnEvents;
        std::optional<TimingPoint> afterOffTurnEvents;
        std::optional<EndReason> endAfterOffTurnEvents;
        std::optional<PendingTurnInterruption> pendingTurnInterruption;
        int currentPlayer = 0;
        int dealer = 0;
        int roundWind = 27;
        int startingScore = 25000;
        Phase phase = Phase::Draw;
        std::vector<Event> history;
        std::optional<ReactionWindow> reaction;
        std::optional<ChoiceWindow> choice;
        std::optional<DrawRevealWindow> drawReveal;
        std::vector<ClaimRecord> claims;
        std::array<bool, 4> meldLegal{true, true, true, true};
        std::array<bool, 4> chomboCharged{};
        bool flowerCreated = false;
        std::array<bool, 4> lottaFirstDrawPassed{};
        std::array<bool, 4> retired{};
        VisibilityState visibility;
        std::vector<SetAsideTile> setAside;
        std::optional<PendingDrawSource> pendingDrawSource;
        std::optional<TileId> takamiPondDraw;
        bool pendingReplacement = false;
        bool lastLiveDraw = false;
        bool turnIsExtra = false;
        std::optional<Action> callThisTurn;
        bool junIppatsuChoicePending = false;
        bool junFaceDownChoice = false;
        std::array<bool, 4> extraTurnCooldown{};
        std::array<int, 4> extraTurnsTaken{};
        std::array<std::optional<TileId>, 4> sawayaExtraTurnTile{};
        std::optional<int> pendingExtraTurnPlayer;
        std::optional<TileLocation> pendingExtraTurnSource;
        std::optional<int> turnAdvanceDiscarder;
        std::vector<int> forbiddenDiscards;
        std::vector<WinOutcome> wins;
        int riichiPot = 0;
        int honbaCount = 0;
        int cardBetPot = 0;
        std::vector<PaoLiability> paoLiabilities;
        EndReason endReason = EndReason::None;
        std::optional<RoundSettlement> roundSettlement;
        std::optional<DrawOutcome> drawOutcome;
        bool openingInterrupted = false;
        std::array<int, 4> kansByPlayer{};
        int activeIndicators = 1;
        int pendingIndicators = 0;
        bool fourKansPending = false;
        bool replacementDraw = false;
    };
    inline std::optional<CardId> effectiveCard(const GameState& state, int player) {
        if (player < 0 || player >= 4) {
            throw std::out_of_range("Invalid card player");
        }
        return state.borrowedCards[player]
                   ? state.borrowedCards[player] : state.activeCards[player];
    }
    // Replace this policy to interpret tiles and recognize alternate hand shapes.
    class HandRules {
    public:
        virtual ~HandRules() = default;
        // Checked for the current owner after meld creation or exchange.
        virtual bool canOwnMeld(const GameState&, int owner, const Meld& meld) const;
        virtual Counts interpret(const Hand& hand) const {
            return hand.counts();
        }
        virtual int distance(const Hand& hand) const {
            Counts counts = interpret(hand);
            validateOrdinaryHand(counts, hand.melds);
            int fixedPairs = 0;
            std::array<bool, 34> fixedPairTypes{};
            for (const Meld& meld : hand.melds) {
                if (meld.kind == MeldKind::Pair) {
                    ++fixedPairs;
                    fixedPairTypes[tileType(meld.tiles[0])] = true;
                }
            }
            int fixedGroups = static_cast<int>(hand.melds.size()) - fixedPairs;
            int best = fixedPairs == 0 ? shanten(counts, fixedGroups)
                       : fixedPairs == 1 ? shantenWithFixedPair(counts, fixedGroups)
                                         : 8;
            if (fixedPairs == static_cast<int>(hand.melds.size())) {
                int pairs = fixedPairs;
                int unique = fixedPairs;
                for (int type = 0; type < 34; ++type) {
                    if (!fixedPairTypes[type]) {
                        pairs += counts[type] >= 2;
                        unique += counts[type] > 0;
                    }
                }
                best = std::min(best, 6 - pairs + std::max(0, 7 - unique));
            }
            return best;
        }
        // Winning type is a physical ordinary tile type. Rules that remap tile identity
        // must also map this argument in their completion override.
        virtual std::vector<Decomposition> completions(const Hand& hand, int winningType) const {
            int wildcardType = -1;
            for (TileId tile : hand.concealed) {
                if (tile >= assignedFlowerStart && tile < scoringTileIdCount) {
                    wildcardType = tileType(tile);
                }
            }
            return winningDecompositions(interpret(hand), hand.melds, winningType,
                                         SequenceRule::Ordinary, true, false, false,
                                         wildcardType);
        }
        // Interpret one physical winning tile as an assigned type while retaining
        // every other tile's identity. Alternate mappings can override this.
        virtual std::vector<Decomposition> completionsWithJoker(
            const Hand& hand, TileId joker, int assignedType) const {
            Counts counts = interpret(hand);
            int originalType = tileType(joker);
            if (originalType == assignedType || counts[originalType] <= 0 ||
                assignedType < 0 || assignedType >= 34) {
                return completions(hand, assignedType);
            }
            --counts[originalType];
            ++counts[assignedType];
            return winningDecompositions(counts, hand.melds, assignedType);
        }
        virtual std::vector<int> waits(const Hand& hand) const {
            int fixedPairs = static_cast<int>(std::count_if(
                hand.melds.begin(), hand.melds.end(),
                [](const Meld& meld) { return meld.kind == MeldKind::Pair; }));
            if (hand.melds.size() > 4 ||
                hand.concealed.size() != 13 - 3 * hand.melds.size() + fixedPairs) {
                throw std::invalid_argument("Wait analysis requires a pre-draw concealed hand");
            }
            std::array<bool, scoringTileIdCount> used{};
            auto mark = [&](TileId tile) {
                tileType(tile);
                if (used[tile]) {
                    throw std::invalid_argument("Duplicate physical tile in hand");
                }
                used[tile] = true;
            };
            for (TileId tile : hand.concealed) {
                mark(tile);
            }
            for (const Meld& meld : hand.melds) {
                for (TileId tile : meld.tiles) {
                    mark(tile);
                }
            }
            std::vector<int> result;
            for (int type = 0; type < 34; ++type) {
                for (int copy = 0; copy < 4; ++copy) {
                    TileId tile = static_cast<TileId>(type * 4 + copy);
                    if (!used[tile]) {
                        Hand candidate = hand;
                        candidate.concealed.push_back(tile);
                        candidate.drawn = tile;
                        if (!completions(candidate, type).empty()) {
                            result.push_back(type);
                        }
                        break;
                    }
                }
            }
            return result;
        }
    };
    // Read-only pre-commit validation. Modifying ability effects are future work.
    class ActionPolicy {
    public:
        virtual ~ActionPolicy() = default;
        virtual void validate(const GameState&, const Command&) const {
        }
        virtual bool permitsFaceDownDiscard(const GameState&, int) const {
            return false;
        }
        virtual std::optional<CardId> sourceCard() const {
            return std::nullopt;
        }
        virtual bool guaranteesWinningTile(const GameState&, int,
                                           const WinContext&) const {
            return false;
        }
        virtual bool prohibitsWin(const GameState&, int,
                                  const WinContext&) const {
            return false;
        }
        virtual bool overridesWinProhibition(const GameState&, int,
                                             const WinContext&) const {
            return false;
        }
    };
    // Eligibility and priority may vary by game mode; physical ownership remains enforced.
    class ReactionPolicy {
    public:
        virtual ~ReactionPolicy() = default;
        virtual bool permitsSpecialCall(const GameState&, const Command&) const;
        virtual bool eligible(const GameState&, const Command&) const;
        virtual int priority(const GameState&, const Command&) const;
    };
    // One policy offers one choice per eligible player at each checkpoint. Pass is
    // always allowed. AfterDiscard visits the three other seats before reactions.
    class TimingPolicy {
    public:
        virtual ~TimingPolicy() = default;
        virtual std::vector<std::string> options(const GameState&, TimingPoint, int player) const = 0;
        virtual void resolve(GameState&, TimingPoint, int player,
                             const std::string& option) const = 0;
        virtual bool proposesTileSwap(const GameState&, TimingPoint, int,
                                      const std::string&) const {
            return false;
        }
        virtual std::optional<CardId> sourceCard() const {
            return std::nullopt;
        }
        virtual std::vector<std::string> eventOptions(const GameState&,
                                                       const OffTurnEvent&,
                                                       int) const {
            return {};
        }
        virtual void resolveEvent(GameState&, const OffTurnEvent&, int,
                                  const std::string&) const {
            throw std::logic_error("Timing policy does not resolve off-turn events");
        }
    };
    // A timing effect may request one extra turn for the active player. A source
    // is required when the live wall is empty at turn advancement.
    void requestExtraTurn(GameState& state, int player,
                          std::optional<TileLocation> source = std::nullopt);
    void requestTurnInterruption(GameState& state, int player);
    bool cardSuppressed(const GameState& state, int player);
    class Game {
        GameState state_;
        std::shared_ptr<const ReactionPolicy> reactions_;
        std::shared_ptr<const HandRules> handRules_;
        std::shared_ptr<const ScoringPolicy> scoring_;
        std::vector<std::shared_ptr<const ActionPolicy>> policies_;
        std::vector<std::shared_ptr<const TimingPolicy>> timing_;

        void startCheckpoint(GameState& state, TimingPoint point) const;
        void advanceChoice(GameState& state) const;
        void finishFunakubo(GameState& state, bool exchange) const;
        void dispatchOffTurnEvents(GameState& state, std::vector<OffTurnEvent> events,
                                   std::optional<TimingPoint> resumePoint = std::nullopt) const;
        void advanceOffTurnEvents(GameState& state) const;
        void finishTurnAdvance(GameState& state) const;
        void refreshMeldLegality(GameState& state) const;
        void validateModeConfiguration() const;
        void applyInternal(Command command, bool preventionResolved);

        bool structurallyComplete(const GameState& state, int player, TileId tile,
                                  bool tsumo) const;
        std::vector<Decomposition> completionsFor(const GameState& state, int player,
                                                   const Hand& hand, int winningType) const;
        std::vector<Decomposition> completionsWithJokerFor(
            const GameState& state, int player, const Hand& hand, TileId joker,
            int assignedType) const;
        std::vector<int> waitsFor(const GameState& state, int player,
                                  const Hand& hand) const;
        int hisaWaitQuality(const GameState& state, int player,
                            const Hand& hand, const std::vector<int>& waits) const;
        bool toukaGuaranteedRiichi(const GameState& state, int player) const;
        bool hisaHellPair(const GameState& state, int player,
                          const ScoreResult& score, TileId winningTile) const;
        bool isFuriten(const GameState& state, int player) const;
        bool shiromiSafeAgainst(const GameState& state, int shiromi,
                                int opponent, int type) const;
        WinContext winContext(const GameState& state, int winner, int source, TileId tile,
                              bool tsumo) const;
        ScoreResult scoreWin(const GameState& state, WinContext context) const;
        void settleWin(GameState& state, int winner, int source, TileId tile, bool tsumo,
                       std::optional<TileId> historicalRonTile = std::nullopt,
                       bool guaranteedOnly = false,
                       bool firstRonInGroup = true) const;
        void awardNelly(GameState& state, int player) const;
        void recordPaoOnCall(GameState& state, const Command& command, int source) const;
        void finalizeRound(GameState& state) const;
        void completeKan(GameState& state, const Command& command, int source) const;
        void settleDraw(GameState& state, EndReason reason) const;
        void beginExhaustiveDraw(GameState& state) const;

    public:
        explicit Game(
            std::uint32_t seed = 0, std::vector<std::shared_ptr<const ActionPolicy>> policies = {},
            std::shared_ptr<const ReactionPolicy> reactions = std::make_shared<ReactionPolicy>(),
            std::shared_ptr<const HandRules> handRules = std::make_shared<HandRules>(),
            std::shared_ptr<const ScoringPolicy> scoring = nullptr,
            std::vector<std::shared_ptr<const TimingPolicy>> timing = {},
            GameMode mode = GameMode::Ordinary, int dealer = 0);
        explicit Game(std::uint32_t seed, GameMode mode);
        Game(std::uint32_t seed, GameMode mode, int dealer);
        explicit Game(
            GameState state, std::vector<std::shared_ptr<const ActionPolicy>> policies = {},
            std::shared_ptr<const ReactionPolicy> reactions = std::make_shared<ReactionPolicy>(),
            std::shared_ptr<const HandRules> handRules = std::make_shared<HandRules>(),
            std::shared_ptr<const ScoringPolicy> scoring = nullptr,
            std::vector<std::shared_ptr<const TimingPolicy>> timing = {});
        const GameState& state() const {
            return state_;
        }
        GameMode mode() const {
            return state_.mode;
        }
        Game withState(GameState state) const;
        void apply(Command command);
        std::optional<HitomiValue> hitomiTenpaiValue(int player) const;
        std::vector<Command> legalReactions(int player) const;
        std::vector<TileId> legalTenpaiDeclarationDiscards(int player) const;
        std::vector<Command> legalKans(int player) const;
        std::vector<TileId> legalKita(int player) const;
        std::vector<Command> legalShouminpons(int player) const;
        std::vector<TileId> legalFaceDownDiscards(int player) const;
        bool canTsumo(int player) const;
        bool canNineTerminals(int player) const;
        std::vector<TileId> legalRiichiDiscards(int player,
                                               const std::string& choice = {}) const;
        bool isFuriten(int player) const;
        // Evaluate each structural wait as an ordinary ron, without situational yaku.
        std::vector<WaitYakuPreview> waitYakuPreview(int player,
                                                     bool assumeRiichi = false) const;
        static void validateIntegrity(const GameState& state);
    };
} // namespace riichi
