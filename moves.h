#pragma once
#include "board.h"
#include <vector>

class MoveGenerator {
public:

    // ── Public: make / undo ──────────────────────────────────────────────────

    void makeMove(Board& b, Move& m) {
        m.snap = b.takeSnapshot();      // saves ALL state including hash
        b.moveHistory.push_back(m);

        int piece = b.grid[m.fromRow][m.fromCol];

        // ── Hash: remove old castle rights ──
        if (b.whiteCanCastleK) b.hash ^= Zobrist::CASTLE[0];
        if (b.whiteCanCastleQ) b.hash ^= Zobrist::CASTLE[1];
        if (b.blackCanCastleK) b.hash ^= Zobrist::CASTLE[2];
        if (b.blackCanCastleQ) b.hash ^= Zobrist::CASTLE[3];

        // ── Hash: remove old en-passant contribution ──
        if (b.enPassantCol >= 0)
            b.hash ^= Zobrist::EP_FILE[b.enPassantCol];

        // ── Hash: remove piece from source square ──
        b.hash ^= Zobrist::PIECE[Zobrist::idx(piece)][m.fromRow][m.fromCol];

        // ── En passant capture: remove the captured pawn ──
        if (m.isEnPassant) {
            int capPawn = b.whiteTurn ? B_PAWN : W_PAWN;
            b.hash ^= Zobrist::PIECE[Zobrist::idx(capPawn)][m.fromRow][m.toCol];
            b.grid[m.fromRow][m.toCol] = EMPTY;
        }

        // ── Castling: move the rook ──
        if (m.isCastle) {
            if (m.toCol == 6) {                              // kingside
                int rook = b.grid[m.fromRow][7];
                b.hash ^= Zobrist::PIECE[Zobrist::idx(rook)][m.fromRow][7];
                b.hash ^= Zobrist::PIECE[Zobrist::idx(rook)][m.fromRow][5];
                b.grid[m.fromRow][5] = rook;
                b.grid[m.fromRow][7] = EMPTY;
            } else {                                         // queenside
                int rook = b.grid[m.fromRow][0];
                b.hash ^= Zobrist::PIECE[Zobrist::idx(rook)][m.fromRow][0];
                b.hash ^= Zobrist::PIECE[Zobrist::idx(rook)][m.fromRow][3];
                b.grid[m.fromRow][3] = rook;
                b.grid[m.fromRow][0] = EMPTY;
            }
        }

        // ── Remove captured piece from hash ──
        if (m.capturedPiece != 0)
            b.hash ^= Zobrist::PIECE[Zobrist::idx(m.capturedPiece)][m.toRow][m.toCol];

        // ── Promotion: swap pawn for promoted piece ──
        if (m.promotionPiece != 0) piece = m.promotionPiece;

        // ── Place piece on destination ──
        b.hash ^= Zobrist::PIECE[Zobrist::idx(piece)][m.toRow][m.toCol];
        b.grid[m.toRow][m.toCol]     = piece;
        b.grid[m.fromRow][m.fromCol] = EMPTY;

        // ── Update castling rights ──
        if (piece == W_KING) { b.whiteCanCastleK = b.whiteCanCastleQ = false; }
        if (piece == B_KING) { b.blackCanCastleK = b.blackCanCastleQ = false; }
        if (m.fromRow==7 && m.fromCol==0) b.whiteCanCastleQ = false;
        if (m.fromRow==7 && m.fromCol==7) b.whiteCanCastleK = false;
        if (m.fromRow==0 && m.fromCol==0) b.blackCanCastleQ = false;
        if (m.fromRow==0 && m.fromCol==7) b.blackCanCastleK = false;
        // Revoke if a rook is captured on its home square
        if (m.toRow==7 && m.toCol==7) b.whiteCanCastleK = false;
        if (m.toRow==7 && m.toCol==0) b.whiteCanCastleQ = false;
        if (m.toRow==0 && m.toCol==7) b.blackCanCastleK = false;
        if (m.toRow==0 && m.toCol==0) b.blackCanCastleQ = false;

        // ── Hash: add new castle rights ──
        if (b.whiteCanCastleK) b.hash ^= Zobrist::CASTLE[0];
        if (b.whiteCanCastleQ) b.hash ^= Zobrist::CASTLE[1];
        if (b.blackCanCastleK) b.hash ^= Zobrist::CASTLE[2];
        if (b.blackCanCastleQ) b.hash ^= Zobrist::CASTLE[3];

        // ── Update en-passant target ──
        b.enPassantRow = b.enPassantCol = -1;
        if (abs(piece) == 1 && abs(m.toRow - m.fromRow) == 2) {
            b.enPassantRow = (m.fromRow + m.toRow) / 2;
            b.enPassantCol = m.fromCol;
            b.hash ^= Zobrist::EP_FILE[b.enPassantCol];
        }

        // ── Flip side to move ──
        b.whiteTurn = !b.whiteTurn;
        b.hash ^= Zobrist::SIDE;
    }

    void undoMove(Board& b, Move& m) {
        // Recover the piece that is currently on the destination square
        int piece = b.grid[m.toRow][m.toCol];

        // Undo promotion: restore the pawn (use snap.whiteTurn = side that moved)
        if (m.promotionPiece != 0)
            piece = m.snap.whiteTurn ? W_PAWN : B_PAWN;

        b.grid[m.fromRow][m.fromCol] = piece;
        b.grid[m.toRow][m.toCol]     = m.capturedPiece;

        // Undo en passant: restore the captured pawn
        if (m.isEnPassant) {
            int capPawn = m.snap.whiteTurn ? B_PAWN : W_PAWN;
            b.grid[m.fromRow][m.toCol] = capPawn;
            b.grid[m.toRow][m.toCol]   = EMPTY;
        }

        // Undo castling: put the rook back
        if (m.isCastle) {
            if (m.toCol == 6) {
                b.grid[m.fromRow][7] = b.grid[m.fromRow][5];
                b.grid[m.fromRow][5] = EMPTY;
            } else {
                b.grid[m.fromRow][0] = b.grid[m.fromRow][3];
                b.grid[m.fromRow][3] = EMPTY;
            }
        }

        // Restore ALL flags AND hash in one call — O(1), perfectly correct
        b.restoreSnapshot(m.snap);
        b.moveHistory.pop_back();
    }

    // ── Check detection (no board mutation) ─────────────────────────────────

    bool isInCheck(Board& b, bool whiteKing) {
        int kingVal = whiteKing ? W_KING : B_KING;
        int kr=-1, kc=-1;
        for (int r=0;r<8;r++) for (int c=0;c<8;c++)
            if (b.grid[r][c] == kingVal) { kr=r; kc=c; }
        if (kr == -1) return false;

        // Pawn attacks
        int pDir  = whiteKing ? -1 : 1;
        int ePawn = whiteKing ? B_PAWN : W_PAWN;
        for (int dc : {-1, 1}) {
            int nr=kr+pDir, nc=kc+dc;
            if (inB(nr,nc) && b.grid[nr][nc] == ePawn) return true;
        }

        // Knight attacks
        int eKnight = whiteKing ? B_KNIGHT : W_KNIGHT;
        int kj[8][2]={{-2,-1},{-2,1},{-1,-2},{-1,2},{2,-1},{2,1},{1,-2},{1,2}};
        for (auto& j : kj) {
            int nr=kr+j[0], nc=kc+j[1];
            if (inB(nr,nc) && b.grid[nr][nc] == eKnight) return true;
        }

        // Diagonal — bishop + queen
        int eBishop = whiteKing ? B_BISHOP : W_BISHOP;
        int eQueen  = whiteKing ? B_QUEEN  : W_QUEEN;
        int eRook   = whiteKing ? B_ROOK   : W_ROOK;
        int dd[4][2] = {{-1,-1},{-1,1},{1,-1},{1,1}};
        for (auto& d : dd) {
            int nr=kr+d[0], nc=kc+d[1];
            while (inB(nr,nc)) {
                int p = b.grid[nr][nc];
                if (p != EMPTY) { if (p==eBishop||p==eQueen) return true; break; }
                nr+=d[0]; nc+=d[1];
            }
        }

        // Straight — rook + queen
        int sd[4][2] = {{-1,0},{1,0},{0,-1},{0,1}};
        for (auto& d : sd) {
            int nr=kr+d[0], nc=kc+d[1];
            while (inB(nr,nc)) {
                int p = b.grid[nr][nc];
                if (p != EMPTY) { if (p==eRook||p==eQueen) return true; break; }
                nr+=d[0]; nc+=d[1];
            }
        }

        // King adjacency
        int eKing = whiteKing ? B_KING : W_KING;
        for (int dr=-1;dr<=1;dr++) for (int dc=-1;dc<=1;dc++) {
            if (!dr && !dc) continue;
            int nr=kr+dr, nc=kc+dc;
            if (inB(nr,nc) && b.grid[nr][nc] == eKing) return true;
        }
        return false;
    }

    // ── Legal move generation ────────────────────────────────────────────────

    std::vector<Move> generateLegalMoves(Board& b) {
        std::vector<Move> pseudo = genPseudo(b);
        pseudo.reserve(64);
        std::vector<Move> legal;
        legal.reserve(pseudo.size());
        for (Move& m : pseudo) {
            makeMove(b, m);
            if (!isInCheck(b, !b.whiteTurn))
                legal.push_back(m);
            undoMove(b, m);
        }
        return legal;
    }

private:

    bool inB(int r, int c) { return r>=0 && r<8 && c>=0 && c<8; }

    bool canGo(Board& b, int r, int c, bool weWhite) {
        if (!inB(r,c)) return false;
        int t = b.grid[r][c];
        return t == EMPTY || (t>0) != weWhite;
    }

    // ── Pseudo-legal generation ──────────────────────────────────────────────

    std::vector<Move> genPseudo(Board& b) {
        std::vector<Move> mv;
        mv.reserve(64);
        for (int r=0;r<8;r++) for (int c=0;c<8;c++) {
            int p = b.grid[r][c];
            if (p == EMPTY) continue;
            bool isW = (p > 0);
            if (isW != b.whiteTurn) continue;
            int ap = abs(p);
            if (ap==1) genPawn  (b, r, c, mv);
            if (ap==2) genKnight(b, r, c, mv);
            if (ap==3) genSlide (b, r, c, mv, true,  false);
            if (ap==6) genSlide (b, r, c, mv, false, true);
            if (ap==4) genSlide (b, r, c, mv, true,  true);
            if (ap==5) genKing  (b, r, c, mv);
        }
        return mv;
    }

    // ── Pawn ─────────────────────────────────────────────────────────────────

    void genPawn(Board& b, int r, int c, std::vector<Move>& mv) {
        bool isW  = (b.grid[r][c] > 0);
        int  dir  = isW ? -1 : 1;
        int  start= isW ?  6 :  1;
        int  promo= isW ?  0 :  7;

        int nr = r + dir;
        if (inB(nr,c) && b.grid[nr][c] == EMPTY) {
            addPawn(b, r, c, nr, c, 0, false, mv, isW, promo);
            if (r == start && b.grid[r+2*dir][c] == EMPTY)
                mv.push_back(Move(r, c, r+2*dir, c));
        }

        for (int dc : {-1, 1}) {
            int nc = c + dc; nr = r + dir;
            if (!inB(nr, nc)) continue;
            int t = b.grid[nr][nc];
            if (t != EMPTY && (t>0) != isW)
                addPawn(b, r, c, nr, nc, t, false, mv, isW, promo);
            if (nr == b.enPassantRow && nc == b.enPassantCol)
                mv.push_back(Move(r, c, nr, nc, 0, 0, false, true));
        }
    }

    void addPawn(Board& /*b*/, int fr, int fc, int tr, int tc,
                 int cap, bool ep, std::vector<Move>& mv, bool isW, int promoRow) {
        if (tr == promoRow) {
            for (int pp : {4, 6, 3, 2}) {   // Q, R, B, N
                int promo = isW ? pp : -pp;
                mv.push_back(Move(fr, fc, tr, tc, cap, promo, false, ep));
            }
        } else {
            mv.push_back(Move(fr, fc, tr, tc, cap, 0, false, ep));
        }
    }

    // ── Knight ───────────────────────────────────────────────────────────────

    void genKnight(Board& b, int r, int c, std::vector<Move>& mv) {
        bool isW = (b.grid[r][c] > 0);
        int j[8][2] = {{-2,-1},{-2,1},{-1,-2},{-1,2},{2,-1},{2,1},{1,-2},{1,2}};
        for (auto& jj : j) {
            int nr=r+jj[0], nc=c+jj[1];
            if (canGo(b, nr, nc, isW))
                mv.push_back(Move(r, c, nr, nc, b.grid[nr][nc]));
        }
    }

    // ── Sliding pieces (Bishop / Rook / Queen) ───────────────────────────────

    void genSlide(Board& b, int r, int c, std::vector<Move>& mv,
                  bool diag, bool straight) {
        bool isW = (b.grid[r][c] > 0);
        int dirs[8][2] = {{-1,-1},{-1,1},{1,-1},{1,1},{-1,0},{1,0},{0,-1},{0,1}};
        int s = (!diag &&  straight) ? 4 : 0;
        int e = ( diag && !straight) ? 4 : 8;
        for (int d=s; d<e; d++) {
            int nr=r+dirs[d][0], nc=c+dirs[d][1];
            while (inB(nr, nc)) {
                int t = b.grid[nr][nc];
                if (t == EMPTY) {
                    mv.push_back(Move(r, c, nr, nc));
                } else {
                    if ((t>0) != isW) mv.push_back(Move(r, c, nr, nc, t));
                    break;
                }
                nr += dirs[d][0]; nc += dirs[d][1];
            }
        }
    }

    // ── King ─────────────────────────────────────────────────────────────────

    void genKing(Board& b, int r, int c, std::vector<Move>& mv) {
        bool isW = (b.grid[r][c] > 0);
        for (int dr=-1;dr<=1;dr++) for (int dc=-1;dc<=1;dc++) {
            if (!dr && !dc) continue;
            int nr=r+dr, nc=c+dc;
            if (canGo(b, nr, nc, isW))
                mv.push_back(Move(r, c, nr, nc, b.grid[nr][nc]));
        }

        // Castling — king must not be in check, path clear and unattacked
        if (isW && r==7 && c==4 && !isInCheck(b, true)) {
            if (b.whiteCanCastleK
                && b.grid[7][5]==EMPTY && b.grid[7][6]==EMPTY
                && !sqAttacked(b, 7, 5, true) && !sqAttacked(b, 7, 6, true))
                mv.push_back(Move(7, 4, 7, 6, 0, 0, true));
            if (b.whiteCanCastleQ
                && b.grid[7][3]==EMPTY && b.grid[7][2]==EMPTY && b.grid[7][1]==EMPTY
                && !sqAttacked(b, 7, 3, true) && !sqAttacked(b, 7, 2, true))
                mv.push_back(Move(7, 4, 7, 2, 0, 0, true));
        }
        if (!isW && r==0 && c==4 && !isInCheck(b, false)) {
            if (b.blackCanCastleK
                && b.grid[0][5]==EMPTY && b.grid[0][6]==EMPTY
                && !sqAttacked(b, 0, 5, false) && !sqAttacked(b, 0, 6, false))
                mv.push_back(Move(0, 4, 0, 6, 0, 0, true));
            if (b.blackCanCastleQ
                && b.grid[0][3]==EMPTY && b.grid[0][2]==EMPTY && b.grid[0][1]==EMPTY
                && !sqAttacked(b, 0, 3, false) && !sqAttacked(b, 0, 2, false))
                mv.push_back(Move(0, 4, 0, 2, 0, 0, true));
        }
    }

    // Is square (r,c) attacked by the enemy of 'weAreWhite'?
    bool sqAttacked(Board& b, int r, int c, bool weAreWhite) {
        int saved = b.grid[r][c];
        b.grid[r][c] = weAreWhite ? W_KING : B_KING;
        bool attacked = isInCheck(b, weAreWhite);
        b.grid[r][c] = saved;
        return attacked;
    }
};