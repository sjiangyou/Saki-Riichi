
# Saki engine foundation

See [ROADMAP.md](ROADMAP.md) for the agreed development direction, milestones,
current status, and open decisions. The first browser slice runs ordinary
matches on localhost; Saki abilities remain local to the CLI.

Build and check with CMake 3.20+ and a C++20 compiler:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
./build/Saki 123
```

The first argument is a reproducible match seed (default 0). The CLI is a local,
all-seats hanchan demonstration. Enter the physical tile
ID printed beside a tile to discard it, `w` when tsumo is offered, or `q` to quit.
After each discard, the other three seats choose a numbered reaction.
At an exhaustive draw, non-riichi players in tenpai choose whether to show
their hands and count as tenpai; riichi hands are shown automatically.
Invalid input can be retried. It is not a
complete Riichi game or a network-safe player view.

Match settings can be supplied after the seed:

```sh
./build/Saki 123 --starting-score=25000 --bankruptcy=on --extension=on \
    --target=5000 --agariyame=on --uma=0,0,0,0 --oka=0
```

Switches accept `on` or `off`. Uma amounts are point adjustments in placement
order; oka is an additional first-place adjustment. Both default to zero.
The default match uses ordinary Riichi rules with no Saki cards. Add
`--saki=on` to use the card lifecycle. Each player sees their haipai and six
cards, chooses one, and then all played cards are shown. After a hand, winners'
cards are mulliganed automatically; other players choose whether to mulligan.
When Hitomi's special mulligan is available, enter `mh <seat>` at a CLI prompt
to replace an unplayed Hitomi card. Her end-of-hand tenpai reveal is prompted
before ordinary card mulligans. Suehara may enter `b` on her discard turn to
expose a North as Kita and draw a rinshan replacement after opponents respond.
Awai's reveal choices show their tiles to all seats; her indicator swaps can
target unrevealed indicator slots. Ryuuka declares named yaku at the first
discard using semicolon-separated scoring names, then chooses from her public
reserve before each draw. Nanami's retired card is not dealt.
The CLI handles all four seats locally, so it cannot keep one player's cards
private from someone watching the shared terminal.

## Local browser match

On Linux, build the C++ server and the React client, then start the server from
the repository root:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --target SakiServer
cd web && npm ci && npm run build && cd ..
./build/SakiServer
```

Open `http://localhost:8080/` in four separate browser tabs. Each player enters
a shown name and the same short table code. The first player creates the table;
the other three join it. Once four have joined, the first player starts the
ordinary match. The server shuffles seat placement at that point, so joining
order does not assign East, South, West, or North. Different table codes create
independent matches. If the port is occupied, start the server with
`--port=8081` and open that port instead. The server selects its own match seed.
It binds only to the local machine; other computers cannot connect in this slice.

The table shows each player's score, pond, melds, dora indicators,
and the current decision. The center shows the round, kyoku, honba, live-wall
count, and Riichi pot. Each pond displays six discards per row. Pond tiles
discarded from the hand (tedashi) stay at full brightness; discards of the
drawn tile (tsumogiri) appear slightly darker. Tooltips and screen reader
labels name the discard type, including on sideways Riichi tiles. Compact
decision buttons wrap inside the center of the felt, alongside the live-wall
count, dora indicators, and Riichi pot. Indicator tiles are labeled as such;
their tooltips name the tile each indicator makes dora. During play, the
previous-hand panel is omitted; hand results and final standings use a separate
screen. Click a tile in your hand to discard it;
other actions appear in the center. The supplied images in `web/resources/tiles` are
used for tile faces, red fives, and hidden tiles. Melds arrange those images as
shown by the templates in `web/resources/calls`, with a sideways called tile and
a stacked tile for shouminkan; the supplied riichi stick appears at a declared
player's seat. Melds sit beside the pond, so showing one does not resize the
felt. Call-option labels list consumed tiles in numerical order.
Equivalent calls that consume different physical copies of the same tile faces
appear once. Red-five and normal-five choices remain separate and are labeled.
Equivalent ordinary ankan offers appear once. Your own active Furiten is shown
at your seat; another player's Furiten status is not sent to your browser.
Your concealed tiles sort by suit, rank, and honors, with the drawn tile kept
apart on the right.
During your discard turn, choose **Declare Riichi** before discarding, then click
one of the highlighted eligible tiles. When no Riichi discard is available, the
disabled control explains the known reason or reports that the server offered
none. A normal tile click discards without declaring Riichi.
Hover over or keyboard-focus a legal discard to preview its structural waits
when that discard leaves you in tenpai. Each wait shows tile art and the number
of copies unseen from your view, counting your hand, visible discards and melds,
and dora indicators. Opponents' concealed tiles are unknown, so this is not the
actual live-wall count. A wait may show **No Yaku** if that particular tile has
no guaranteed yaku on an ordinary Ron; **Furiten** appears on every wait if the
resulting hand is furiten. While selecting Riichi, the preview counts Riichi as
a yaku. Zero-unseen waits remain displayed. The preview is private to your seat.
While players react to a Riichi declaration tile, every browser shows a
prominent announcement naming the declarer. That tile is sideways and marked
at the declarer's pond before anyone decides whether to call or Ron. It stays
sideways while it remains in the pond after the declaration is accepted. The
Riichi stick and 1,000-point deposit appear once the reaction resolves and
the declaration is accepted.
The client polls for updates. The server derives
the acting seat from a private player token, sends that seat's projected view and action list,
and rejects stale or repeated commands. Pass-only reaction responses are applied
by the server without showing an action. The server also draws automatically when Draw Tile is the only available
action, including at the start of a hand. The browser remembers the player's
private token for reconnects. Leaving or reloading does not release the seat;
the same browser can rejoin using its saved name and table code. Another browser
cannot claim that name without the token. Tables and tokens last until the
server process stops, and a started or completed table code cannot be reused
until restart. Choices with multiple legal actions require the player unless
one of that player's automatic action settings applies. This slice has no
reaction deadline or general automatic play on disconnect.
The match is lost when the server process stops. LAN access and Saki mode are
later slices.

The **Auto-win** and **Auto-decline calls** buttons are available above the
table and on the hand-result screen. Both start off. Auto-win immediately
declares a legal Tsumo or Ron. Auto-decline calls automatically passes on Chii,
Pon, and open Kan reaction opportunities; a legal Ron remains a manual choice
when Auto-win is off. Self-declared Kans remain manual. If both settings are
on, a legal win takes priority. Settings belong to the player at that table
and both reset to off when that player loads, reloads, or rejoins the table,
or when all four players confirm a result and the next hand starts. Regular
state polling does not reset them. Turning on a setting applies it to an already open
decision window.

After every win, exhaustive draw, or abortive draw, all four browsers show a
hand result before play continues. A win shows each winner's revealed tiles,
winning tile, ron or tsumo source, yaku, han, fu, dora, payments, and updated
scores. Scored yaku show English and Japanese names from
`web/resources/yaku-display.txt`; a name without a verified Japanese form stays
in English. Normal dora, ura dora, and aka dora each have their own labeled
han row, including when their count is zero. A draw shows its reason, tenpai
status when applicable, transfers, and scores. Each player clicks
**Confirm result**; the next hand starts only after
all four confirm. The screen shows who is still waiting. Reloading or leaving
and rejoining keeps that player's confirmation. There is no timeout. The final
hand shows the result and final standings without a confirmation step.
Before an exhaustive draw result, non-Riichi players in tenpai choose whether
to show their hand or count as noten; Riichi hands are shown automatically.
The result displays each shown tenpai hand, its melds, and its wait tiles below
the hand. A declined hand and its waits remain hidden.
On a win, the result screen also shows the active dora indicator tiles and any
revealed ura dora indicator tiles in separate labeled rows. Hovering an
indicator names the tile it makes dora; an ura row with no revealed indicators
is labeled accordingly. Ura indicators remain hidden before a qualifying win.

Run `cd web && npm test && npm run build` to check the asset mapping, hand
ordering, call layouts, and client bundle. The C++ test suite includes a
four-seat localhost match, table isolation, and call presentation metadata.

`--saki=off` is the ordinary rule boundary. The match and each hand carry an
explicit mode. Ordinary games reject Saki cards, choice and action policies,
special calls and melds, extra turns, tile and meld swaps, alternative draw
sources, and ability visibility changes. Supplied initial hands must match the
match mode. Low-level `Wall` operations remain available to construct test
fixtures; they do not grant a Saki action in an ordinary game.

## Engine boundaries

`Game` owns authoritative `GameState` and exposes it read-only. Commands are
validated, applied to a copy, checked for physical tile conservation, and then
committed with an event. Failed commands leave authoritative state unchanged.
Four players receive 13 tiles; the dealer draws first. An ordinary win settles
hand payments and ends the hand. In Saki mode, a sole Lotta win settles and
continues play with Lotta retired; double and triple ron end the hand. A last
live-wall discard that passes all ron claims settles an exhaustive draw.

Wall tiles have unique IDs 0–135; ID / 4 is the ordinary tile type. Lotta's
flower has ID 136 and never enters the wall. Scoring uses temporary IDs
137–170 to test its possible identities; those IDs never enter game state.
Hand counts are
derived from concealed tiles, including the drawn tile. `drawn` is a reference
to a tile already in that collection, not another location. Melds preserve
multiplicity, type, concealment, called tile, and source player. Discard events
remain in history independently of the current pond. Each player holds a derived
list of physical tiles in their pond or previously called from their discards;
permanent furiten uses that list.

`Wall` stores the live wall from its ordinary-draw start to its far end. The
ordered dead wall starts with the remaining rinshan tiles, followed by five
indicator/ura pairs, then tiles moved to its far end. A replacement draw takes
from the dead-wall start and moves the live-wall end tile to the dead-wall end.
It reduces the live wall by one and cannot proceed after four replacements.
The controller uses replacement draws only after a committed kan. One dora
indicator is active at the start. A concealed kan activates its next indicator
on commitment; an open or added kan activates its next indicator after the
following discard passes ron. A ron on that discard does not receive the new
dora. The standalone scorer accepts explicitly supplied active indicators.

## Player views

The authoritative `GameState` includes every hand, the wall, and pending
responses. Give each player a `viewFor` projection instead. A player sees their
own hand by default; opponents see its tile count. Public pond tiles, meld tile
types (including every type in an ankan or anchan), and active dora indicators
are visible to all. A face-down pond tile keeps its face-down marker; its
original discarder sees its identity while others do not. Wall order, hidden
indicators, and other players' pending choices stay private unless a visibility
effect explicitly reveals a tile. An ability may reveal one tile in an otherwise
concealed hand or hide a tile from its owner.

Ordinary winning hands become visible when the hand ends. A nonwinner's hand
can be shown through an explicit visibility effect or a tenpai declaration at
exhaustive draw. `Match::lastCompletedHand()` retains the concluded state so a
view of that hand remains available after the next hand starts. The view API is
read-only; the localhost server adds a seat-code command protocol for ordinary
mode.

## Extension contracts

- `viewFor(state, seat)` returns a read-only view with tile types and visible
  traits but no physical tile IDs. Concealed-hand positions, face-down ponds,
  wall peeks, set-aside tiles, and ability reveals are resolved separately for
  each viewer.
  Pass the active `ScoringRules` when red-five IDs differ from the default.
  The server must derive `seat` from an authenticated session; this local
  projection does not authenticate a caller.
- `revealTileTo`, `hideTileFrom`, `clearTileVisibilityFor`, `revealHandTo`, and
  `hideHandFrom` update
  explicit visibility grants on a candidate state. A concealed hand may thus
  contain public and private tile types at once. Ankan and anchan meld views
  show each tile type while keeping physical IDs internal. A tile grant follows
  its physical tile until an effect clears or changes that grant.
- `recordClaim` stores call provenance by physical tile and source player,
  separately from current ownership. The same tile may appear in several
  players' furiten lists after later discards and calls.
- `TimingPolicy` offers named options at `BeforeDraw`, `BeforeReplacementDraw`,
  `BeforeDiscard`, `AfterDiscard`, and `AfterReaction` checkpoints. `AfterDiscard`
  pauses between committing the discard and accepting ron or call responses. It
  visits the three other seats clockwise from the discarder. The other
  checkpoints visit all four seats from the current player. If any options are
  offered, `GameState` enters
  `Phase::Choice`; only the indicated player may submit `Action::Choose` with
  an offered option name or `Action::Pass`. Policies are visited in registration
  order within each seat. Each accepted
  effect changes a candidate state, which must pass tile and balance integrity
  checks before commit. Options are re-evaluated after earlier choices. A
  completed reaction window reaches `AfterReaction` only if play continues.
  `Game::withState` carries registered policies into the next match hand.
  With timing policies registered, a committed kan pauses before its rinshan
  draw; the player then submits `Action::Draw` after any offered choices.
- Saki timing policies may also receive typed off-turn events for a discard,
  riichi declaration or acceptance, a resolved call, and the start of an extra
  turn. Event choices visit the event actor first, then clockwise, with policy
  registration order within each seat. Discard and declaration events resolve
  before reaction responses; acceptance and call events resolve after those
  responses. A policy may request one turn interruption during a discard event.
  It takes effect only after reactions: ron ends the hand, and a call takes the
  turn normally; otherwise the interrupting player receives the still-unclaimed
  discard as their draw tile. The event is available to synthetic policies;
  no character card currently uses this dispatch.
- Saki effect choices resolve from the acting player clockwise. The post-discard
  window visits only the three other seats; after reactions, the next turn's
  player goes first. Within a seat, policies retain registration order. A card
  policy declares its source card so Megan's duel can skip its unresolved and
  future choices and action checks while leaving completed changes in place.
- Megan may initiate a duel before her first discard. Her rival's played card
  is suppressed while the duel is active. An outsider's riichi declaration
  ends it immediately, even if ron later cancels the riichi. Hand payments
  and noten payments double only between the duelists. Honba is part of win
  payments; fixed bets and pot awards stay at their ordinary value. With exactly
  two noten players, each pays one distinct tenpai player clockwise before any
  duel multiplier.
- Naruka may pay 1,000 into the card-bet pot to prevent all calls on her
  discard after responses are complete, a proposed facedown discard, or an
  ability tile swap. Preventing a facedown discard leaves it face up and
  continues the discard. Invalid proposals cost nothing. A card policy may
  authorize a Saki-only facedown discard; no such card is enabled yet.
  Facedown discards hide the reaction tile from other player views and offer
  only pass. Ability swap policies mark their choices as swap proposals so
  Naruka can answer before the swap commits.
- `Wall::inspectLiveStart`, `reorderLiveStart`, and the wall-end movement
  methods provide checked tile ordering operations. `setAsideTile` moves an
  existing live-wall or unclaimed pond tile to an owned pile. Its owner sees a
  private set-aside tile; a face-up tile is public. `selectDrawSource` lets the
  pending drawer choose a live-wall slot, their own pond tile, or their own
  set-aside tile at a draw checkpoint. The draw event records that physical
  source separately from its rinshan and last-live scoring context. An
  alternative rinshan draw still moves a live-wall end tile to the dead wall.
- `requestExtraTurn` lets a timing policy grant the active player one extra
  turn tied to their next discard or an uncalled discard that just resolved.
  Calls and ron cancel the grant. The controller counts the turn only when it
  starts, blocks another until that player's next real turn, and treats a call
  turn as real. The player view exposes the current turn kind and per-seat
  counts. If the live wall is empty, the request must select an available
  alternative draw source; otherwise the hand proceeds to exhaustive draw.
- `swapTiles` atomically exchanges physical tiles between concealed hands,
  unclaimed ponds, and current wall slots. It updates the `drawn` reference
  when that hand slot is exchanged and rebuilds permanent-furiten tile lists.
  The offered discard may be swapped only during `AfterDiscard`, before any
  reaction response; the reaction tile then follows the new pond tile. At other
  times an unresolved reaction tile cannot be swapped. A card's timing
  policy decides which exchanges are permitted. `swapMelds` exchanges complete
  meld records while preserving call provenance; its owner rules recompute
  legality for both seats. The player view reports the called source relative
  to the current owner, including when source and owner are the same seat.
- `swapTilesBatch` performs disjoint non-meld slot exchanges as one validated
  update. `returnTilesToLiveEnd` moves an ordered batch from concealed hands,
  unclaimed ponds, set-aside piles, or the live wall to the live-wall end. It
  preserves pond history, rebuilds current furiten, and clears a drawn-tile
  reference if that tile leaves the hand. `setAsideTiles` moves an ordered
  batch into an owned set-aside pile. `drawTilesFromSources` accepts an
  explicit source for each tile: live wall, the drawing player's pond, or their
  owned set-aside pile. Dead-wall replacement draws require explicit ability
  permission and retain rinshan and dead-wall refill context. One incoming tile
  may be marked as the hand's drawn tile. `selectLiveTileFromRun` leaves the
  selected tile at the live-wall start for the pending draw and appends the
  unselected tiles to the live-wall end in their original order. These helpers
  are Saki-only; policies supply card-specific timing, costs, and exhaustion
  behavior.
- `ReactionPolicy::permitsSpecialCall` enables Po and Chan candidates for a
  game mode. `eligible` and `priority` can extend source-seat rules and let a
  special call outrank ron. A skipped structural ron applies normal declined-win
  furiten even when the player submitted a ron response.
- `HandRules::canOwnMeld` checks a fixed meld using the current owner's card
  interpretation. The controller refreshes this status after calls, upgrades,
  and meld exchanges. Illegal ownership makes the player dead handed for wins
  and tenpai until repaired; at a draw it charges one 8,000-point chombo to the
  card-bet pot. Ordinary noten transfers also apply at exhaustive draw.
- `ActionPolicy::validate` receives a read-only state and proposed command. It
  can reject a command before commit. Policies run in registration order and
  must be side-effect-free. A card-tagged action policy may authorize a Saki
  facedown discard. Paid pre-commit prevention is handled by the game controller.
- `HandRules` supplies interpretation, shanten, waits, and winning decompositions.
  Alternate shapes must supply consistent distance and completion behavior;
  interpreting tile counts alone does not implement wildcards. Structural waits
  do not establish yaku eligibility or permission to win (including furiten).
- `ScoringPolicy` evaluates completed hands using an explicit `WinContext` and
  returns yaku, fu, bonuses, limits, and the selected decomposition. Its payment
  methods return transfers without changing game state. See scoring below.
- Player ability state is stored separately from tile data. More precise scoped
  state, card ownership and transfer, new-tile reserves, special tile catalogs,
  and further timing checkpoints remain future extensions.

Kurumi and Shino are enabled when their cards are active in Saki mode. Kurumi
may call Po from her kamicha and declare Shouminpon to upgrade it to a triplet
without a replacement draw. Her open chiitoitsu scores 2 han. Shino may declare
daiminchan from her
kamicha at chii priority, anchan, and shouminchan by extending an open chii
with one concealed tile. Shouminchan uses the ordinary shouminkan robbing and
replacement-draw timing. Megan's suppression blocks new card actions and
Kurumi's open-chiitoitsu bonus, while melds already formed remain in place.
The legacy generic call variant rejects; the supported calls and upgrades have
dedicated actions. Other special calls require an enabling policy.
Tomoki may discard face down, paying 100 points into the card-bet pot for each
face-down tile currently in her pond; the first is free. Menzen tsumo and
iipeikou give her 2 han each, and ryanpeikou is a yakuman. Nodoka may discard
face down once per hand and prevents other players from doing so while active.
Her closed tanyao and pinfu give 2 han each. Naruka's prevention charges
neither Tomoki's cost nor Nodoka's one use. Megan's duel suppression disables
the affected card's future effects.
Aislinn automatically takes an extra turn after an unclaimed tedashi discard
when she is below the configured starting score and every opponent's hand is
closed. The dealer's first discard counts as tedashi. A call turn does not
qualify. An opponent whose successful call first opens their hand pays 1,500
points into the card-bet pot. Takimi may discard face down immediately after
calling chii and automatically takes an extra turn after discarding a numbered
2 or 8, if it passes reactions. A complete hand using only numbered tiles 3–7
scores Super Tanyao for 2 han in place of Tanyao. Jun receives 700 points from
the discarder after a successful call and receives an extra turn after her
required discard. If the call breaks ippatsu, she may give up that extra turn
to discard face down. Naruka can prevent the call or face-down discard; Megan
can suppress the card before it creates a new effect.
The 136-tile integrity check includes set-aside tiles drawn from the normal set;
joker creation and reserves that add tiles require extending the catalog and
location check.

The refactor retains the pre-existing normal-hand decomposition search in
`src/utils/Shanten.cpp`, repairing its surrounding interfaces. Tests cover
known normal/special hands, deterministic dealing, full draw/discard exhaustion,
tile conservation, rejected-command atomicity, policy vetoes, replacement-wall
limits, and explicit unsupported operations.

## Discard reactions

A discard opens a reaction window. Every other player submits exactly one
response. The controller waits for all three before resolving;
network timeouts and automatic passing are not implemented. A call specifies the
physical discarded tile and the required distinct physical tiles from the
caller's hand: one for Po, two for chii or pon, and three for a kan call.
Response order does not determine priority. The ordinary policy permits chii
only from the preceding player, gives pon priority over chii, and breaks equal
priority by seat distance from the discarder. Ron takes precedence over ordinary
meld calls; two or three declared ron claims all succeed, and each receives a full
hand payment from the discarder unless pao redirects a yakuman component. Meld
calls on the final live-wall discard are unavailable.

The selected meld call moves the tile out of the discarder’s pond into an open meld;
the original discard remains in event history. The caller discards without a
draw, after which the usual reaction cycle resumes. Immediate exchange discards
(kuikae) are prohibited: neither the called tile type nor the alternative tile
that completes the two consumed sequence tiles may be discarded immediately.

`ReactionPolicy` provides read-only eligibility and priority overrides for
special modes. The controller always restricts consumed tiles to distinct tiles
actually held by the caller. `legalReactions(player)` lists valid choices for a
pending player and applies action-policy vetoes. This is an internal server API,
not a public view: pending responses and the full game state must not be exposed
to other players by the web server. Policy methods must be deterministic
and side-effect-free. Tests exercise normal priority, reversed response order,
a custom priority override, invalid/duplicate responses, all-pass progression,
last-discard restrictions, meld transfers, and conservation of physical tiles.

Furiten bars ron on every current wait, but never bars a legal tsumo. A wait
tile physically in the player's current pond causes permanent furiten. A tile
called from that player continues to cause furiten regardless of whether it is
in a meld, a concealed hand, or later moves back to the original discarder.
Moving an unclaimed discard out of the pond can end furiten from that tile.
Passing a structurally complete ron or tsumo tile causes furiten even if the
hand has no yaku. Temporary furiten clears on that player's next completed discard, not on
a draw; declining tsumo and then discarding therefore clears it immediately.
Passing while in riichi instead causes furiten for the rest of the hand. In the
CLI, choose `r` and then a physical tile ID to declare riichi with that discard.
The engine accepts this as one command: an invalid choice leaves the turn and
score unchanged. A closed hand must remain in structural tenpai after the
discard, the player needs at least 1,000 points, and at least four live-wall
tiles must remain. Once the declaration discard passes ron, the player pays
1,000 points into the round pot. The declaration discard itself can still be
called. A ron on that discard prevents declaration acceptance and the deposit.
After acceptance, the player must discard each subsequently drawn tile. Double
riichi applies on the first uninterrupted discard. Ippatsu lasts through the
next own draw and ends on the next own discard or an intervening call. Accepted
riichi wins use the ura indicator. The first ron winner in turn order receives
the pot; tsumo gives it to the sole winner. Four accepted riichi declarations
end the round as an abortive draw after the fourth discard passes ron. The pot
remains in `GameState` on a draw for the next hand.

On a turn with a drawn tile, choose `k` in the CLI to select a concealed kan or
upgrade an open pon to an added kan. A player may also claim a discard with a
daiminkan when the three matching tiles are held. Concealed and added kans open
a robbing window before the meld commits; only kokushi may rob a concealed kan.
Anchan also opens a robbing window. Its four tile types are public, and a
kokushi player may ron on a contained tile that completes their hand. The win
command identifies that physical tile. A successful ron cancels the Anchan and
its indicator reveal and replacement draw.
After riichi, only a concealed kan using the just-drawn fourth tile is allowed,
and its structural waits must remain unchanged. A committed kan draws a
replacement tile and interrupts ippatsu. A replacement-tile win receives
rinshan context. Four kans by at least two players end the hand after the next
discard passes ron; four by one player do not trigger that abortive draw.

## Draw outcomes

`GameState::drawOutcome` records an exhaustive or abortive draw reason. At an
exhaustive draw, non-riichi players in structural tenpai may show or decline;
riichi players show automatically. Decisions remain private until all eligible
players respond. A player who declines counts as noten for the 3,000-point
transfer and dealer continuation. Structural and counted tenpai are recorded
separately. All-tenpai and all-noten draws have no noten transfer.

Nagashi mangan takes precedence over noten transfers. It requires that no
discard was ever claimed from the player and that every currently face-up tile
in their pond is a terminal or honor. A claimed discard disqualifies even if
its tile later returns to the player. Face-down pond tiles are ignored, and
there is no minimum number of face-up tiles. Open hands may qualify. Each
qualifying player receives mangan tsumo payments independently, so multiple
qualifiers may pay one another. Historical discard records retain face-up and
claim information after
the physical tile leaves the pond. The riichi pot remains in game state on any
draw for the next hand.

Choose `n` on an uninterrupted first turn with at least nine distinct terminal
and honor tile types to declare a nine-terminals abortive draw. Four identical
first wind discards also cause an abortive draw when their reaction window
passes without a call or ron. Any call, including a kan, interrupts these
opening abortive draws. The existing four-riichi and four-kan abortive draws
also have structured draw outcomes. Abortive draws make no payments in this
controller. Ron takes precedence over draw outcomes; four riichi takes
precedence if it coincides with four winds.

## Round settlement

`GameState` keeps three separate values: `riichiPot` contains only riichi-stick
points, `honbaCount` is a count rather than a point balance, and `cardBetPot` is
one aggregate balance for Saki card bets and chombo payments. The controller uses the current
`honbaCount` when a hand ends, allowing future abilities to add honba during a
hand. This ordinary engine does not expose a generic card-bet action; future
card effects must debit a player's score when adding bets to `cardBetPot`.
Draw-time chombo debits 8,000 points per affected player and adds the same
amount to that pot; the pot carries to the next win.

On tsumo, each opponent pays 100 points per honba. On ron, the discarder pays
300 per honba to the first winner in turn order, even with multiple ron. The
first ron winner, or the sole tsumo winner, receives `riichiPot` and
`cardBetPot` as separate awards. Draws retain both pots and pay no honba within
the hand; `Match` advances the honba count at the hand boundary.

Pao is recorded when a player feeds a call completing visible daisangen,
daisuushii, or suukantsu. Visible sets include concealed kans. It applies only
if the corresponding yakuman is scored. The liable player pays that yakuman's
component in full on tsumo or splits it with a different ron discarder; other
stacked yakuman use ordinary payments. Daisuushii liability includes its enabled
double-yakuman value. On a single liable yakuman tsumo, the liable player also
pays all honba. With additional yakuman, opponents pay normal tsumo honba;
the ron discarder always pays ron honba. The rules follow the liability pattern
in [WRC 2025](https://ooyamaneko.net/download/mahjong/riichi/WRC_Rules_2025_en.pdf#page=34),
adapted to this project's multiple-ron and double-yakuman rules.

`WinOutcome` records combined hand and honba payments, applied pao, and each pot
award. `GameState::roundSettlement` records the completed hand's final scores,
payment ledger, honba count, and awarded or retained pot balances. `Match`
consumes it to rotate the dealer and start the next hand.

## Match progression

`Match` keeps scores, honba, riichi sticks, and card bets across fresh seeded
hands. The original dealer is player 1; seats stay fixed as the dealer rotates.
Each hand uses a separate wall. Round-scoped flags, melds, histories, and pao
liabilities start fresh. The match records every hand settlement.

With `MatchRules::mode` set to `GameMode::Saki`, `Match` shuffles 69 unique workbook cards
with a separate random generator seeded from the match seed and deals six per
player. Himeko is excluded from the deck. Card selection pauses play after
haipai and before the first draw; chosen cards become public only after all
players choose. `Match::viewFor` exposes only the viewer's six cards and
selection, plus public played cards. After settlement, every winner's played
card is mulliganed. Other players may keep or mulligan theirs. Mulliganed cards
enter a discard pile; the deck is used first and the pile is shuffled only when
the deck runs out. Hands return to six cards before the next selection. This
also runs after the final hand. Megan's duel and Naruka's paid prevention are
enabled alongside Kurumi's and Shino's call abilities, Tomoki's and Nodoka's
face-down and scoring abilities, and Aislinn's, Takimi's, and Jun's turn effects.

The dealer repeats after a win in the first winning group, an exhaustive draw
where the dealer shows tenpai (keiten), or any abortive draw. All current simultaneous
ron winners belong to the first group. Honba increases after any draw or dealer
repeat and resets after a nondealer win. A later Saki win group can be marked
separately so it does not grant dealer continuation.

The base match runs from East 1 through South 4. With extension enabled, after
South 4 and after each later hand it stops once a player reaches the starting
score plus the configured target; otherwise it continues through West and North.
North 4 ends the match even if the dealer would repeat. With extension disabled,
South 4 ends when its dealer does not repeat. Agariyame, when enabled, ends the
match after South 4 or any extension hand if the current dealer ranks first.
Bankruptcy, when enabled, ends the match after any hand with a negative score;
zero does not count. The defaults enable all three options, with a 25,000 start
and a target 5,000 above it.

Final rank uses raw scores before any leftover pots, breaking ties by original
seat order. Any leftover riichi and card-bet points go to that first-place
player, so the award cannot change the ranking. Standings report raw scores
after this award and optional uma/oka placement scores separately.

## Hand evaluation and scoring

`winningDecompositions` enumerates standard four-group/one-pair hands, seven
distinct pairs, and thirteen orphans. Standard decompositions identify the group
or pair receiving the winning tile and the resulting wait. Fixed ordinary kans
are supported by analysis, scoring, and gameplay. Fixed Po pairs and four-tile
sequence kans are also supported. Po can be the fixed pair of a standard hand or
one of seven pairs in open chiitoitsu, which is worth one han and 25 fu. Chan
counts for kan-count and sequence yaku but has no meld fu. Matching Chans must
be exact for Sanshoku; matching Anchans must be exact for Iipeikou or
Ryanpeikou. Ittsuu excludes Chan. Anchan alone does not prevent pinfu. Other
custom melds require an alternate evaluator.

`ScoringPolicy::score(hand, context)` requires the completed concealed hand,
including the winning tile for both ron and tsumo. The context identifies that
physical tile, winner, source, dealer, seat/round winds, situational yaku, and
active indicator tiles. Tsumo uses the winner as the source. The controller
establishes active dora indicators, last-live-tile, chankan, and replacement-draw
status. The scorer checks input consistency but does not prove event history or legal
permission to declare a win.

A structurally complete hand with no yaku returns `eligible == false` and zero
base points, even when it has dora. Malformed inputs and incomplete hands throw.
The result separates yaku han from dora, ura, and red bonuses, includes the fu
breakdown and limit, and selects the most valuable decomposition. Each yakuman
yaku exposes 13 han per yakuman multiplier for future Saki card effects
(including Shirouzu Mairu): a double yakuman exposes 26 han. Its explicit
yakuman classification controls ordinary payment calculation.

Scoring compares every legal winning-tile placement and decomposition by
payment value, including its wait fu. In Saki mode, an active effect may mark
the physical winning tile as a joker; the scorer tries every tile identity and
decomposition, including identities that add yaku, dora, or ura dora, and uses
the highest-value eligible result. A joker never earns aka dora. Win guarantees
and prohibitions are evaluated by Saki action policies before settlement;
prohibitions take precedence unless a guaranteeing policy explicitly overrides
them. Ordinary mode cannot install these ability policies.

The approved default `ScoringRules` enable open tanyao, stacked and double
yakuman variants, and counted yakuman at 13+ han. There are no local yaku.
Kiriage mangan is disabled; a double-wind pair earns 4 fu. These choices
are explicit configuration, not a claim to implement a named tournament profile.
Red fives default to physical IDs 16, 52, and 88 (one per suit); the configured
ID list can be changed or emptied. Ura bonuses apply only with riichi. Supply
only active indicators, not the entire wall's indicator reserve.

Supported ordinary yaku: riichi, double riichi, ippatsu, closed tsumo, tanyao,
pinfu, iipeikou, ryanpeikou, yakuhai, chiitoitsu, toitoi, sanankou, sankantsu,
sanshoku doujun/doukou, ittsuu, chanta, junchan, honroutou, shousangen, honitsu,
chinitsu, rinshan, chankan, haitei, and houtei. Supported yakuman: kokushi,
suuankou, daisangen, shousuushii, daisuushii, tsuuiisou, chinroutou, ryuuiisou,
chuuren, suukantsu, tenhou, and chiihou.
The game awards tenhou and chiihou automatically in both modes. Tenhou on
the first turn also makes kokushi, suuankou, or chuuren use its double-yakuman
wait variant regardless of the winning tile when that option is enabled.

`payments(context, result)` calculates payer-to-winner transfers, rounding each
payment up to 100 points. `settle` retains the earlier interface but likewise
only calculates transfers. Neither mutates scores; `Game` applies the returned
payments when a win is declared. The controller now tracks accepted riichi
deposits and awards that pot on a win; the award is recorded separately from
win payments in `WinOutcome::riichiPotAward`. Honba and pao payments are
calculated by the controller, then combined by payer before ability modifiers.
For simultaneous ron, the first winner in turn
order after the discarder receives honba and both pots.
`nagashiManganPayments(winner, dealer)` calculates mangan tsumo payments for one
qualified player. The controller checks eligibility and combines payments for
multiple qualifiers. Nagashi mangan is not a winning-hand yaku.

`analysis_tests` and `scoring_tests` contain expected structures, yaku, fu,
limits, and payments independently specified in the fixtures. `engine_tests`
covers the draw/discard/call controller; `round_tests` covers wins, simultaneous
ron, payment application, and furiten timing.
