#pragma once
#include "board.h"
#include "moves.h"
#include <climits>
#include <algorithm>
#include <iostream>
#include <chrono>
#include <cstring>

// ─────────────────────────────────────────────────────────────────────────────
//  Piece values
//  Indexed by abs(piece): 0=none 1=P 2=N 3=B 4=Q 5=K 6=R
//  Matches the piece constants: W_PAWN=1 W_KNIGHT=2 W_BISHOP=3
//                               W_QUEEN=4 W_KING=5 W_ROOK=6
// ─────────────────────────────────────────────────────────────────────────────
static const int PVAL[7] = { 0, 100, 320, 330, 900, 20000, 500 };

// ─────────────────────────────────────────────────────────────────────────────
//  Piece-Square Tables  (white's perspective; black mirrors via 7-row)
// ─────────────────────────────────────────────────────────────────────────────
static const int PST_P[8][8] = {
    {  0,  0,  0,  0,  0,  0,  0,  0 },
    { 50, 50, 50, 50, 50, 50, 50, 50 },
    { 10, 10, 20, 30, 30, 20, 10, 10 },
    {  5,  5, 10, 27, 27, 10,  5,  5 },
    {  0,  0,  0, 25, 25,  0,  0,  0 },
    {  5, -5,-10,  0,  0,-10, -5,  5 },
    {  5, 10, 10,-25,-25, 10, 10,  5 },
    {  0,  0,  0,  0,  0,  0,  0,  0 }
};
static const int PST_N[8][8] = {
    {-50,-40,-30,-30,-30,-30,-40,-50 },
    {-40,-20,  0,  5,  5,  0,-20,-40 },
    {-30,  5, 10, 15, 15, 10,  5,-30 },
    {-30,  0, 15, 20, 20, 15,  0,-30 },
    {-30,  5, 15, 20, 20, 15,  5,-30 },
    {-30,  0, 10, 15, 15, 10,  0,-30 },
    {-40,-20,  0,  0,  0,  0,-20,-40 },
    {-50,-40,-30,-30,-30,-30,-40,-50 }
};
static const int PST_B[8][8] = {
    {-20,-10,-10,-10,-10,-10,-10,-20 },
    {-10,  5,  0,  0,  0,  0,  5,-10 },
    {-10, 10, 10, 10, 10, 10, 10,-10 },
    {-10,  0, 10, 10, 10, 10,  0,-10 },
    {-10,  5,  5, 10, 10,  5,  5,-10 },
    {-10,  0,  5, 10, 10,  5,  0,-10 },
    {-10,  0,  0,  0,  0,  0,  0,-10 },
    {-20,-10,-10,-10,-10,-10,-10,-20 }
};
// FIX: seventh-rank bonus must be at row 1 (white's rank 7), not row 6
// The old table had it at row 6, giving it to the WRONG rank.
static const int PST_R[8][8] = {
    {  0,  0,  0,  5,  5,  0,  0,  0 },   // row 0 = rank 8
    {  5, 10, 10, 10, 10, 10, 10,  5 },   // row 1 = rank 7  ← seventh-rank bonus
    { -5,  0,  0,  0,  0,  0,  0, -5 },
    { -5,  0,  0,  0,  0,  0,  0, -5 },
    { -5,  0,  0,  0,  0,  0,  0, -5 },
    { -5,  0,  0,  0,  0,  0,  0, -5 },
    { -5,  0,  0,  0,  0,  0,  0, -5 },
    {  0,  0,  0,  0,  0,  0,  0,  0 }    // row 7 = rank 1 (home rank)
};
static const int PST_Q[8][8] = {
    {-20,-10,-10, -5, -5,-10,-10,-20 },
    {-10,  0,  5,  0,  0,  0,  0,-10 },
    {-10,  5,  5,  5,  5,  5,  0,-10 },
    {  0,  0,  5,  5,  5,  5,  0, -5 },
    { -5,  0,  5,  5,  5,  5,  0, -5 },
    {-10,  0,  5,  5,  5,  5,  0,-10 },
    {-10,  0,  0,  0,  0,  0,  0,-10 },
    {-20,-10,-10, -5, -5,-10,-10,-20 }
};
static const int PST_K[8][8] = {
    {-30,-40,-40,-50,-50,-40,-40,-30 },
    {-30,-40,-40,-50,-50,-40,-40,-30 },
    {-30,-40,-40,-50,-50,-40,-40,-30 },
    {-30,-40,-40,-50,-50,-40,-40,-30 },
    {-20,-30,-30,-40,-40,-30,-30,-20 },
    {-10,-20,-20,-20,-20,-20,-20,-10 },
    { 20, 20,  0,  0,  0,  0, 20, 20 },
    { 20, 30, 10,  0,  0, 10, 30, 20 }
};

// Static evaluation: positive = good for the side to move
static int evalBoard(Board& b) {
    int score = 0;
    for (int r=0; r<8; r++) for (int c=0; c<8; c++) {
        int p = b.grid[r][c];
        if (p == EMPTY) continue;
        bool isW = (p > 0);
        int  ap  = abs(p);
        int  row = isW ? r : (7-r);
        int  pst = 0;
        switch (ap) {
            case 1: pst = PST_P[row][c]; break;
            case 2: pst = PST_N[row][c]; break;
            case 3: pst = PST_B[row][c]; break;
            case 6: pst = PST_R[row][c]; break;
            case 4: pst = PST_Q[row][c]; break;
            case 5: pst = PST_K[row][c]; break;
        }
        score += isW ? (PVAL[ap] + pst) : -(PVAL[ap] + pst);
    }
    return b.whiteTurn ? score : -score;
}

// ─────────────────────────────────────────────────────────────────────────────
//  Transposition Table
// ─────────────────────────────────────────────────────────────────────────────
static const int TT_SIZE = 1 << 20;  // 1 048 576 entries (~24 MB)

enum TTFlag : uint8_t { TT_EXACT = 0, TT_LOWER = 1, TT_UPPER = 2 };

struct TTEntry {
    uint64_t hash     = 0;
    int32_t  score    = 0;
    int16_t  depth    = -1;
    TTFlag   flag     = TT_EXACT;
    uint16_t bestMove = 0;   // encoded as (fromSq<<6)|toSq, 0 = none
};

static TTEntry TT[TT_SIZE];

// Encode a move into 12 bits so we can store it cheaply in the TT.
// Encoding 0 is reserved for "no move" — since sq=0→0 is a1→a1 (illegal).
static inline uint16_t encodeMove(const Move& m) {
    return (uint16_t)(((m.fromRow*8 + m.fromCol) << 6) | (m.toRow*8 + m.toCol));
}

// ─────────────────────────────────────────────────────────────────────────────
//  Move Ordering Data
// ─────────────────────────────────────────────────────────────────────────────
static const int MAX_PLY = 64;

static Move killers[2][MAX_PLY];   // 2 killer moves per ply
static int  history[2][64][64];    // [side_to_move][fromSq][toSq]

static void clearSearchTables() {
    for (int p = 0; p < MAX_PLY; p++) {
        killers[0][p] = Move();
        killers[1][p] = Move();
    }
    std::memset(history, 0, sizeof(history));
}

// Assign an ordering score to every move.
// Priority: TT move > captures (MVV-LVA) > promotions > killers > history
static void sortMoves(Board& b, std::vector<Move>& moves,
                      uint16_t ttMove, int ply) {
    for (Move& m : moves) {
        uint16_t enc = encodeMove(m);
        if (enc != 0 && enc == ttMove) {
            m.score = 2'000'000;
        } else if (m.capturedPiece != 0 || m.isEnPassant) {
            int victim   = m.isEnPassant ? 100 : PVAL[abs(m.capturedPiece)];
            int attacker = PVAL[abs(b.grid[m.fromRow][m.fromCol])];
            m.score = 1'000'000 + 10 * victim - attacker;
        } else if (m.promotionPiece != 0) {
            m.score = 900'000 + PVAL[abs(m.promotionPiece)];
        } else if (ply < MAX_PLY && enc != 0 && enc == encodeMove(killers[0][ply])) {
            m.score = 800'000;
        } else if (ply < MAX_PLY && enc != 0 && enc == encodeMove(killers[1][ply])) {
            m.score = 700'000;
        } else {
            int side = b.whiteTurn ? 0 : 1;
            int from = m.fromRow*8 + m.fromCol;
            int to   = m.toRow*8  + m.toCol;
            m.score  = history[side][from][to];
        }
    }
    std::sort(moves.begin(), moves.end(),
              [](const Move& a, const Move& b) { return a.score > b.score; });
}

// ─────────────────────────────────────────────────────────────────────────────
//  Chess AI
// ─────────────────────────────────────────────────────────────────────────────
class ChessAI {
public:
    MoveGenerator gen;
    int       maxDepth;
    long long timeLimitMs;
    int       nodesVisited;

    void setEasy()   { maxDepth = 3; timeLimitMs =  500; }
    void setMedium() { maxDepth = 5; timeLimitMs = 2000; }
    void setHard()   { maxDepth = 7; timeLimitMs = 5000; }

    ChessAI() { setMedium(); }

    // ── Time management ──────────────────────────────────────────────────────

    std::chrono::steady_clock::time_point searchStart;
    bool stopSearch = false;

    bool outOfTime() {
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                      std::chrono::steady_clock::now() - searchStart).count();
        return ms >= timeLimitMs;
    }

    // ── Root search with iterative deepening ─────────────────────────────────
    //
    //  FIX: the old code mixed negamax and minimax conventions.
    //  In negamax every score is from the CURRENT PLAYER'S perspective.
    //  After we make a move and call negamax(), the score is from the
    //  OPPONENT's perspective, so we negate it. We always maximise.
    //
    Move getBestMove(Board& board) {
        nodesVisited = 0;
        searchStart  = std::chrono::steady_clock::now();
        stopSearch   = false;
        clearSearchTables();

        auto legal = gen.generateLegalMoves(board);
        if (legal.empty()) return Move();

        const int INF = 1'000'000;
        int bestIdx   = 0;

        for (int depth = 1; depth <= maxDepth; depth++) {
            // Seed move order from TT at the root position
            TTEntry& tte  = TT[board.hash % TT_SIZE];
            uint16_t ttMv = (tte.hash == board.hash) ? tte.bestMove : 0;
            sortMoves(board, legal, ttMv, 0);

            int  iterBest = -INF;
            int  iterIdx  = 0;
            int  alpha    = -INF;
            bool complete = true;

            for (int i = 0; i < (int)legal.size(); i++) {
                if (stopSearch) { complete = false; break; }
                Move m = legal[i];
                gen.makeMove(board, m);
                // Negate because negamax returns opponent's score
                int score = -negamax(board, depth-1, -INF, -alpha, /*nullOk=*/true, /*ply=*/1);
                gen.undoMove(board, m);
                if (stopSearch) { complete = false; break; }

                if (score > iterBest) {
                    iterBest = score;
                    iterIdx  = i;
                }
                if (score > alpha) alpha = score;   // tighten window
            }

            if (complete) bestIdx = iterIdx;
            if (stopSearch || outOfTime()) break;
        }
        return legal[bestIdx];
    }

    // ── Negamax with alpha-beta, TT, killers, null-move, check extension ─────

    int negamax(Board& board, int depth, int alpha, int beta,
                bool nullOk, int ply) {
        nodesVisited++;
        if ((nodesVisited & 4095) == 0 && outOfTime()) stopSearch = true;
        if (stopSearch) return 0;

        // ── TT probe ──
        const uint64_t h = board.hash;
        TTEntry& tte     = TT[h % TT_SIZE];
        uint16_t ttMove  = 0;
        if (tte.hash == h && tte.depth >= depth) {
            ttMove = tte.bestMove;
            if      (tte.flag == TT_EXACT)                       return tte.score;
            else if (tte.flag == TT_LOWER && tte.score >= beta)  return tte.score;
            else if (tte.flag == TT_UPPER && tte.score <= alpha) return tte.score;
        } else if (tte.hash == h) {
            ttMove = tte.bestMove;   // TT has a best move hint even if depth too shallow
        }

        // ── Check detection & extension ──
        bool inCheck = gen.isInCheck(board, board.whiteTurn);
        if (inCheck) depth++;   // extend one ply when in check

        if (depth == 0) return quiesce(board, alpha, beta, ply);

        // ── Terminal detection ──
        auto moves = gen.generateLegalMoves(board);
        if (moves.empty())
            return inCheck ? (-100'000 + ply) : 0;   // checkmate / stalemate

        // ── Null-move pruning ─────────────────────────────────────────────────
        //  Skip if: in check, very shallow depth, or caller already passed null.
        //  R = 2 reduction (use R=3 if depth >= 6 for an adaptive version).
        const int R = (depth >= 6) ? 3 : 2;
        if (nullOk && !inCheck && depth >= R + 2) {
            // Make null move: just flip side and clear EP
            int savedEPRow = board.enPassantRow;
            int savedEPCol = board.enPassantCol;
            if (savedEPCol >= 0)
                board.hash ^= Zobrist::EP_FILE[savedEPCol];
            board.enPassantRow = board.enPassantCol = -1;
            board.whiteTurn    = !board.whiteTurn;
            board.hash        ^= Zobrist::SIDE;

            int nullScore = -negamax(board, depth-R-1, -beta, -beta+1,
                                     /*nullOk=*/false, ply+1);

            // Restore null move
            board.whiteTurn    = !board.whiteTurn;
            board.hash        ^= Zobrist::SIDE;
            board.enPassantRow = savedEPRow;
            board.enPassantCol = savedEPCol;
            if (savedEPCol >= 0)
                board.hash ^= Zobrist::EP_FILE[savedEPCol];

            if (nullScore >= beta) return beta;
        }

        // ── Move ordering ──
        sortMoves(board, moves, ttMove, ply);

        int      best        = -1'000'000;
        int      origAlpha   = alpha;
        uint16_t bestMoveEnc = 0;

        for (int i = 0; i < (int)moves.size(); i++) {
            if (stopSearch) break;
            Move m = moves[i];
            gen.makeMove(board, m);
            int score = -negamax(board, depth-1, -beta, -alpha,
                                 /*nullOk=*/true, ply+1);
            gen.undoMove(board, m);

            if (score > best) {
                best        = score;
                bestMoveEnc = encodeMove(m);
            }
            if (best > alpha) alpha = best;
            if (alpha >= beta) {
                // Beta cutoff: update killer moves and history for quiet moves
                if (m.capturedPiece == 0 && !m.isEnPassant && ply < MAX_PLY) {
                    killers[1][ply] = killers[0][ply];
                    killers[0][ply] = m;
                    // snap.whiteTurn is the side that MADE this move
                    int side = m.snap.whiteTurn ? 0 : 1;
                    int from = m.fromRow*8 + m.fromCol;
                    int to   = m.toRow*8  + m.toCol;
                    history[side][from][to] += depth * depth;
                }
                break;
            }
        }

        // ── Store in TT (skip if search was cut short) ──
        if (!stopSearch) {
            tte.hash  = h;
            tte.depth = (int16_t)depth;
            tte.score = best;
            tte.bestMove = bestMoveEnc;
            if      (best <= origAlpha) tte.flag = TT_UPPER;
            else if (best >= beta)      tte.flag = TT_LOWER;
            else                        tte.flag = TT_EXACT;
        }

        return best;
    }

    // ── Quiescence search ─────────────────────────────────────────────────────
    //  FIX: now also considers promotions (they are tactically decisive).

    int quiesce(Board& board, int alpha, int beta, int ply) {
        nodesVisited++;

        int sp = evalBoard(board);
        if (sp >= beta) return beta;
        if (sp > alpha) alpha = sp;

        // Collect and score tactical moves (captures, EP, promotions)
        auto moves = gen.generateLegalMoves(board);
        for (Move& m : moves) {
            bool isTactical = (m.capturedPiece != 0)
                           || m.isEnPassant
                           || (m.promotionPiece != 0);
            if (!isTactical) { m.score = INT_MIN; continue; }

            int victim   = m.isEnPassant  ? 100
                         : m.capturedPiece ? PVAL[abs(m.capturedPiece)] : 0;
            int attacker = PVAL[abs(board.grid[m.fromRow][m.fromCol])];
            m.score = 10 * victim - attacker
                    + (m.promotionPiece ? PVAL[abs(m.promotionPiece)] : 0);
        }
        std::sort(moves.begin(), moves.end(),
                  [](const Move& a, const Move& b){ return a.score > b.score; });

        for (Move& m : moves) {
            if (m.score == INT_MIN) continue;   // non-tactical, skip
            Move mc = m;
            gen.makeMove(board, mc);
            int score = -quiesce(board, -beta, -alpha, ply+1);
            gen.undoMove(board, mc);
            if (score >= beta) return beta;
            if (score > alpha) alpha = score;
        }
        return alpha;
    }
};