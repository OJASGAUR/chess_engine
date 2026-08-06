# Chess Engine

A compact, header-only C++ chess engine with a Pygame graphical front end. The engine plays through a
terminal loop or over the **UCI** protocol, and the Python GUI drives the same binary as a child
process.

## Table of Contents

- [Overview](#overview)
- [Getting Started](#getting-started)
- [Project Structure](#project-structure)
- [Core Engine Architecture](#core-engine-architecture)
- [Board Representation](#board-representation)
- [Move Generation](#move-generation)
- [Zobrist Hashing](#zobrist-hashing)
- [AI Search and Evaluation](#ai-search-and-evaluation)
- [Interfaces and Interaction Modes](#interfaces-and-interaction-modes)
- [Graphical Assets](#graphical-assets)
- [Glossary](#glossary)

## Overview

The project is split into two cooperating halves:

| Half | Language | Responsibility |
| --- | --- | --- |
| Engine | C++11 (header-only) | Board state, legal move generation, search, evaluation, UCI I/O |
| Front end | Python 3 + Pygame | Menu, board rendering, input handling, engine supervision |

The engine is a single translation unit: `main.cpp` includes `game.h` and `uci.h`, which in turn pull
in `ai.h`, `moves.h`, `board.h` and `zobrist.h`. There is no build system — one `g++` invocation
produces the `chess` binary.

The same binary serves two interaction modes:

```mermaid
flowchart TD
    A["main.cpp"] --> B{"argv[1] == --uci ?"}
    B -- "yes" --> C["UCI::run()"]
    B -- "no" --> D["Game::run()"]
    C --> E["stdin / stdout line protocol"]
    D --> F["Interactive terminal loop"]
    E --> G["chess_gui.py (Pygame)"]
```

Feature highlights:

- Full legal move generation: castling, en passant, all four promotion pieces
- Negamax search with alpha-beta pruning, iterative deepening and a hard time limit
- Transposition table keyed by an incrementally maintained Zobrist hash
- Move ordering via TT move, MVV-LVA captures, promotions, killer moves and a history heuristic
- Quiescence search over captures, en passant and promotions
- Null-move pruning and a one-ply check extension
- Three difficulty levels wired to both the terminal menu and the UCI `Skill Level` option

## Getting Started

### Prerequisites

- A C++ compiler with C++11 support or newer (`g++`, `clang++`)
- Python 3 with `pygame` (only needed for the GUI)

### Build the engine

```bash
g++ -std=c++17 -O2 -o chess main.cpp
```

### Play in the terminal

```bash
./chess
```

The terminal game asks for a colour and a difficulty, then accepts these commands:

| Command | Effect |
| --- | --- |
| `e2e4` | Make a move, given as from-square followed by to-square |
| `undo` | Take back the last move pair (AI move + your move) |
| `diff` | Change difficulty mid-game |
| `hint` | Print the move the AI would play |
| `help` | Re-print the command list |
| `quit` | Exit |

### Play in the GUI

```bash
pip install pygame
python3 download_pieces.py      # optional: fetch piece PNGs
python3 chess_gui.py            # auto-detects ./chess next to the script
python3 chess_gui.py /path/to/chess
```

If the binary cannot be found, the GUI renders an error screen with the exact compile command.

### Drive the engine over UCI

```bash
./chess --uci
uci
isready
position startpos moves e2e4 e7e5
go movetime 2000
```

## Project Structure

| Path | Role |
| --- | --- |
| `main.cpp` | Entry point; dispatches to UCI mode or the terminal game |
| `board.h` | Piece constants, `Move`, `StateSnapshot`, `Board` |
| `moves.h` | `MoveGenerator`: pseudo-legal generation, legality filtering, make/undo, check detection |
| `zobrist.h` | Random key tables for incremental position hashing |
| `ai.h` | Piece values, piece-square tables, evaluation, transposition table, `ChessAI` search |
| `game.h` | `Game`: terminal menus, command parsing, human-vs-AI loop |
| `uci.h` | `UCI`: command dispatcher, FEN parsing, UCI move encoding/decoding |
| `chess_gui.py` | Pygame GUI plus a Python mirror of the rules and a UCI process wrapper |
| `download_pieces.py` | Downloads the 12 piece PNGs into the repository root |
| `wP.png` … `bK.png` | Piece sprites consumed by the GUI |

Header dependencies:

```mermaid
graph TD
    main["main.cpp"] --> game["game.h"]
    main --> uci["uci.h"]
    game --> ai["ai.h"]
    uci --> ai
    ai --> moves["moves.h"]
    moves --> board["board.h"]
    board --> zob["zobrist.h"]
```

## Core Engine Architecture

Four classes carry the whole engine, and each owns one concern:

```mermaid
classDiagram
    class Board {
        +int grid[8][8]
        +bool whiteTurn
        +bool whiteCanCastleK
        +bool whiteCanCastleQ
        +bool blackCanCastleK
        +bool blackCanCastleQ
        +int enPassantRow
        +int enPassantCol
        +uint64_t hash
        +vector~Move~ moveHistory
        +reset()
        +takeSnapshot() StateSnapshot
        +restoreSnapshot(s)
        +print()
    }
    class MoveGenerator {
        +makeMove(b, m)
        +undoMove(b, m)
        +isInCheck(b, whiteKing) bool
        +generateLegalMoves(b) vector~Move~
    }
    class ChessAI {
        +int maxDepth
        +long long timeLimitMs
        +int nodesVisited
        +setEasy()
        +setMedium()
        +setHard()
        +getBestMove(board) Move
        +negamax(board, depth, alpha, beta, nullOk, ply) int
        +quiesce(board, alpha, beta, ply) int
    }
    class Game {
        +bool humanIsWhite
        +run()
        +getStatus() GameStatus
    }
    class UCI {
        +run()
    }
    MoveGenerator ..> Board : "mutates"
    ChessAI --> MoveGenerator : "owns gen"
    Game --> Board
    Game --> MoveGenerator
    Game --> ChessAI
    UCI --> Board
    UCI --> MoveGenerator
    UCI --> ChessAI
```

A single AI move request flows through all of them:

```mermaid
sequenceDiagram
    participant Caller as "Game / UCI"
    participant AI as "ChessAI"
    participant Gen as "MoveGenerator"
    participant B as "Board"

    Caller->>AI: getBestMove(board)
    AI->>Gen: generateLegalMoves(board)
    Gen->>B: makeMove / isInCheck / undoMove
    Gen-->>AI: legal moves
    loop iterative deepening 1..maxDepth
        AI->>AI: sortMoves(ttMove, ply)
        AI->>Gen: makeMove(move)
        AI->>AI: negamax(depth-1, -beta, -alpha)
        AI->>Gen: undoMove(move)
    end
    AI-->>Caller: best Move
```

## Board Representation

`Board` stores an `int grid[8][8]` indexed as `grid[row][col]`, where **row 0 is rank 8** and
**col 0 is file a**. A square in algebraic notation therefore maps as `row = 8 - rank`,
`col = file - 'a'`.

Signed integers encode both colour and type: white pieces are positive, black pieces are the
negation, and `0` is an empty square.

| Piece | White | Black | `abs()` |
| --- | --- | --- | --- |
| Pawn | `W_PAWN = 1` | `B_PAWN = -1` | 1 |
| Knight | `W_KNIGHT = 2` | `B_KNIGHT = -2` | 2 |
| Bishop | `W_BISHOP = 3` | `B_BISHOP = -3` | 3 |
| Queen | `W_QUEEN = 4` | `B_QUEEN = -4` | 4 |
| King | `W_KING = 5` | `B_KING = -5` | 5 |
| Rook | `W_ROOK = 6` | `B_ROOK = -6` | 6 |
| Empty | `EMPTY = 0` | `EMPTY = 0` | 0 |

Note that the rook is `6`, not `4` — the ordering is unusual, so every lookup table in the project
(`PVAL`, the PST switch, promotion lists) follows this exact numbering.

Besides the grid, `Board` tracks the side to move, four castling-rights flags, the en-passant target
square (`-1, -1` when none) and the running Zobrist `hash`. `moveHistory` keeps the played moves so
the terminal game can undo them.

### Snapshots and reversible moves

Irreversible state is captured in a `StateSnapshot` before each move and restored wholesale
afterwards, which makes undo `O(1)` and exact — including the hash, so it is never recomputed.

```mermaid
flowchart LR
    A["Move struct"] --> B["snap = board.takeSnapshot()"]
    B --> C["mutate grid, rights, EP, side, hash"]
    C --> D["search subtree"]
    D --> E["undoMove: restore grid squares"]
    E --> F["board.restoreSnapshot(m.snap)"]
```

`StateSnapshot` holds the four castling flags, `enPassantRow`/`enPassantCol`, `whiteTurn` and
`hash`. `Move` holds the from/to coordinates, the captured piece, the promotion piece, the
`isCastle` and `isEnPassant` flags, its own snapshot and an ordering `score`.

## Move Generation

`MoveGenerator` produces moves in two stages: cheap **pseudo-legal** generation, then a legality
filter that plays each candidate and rejects the ones that leave the mover's king in check.

```mermaid
flowchart TD
    A["generateLegalMoves(b)"] --> B["genPseudo(b)"]
    B --> C["for each pseudo move"]
    C --> D["makeMove(b, m)"]
    D --> E{"isInCheck(b, mover)?"}
    E -- "no" --> F["keep move"]
    E -- "yes" --> G["discard move"]
    F --> H["undoMove(b, m)"]
    G --> H
    H --> I["return legal moves"]
```

### Per-piece generation

| Piece | Generator | Notes |
| --- | --- | --- |
| Pawn | `genPawn` | Single push, double push from the start rank, diagonal captures, en passant, promotion expanded into Q/R/B/N |
| Knight | `genKnight` | Eight fixed offsets |
| Bishop | `genSlide(diag=true, straight=false)` | Rays stop on the first occupied square |
| Rook | `genSlide(diag=false, straight=true)` | Shares the ray walker with bishop and queen |
| Queen | `genSlide(diag=true, straight=true)` | All eight directions |
| King | `genKing` | Eight neighbours plus castling |

Castling is emitted only when the king is on its home square, is not currently in check, the
intervening squares are empty, and the squares the king crosses are unattacked. `sqAttacked`
answers that by temporarily planting a king on the square and reusing `isInCheck`.

### Check detection

`isInCheck` never mutates the board. It locates the king, then probes outward by attacker type:
pawn diagonals, knight jumps, diagonal rays for bishop/queen, straight rays for rook/queen, and
king adjacency.

### Make and unmake

`makeMove` performs the grid mutation and the matching incremental hash updates in one pass:

1. XOR out the old castling rights and the old en-passant file
2. XOR the moving piece off its source square
3. Remove the en-passant victim, if any
4. Relocate the rook for castling, updating the hash for both rook squares
5. XOR out a captured piece
6. Substitute the promotion piece, then XOR the piece onto the destination
7. Revoke castling rights when a king or rook moves, or when a rook is captured on its home square
8. XOR in the new castling rights, set and hash the new en-passant file
9. Flip `whiteTurn` and XOR `Zobrist::SIDE`

`undoMove` reverses only the grid edits — restoring the pawn after a promotion, the victim after an
en-passant capture, and the rook after castling — then calls `restoreSnapshot` for everything else.

## Zobrist Hashing

`zobrist.h` fills four tables from a `std::mt19937_64` seeded with the fixed constant
`0xDEADBEEFCAFEBABE`, so hashes are reproducible across runs.

| Table | Shape | Meaning |
| --- | --- | --- |
| `PIECE` | `[13][8][8]` | Key per piece per square, indexed by `idx(piece) = piece + 6` |
| `SIDE` | scalar | XOR-ed in when it is black's turn |
| `CASTLE` | `[4]` | `0 = WK`, `1 = WQ`, `2 = BK`, `3 = BQ` |
| `EP_FILE` | `[8]` | Keyed by the en-passant target column |

`Zobrist::init()` is idempotent and is called from the `Board` constructor. The convention is that
white to move contributes nothing and black to move XORs `SIDE`.

```mermaid
flowchart LR
    A["hash"] --> B["XOR out: source square, old rights, old EP"]
    B --> C["XOR in: destination square, new rights, new EP"]
    C --> D["XOR SIDE"]
    D --> E["new hash"]
    E --> F["TT index = hash % TT_SIZE"]
```

`Board::reset()` computes the hash from scratch by XOR-ing every occupied square plus all four
castling keys. `UCI::parseFEN` does the same for an arbitrary position. Everywhere else the hash is
maintained incrementally, and undo restores it from the snapshot.

## AI Search and Evaluation

### Evaluation

`evalBoard` is a material plus piece-square sum. Material comes from
`PVAL = { 0, 100, 320, 330, 900, 20000, 500 }`, indexed by `abs(piece)`, so a pawn is 100, a knight
320, a bishop 330, a queen 900, a rook 500 and the king 20000. Positional bonuses come from
`PST_P`, `PST_N`, `PST_B`, `PST_R`, `PST_Q` and `PST_K`, written from white's perspective and
mirrored for black by indexing row `7 - r`. The result is negated when black is to move, so the
score is always from the perspective of the side to move.

### Search structure

```mermaid
flowchart TD
    A["getBestMove"] --> B["clearSearchTables()"]
    B --> C["generateLegalMoves at root"]
    C --> D["depth = 1 .. maxDepth"]
    D --> E["sortMoves with root TT move"]
    E --> F["negamax(depth-1) per move, negated"]
    F --> G{"stopSearch or outOfTime?"}
    G -- "no" --> D
    G -- "yes" --> H["return best move of last completed iteration"]
```

Inside `negamax`, in order:

```mermaid
flowchart TD
    A["negamax(depth, alpha, beta, nullOk, ply)"] --> B["node counter, time check every 4096 nodes"]
    B --> C["TT probe: EXACT / LOWER / UPPER cutoffs"]
    C --> D{"in check?"}
    D -- "yes" --> E["depth += 1 (check extension)"]
    D -- "no" --> F["continue"]
    E --> G{"depth == 0?"}
    F --> G
    G -- "yes" --> H["quiesce(alpha, beta)"]
    G -- "no" --> I["generateLegalMoves"]
    I --> J{"no moves?"}
    J -- "yes" --> K["checkmate: -100000 + ply, else stalemate 0"]
    J -- "no" --> L{"null-move allowed?"}
    L -- "yes" --> M["flip side, search depth-R-1, fail-high => return beta"]
    L -- "no" --> N["sortMoves"]
    M --> N
    N --> O["recurse, alpha-beta, killers + history on cutoff"]
    O --> P["store TT entry with EXACT / LOWER / UPPER flag"]
```

Key mechanisms:

- **Iterative deepening** — the root searches depth 1 upward and keeps the best move from the last
  *completed* iteration, so a truncated iteration never corrupts the answer.
- **Time control** — `outOfTime()` is polled every 4096 nodes and sets `stopSearch`; partial results
  are not stored in the TT.
- **Transposition table** — `TT_SIZE = 1 << 20` entries indexed by `hash % TT_SIZE`. Each `TTEntry`
  holds the hash, score, depth, a `TTFlag` (`TT_EXACT`, `TT_LOWER`, `TT_UPPER`) and a 12-bit best
  move encoded as `(fromSq << 6) | toSq`. Even a too-shallow entry still supplies a move hint.
- **Null-move pruning** — skipped when in check, at shallow depth, or when the caller already passed.
  The reduction is `R = 3` at depth ≥ 6, otherwise `R = 2`.
- **Check extension** — one extra ply whenever the side to move is in check.
- **Quiescence search** — after the depth budget is spent, only captures, en-passant captures and
  promotions are explored, with a stand-pat cutoff against beta.
- **Mate scores** — `-100000 + ply`, so shorter mates score better.

### Move ordering

`sortMoves` assigns a score to every move and sorts descending:

| Priority | Score | Category |
| --- | --- | --- |
| 1 | `2,000,000` | Transposition-table move |
| 2 | `1,000,000 + 10 * victim - attacker` | Captures and en passant (MVV-LVA) |
| 3 | `900,000 + PVAL[promo]` | Promotions |
| 4 | `800,000` | First killer move at this ply |
| 5 | `700,000` | Second killer move at this ply |
| 6 | `history[side][from][to]` | Quiet moves |

`killers[2][MAX_PLY]` and `history[2][64][64]` are reset by `clearSearchTables()` at the start of
every root search. On a beta cutoff by a quiet move, the killers shift down and the history entry is
incremented by `depth * depth`.

### Difficulty levels

| Level | Setter | Depth | Time limit | UCI `Skill Level` |
| --- | --- | --- | --- | --- |
| Easy | `setEasy()` | 3 | 500 ms | 1 |
| Medium | `setMedium()` | 5 | 2000 ms | 2 (default) |
| Hard | `setHard()` | 7 | 5000 ms | 3 |

## Interfaces and Interaction Modes

### Terminal game

`Game::run()` prints a banner, asks for colour and difficulty, then loops: render the board, print
status, detect checkmate or stalemate, and either let the AI move or read a command. AI moves are
reported with the elapsed milliseconds and the node count. `undo` pops two half-moves so it is the
human's turn again, and `hint` runs a full search without playing the result.

```mermaid
stateDiagram-v2
    [*] --> ChooseColor
    ChooseColor --> ChooseDifficulty
    ChooseDifficulty --> Render
    Render --> Terminal : checkmate or stalemate
    Render --> AIMove : AI to move
    Render --> HumanInput : human to move
    AIMove --> Render
    HumanInput --> Render : legal move, undo, diff, hint, help
    HumanInput --> Terminal : quit
    Terminal --> [*]
```

### UCI mode

`UCI::run()` unbuffers stdout and dispatches one command per line.

| Command | Behaviour |
| --- | --- |
| `uci` | Replies `id name ChessEngine v3`, the `Skill Level` spin option, then `uciok` |
| `isready` | Replies `readyok` |
| `ucinewgame` | Resets the board |
| `setoption name Skill Level value <n>` | `1` → easy, `3` → hard, anything else → medium |
| `position startpos [moves ...]` | Resets, then applies each UCI move |
| `position fen <fen> [moves ...]` | Parses the FEN, then applies each UCI move |
| `go movetime <ms>` / `go depth <d>` | Sets the time limit and/or depth, then searches |
| `go wtime <ms> btime <ms>` | Allots 1/30 of the mover's remaining time, minimum 100 ms |
| `go infinite` | Treated as depth 7 with a 30 s cap |
| `stop` | No-op — the search is synchronous |
| `quit` | Exits the process |

Every search prints an `info depth ... nodes ...` line followed by `bestmove <move>`, or
`bestmove 0000` when no legal move exists. Moves are text like `e2e4`, with an optional fifth
promotion character (`q`, `r`, `b`, `n`); when a promotion move is played without that character,
the engine defaults to a queen.

### Pygame GUI

`chess_gui.py` never links against the engine — it launches `./chess --uci` as a subprocess, writes
commands to its stdin, and drains stdout on a reader thread into a queue. Searches run on a worker
thread so the 60 FPS render loop stays responsive.

```mermaid
sequenceDiagram
    participant User
    participant GUI as "chess_gui.py"
    participant PB as "PyBoard"
    participant Eng as "chess --uci"

    User->>GUI: click from-square, click to-square
    GUI->>PB: legal_dests / apply(uci)
    GUI->>Eng: position startpos moves ...
    GUI->>Eng: go movetime skill_time
    Eng-->>GUI: info ... / bestmove e7e5
    GUI->>PB: apply(bestmove)
    GUI->>Eng: go movetime 50 (probe for game over)
    Eng-->>GUI: bestmove 0000 means checkmate or stalemate
    GUI-->>User: redraw board, panel, status
```

`PyBoard` is a Python mirror of the rules — pseudo-legal destinations, attack detection, castling,
en passant and promotion — used purely for local highlighting and legality checks so clicks feel
instant. The engine remains the authority on which move to play, and the GUI replays the whole move
list after an undo rather than unmaking moves.

Screen layout is an 8×8 board of 80 px squares plus a 240 px side panel and a 60 px status strip.
The panel shows side to move, an "AI thinking" indicator, difficulty, your colour, a resign button
and the recent move list. Overlays mark the last move, the selected square, legal destinations and a
king in check.

| Input | Action |
| --- | --- |
| Left click | Select a piece, then a highlighted destination |
| `U` | Undo the last move pair |
| `F` | Flip board orientation |
| `R` | Resign |
| `N` | New game — return to the menu |
| `ESC` | Back to the menu, or quit from the menu |

The menu picks colour and difficulty (Easy / Medium / Hard, mapped to 500 / 2000 / 5000 ms) before
`run_game` starts. Promotions open a modal dialog offering queen, rook, bishop and knight, also
selectable with the `Q`, `R`, `B` and `N` keys.

## Graphical Assets

Twelve PNG sprites named `wP`, `wN`, `wB`, `wR`, `wQ`, `wK` and `bP`, `bN`, `bB`, `bR`, `bQ`, `bK`
live in the repository root.

`download_pieces.py` fetches them from the chess.com theme CDN, renaming the lowercase source files
to the mixed-case names the GUI expects, and writes them next to the script.

At startup `_load_piece_pngs()` searches the script directory, the current working directory and a
`pieces/` subdirectory of each, trying both `.png` and `.PNG`. Loaded sprites are cached raw, then
`_remove_white_bg()` punches out near-white pixels (all channels above 210) via `pygame.surfarray`,
falling back to a colour key if that module is unavailable. Scaled surfaces are memoised per
`(piece, size)`.

```mermaid
flowchart TD
    A["get_piece_surface(piece, sz)"] --> B{"cached?"}
    B -- "yes" --> C["return cached surface"]
    B -- "no" --> D{"PNG loaded for piece?"}
    D -- "yes" --> E["remove white background, smoothscale"]
    D -- "no" --> F["_make_piece_surface: vector fallback, 4x supersampled"]
    E --> G["store in cache"]
    F --> G
    G --> C
```

If no PNGs are found, the GUI draws every piece procedurally, so it is fully playable without any
assets.

## Glossary

| Term | Meaning |
| --- | --- |
| **Alpha-beta pruning** | Cutting branches that cannot influence the final score, bounded by the window `[alpha, beta]` |
| **Check extension** | Searching one extra ply when the side to move is in check |
| **En passant** | Capturing a pawn that has just advanced two squares, as if it had advanced one |
| **FEN** | Forsyth-Edwards Notation, a one-line description of a position |
| **History heuristic** | Per-side `from`/`to` counters incremented by `depth * depth` on cutoffs, used to order quiet moves |
| **Iterative deepening** | Repeating the search at increasing depth so a time cut still yields a usable move |
| **Killer move** | A quiet move that caused a cutoff at the same ply in a sibling branch, tried early |
| **Make/unmake** | Playing a move on the board and reversing it exactly, using a saved snapshot |
| **Mate score** | `-100000 + ply`, which makes shorter mates more attractive |
| **MVV-LVA** | Most Valuable Victim − Least Valuable Attacker, the capture-ordering rule |
| **Negamax** | Minimax expressed from the mover's point of view, so `score(parent) = -score(child)` |
| **Null-move pruning** | Passing the turn to prove a position is so strong the branch can be cut |
| **Ply** | One half-move by one side |
| **Pseudo-legal move** | A geometrically legal move that may still leave the own king in check |
| **PST** | Piece-square table: a per-square positional bonus for a piece type |
| **Quiescence search** | A capture- and promotion-only search past the depth limit that damps the horizon effect |
| **Stand pat** | Using the static evaluation as a lower bound inside quiescence search |
| **Transposition table** | A hash-indexed cache of previously searched positions and their bounds |
| **UCI** | Universal Chess Interface, the plain-text protocol between engine and front end |
| **Zobrist hashing** | XOR-based incremental position hashing built from random per-feature keys |
