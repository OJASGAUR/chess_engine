#pragma once
#include "zobrist.h"
#include <iostream>
#include <vector>
#include <string>

const int EMPTY    = 0;
const int W_PAWN   = 1, W_KNIGHT = 2, W_BISHOP = 3, W_ROOK = 6, W_QUEEN = 4, W_KING = 5;
const int B_PAWN   =-1, B_KNIGHT =-2, B_BISHOP =-3, B_ROOK =-6, B_QUEEN =-4, B_KING =-5;

// ─────────────────────────────────────────────────────────────────────────────
//  STATE SNAPSHOT — saved before every move so we can perfectly restore on undo
//  Now includes the Zobrist hash so we never need to recompute it.
// ─────────────────────────────────────────────────────────────────────────────
struct StateSnapshot {
    bool     whiteCanCastleK, whiteCanCastleQ;
    bool     blackCanCastleK, blackCanCastleQ;
    int      enPassantRow,    enPassantCol;
    bool     whiteTurn;
    uint64_t hash;   // ← full hash saved for O(1) undo
};

// ─────────────────────────────────────────────────────────────────────────────
//  MOVE STRUCT
// ─────────────────────────────────────────────────────────────────────────────
struct Move {
    int  fromRow, fromCol;
    int  toRow,   toCol;
    int  capturedPiece;
    int  promotionPiece;
    bool isCastle;
    bool isEnPassant;
    StateSnapshot snap;
    int  score = 0;

    Move(int fr=0, int fc=0, int tr=0, int tc=0,
         int cap=0, int promo=0, bool castle=false, bool ep=false)
        : fromRow(fr), fromCol(fc), toRow(tr), toCol(tc),
          capturedPiece(cap), promotionPiece(promo),
          isCastle(castle), isEnPassant(ep) {}
};

// ─────────────────────────────────────────────────────────────────────────────
//  BOARD
// ─────────────────────────────────────────────────────────────────────────────
class Board {
public:
    int      grid[8][8];
    bool     whiteTurn;
    bool     whiteCanCastleK, whiteCanCastleQ;
    bool     blackCanCastleK, blackCanCastleQ;
    int      enPassantRow, enPassantCol;
    uint64_t hash;   // ← Zobrist hash, incrementally maintained by makeMove/undoMove

    std::vector<Move> moveHistory;

    Board() { Zobrist::init(); reset(); }

    void reset() {
        for (int r=0;r<8;r++) for (int c=0;c<8;c++) grid[r][c]=EMPTY;

        grid[7][0]=W_ROOK; grid[7][1]=W_KNIGHT; grid[7][2]=W_BISHOP;
        grid[7][3]=W_QUEEN; grid[7][4]=W_KING;
        grid[7][5]=W_BISHOP; grid[7][6]=W_KNIGHT; grid[7][7]=W_ROOK;
        for (int c=0;c<8;c++) grid[6][c]=W_PAWN;

        grid[0][0]=B_ROOK; grid[0][1]=B_KNIGHT; grid[0][2]=B_BISHOP;
        grid[0][3]=B_QUEEN; grid[0][4]=B_KING;
        grid[0][5]=B_BISHOP; grid[0][6]=B_KNIGHT; grid[0][7]=B_ROOK;
        for (int c=0;c<8;c++) grid[1][c]=B_PAWN;

        whiteTurn = true;
        whiteCanCastleK = whiteCanCastleQ = true;
        blackCanCastleK = blackCanCastleQ = true;
        enPassantRow = enPassantCol = -1;
        moveHistory.clear();

        // ── Compute initial Zobrist hash from scratch ──
        hash = 0;
        for (int r=0;r<8;r++)
            for (int c=0;c<8;c++)
                if (grid[r][c] != EMPTY)
                    hash ^= Zobrist::PIECE[Zobrist::idx(grid[r][c])][r][c];
        // White to move: we define "no XOR" for white, XOR SIDE for black
        // All castling rights start true
        hash ^= Zobrist::CASTLE[0]; // WK
        hash ^= Zobrist::CASTLE[1]; // WQ
        hash ^= Zobrist::CASTLE[2]; // BK
        hash ^= Zobrist::CASTLE[3]; // BQ
        // No en passant initially
    }

    StateSnapshot takeSnapshot() const {
        return { whiteCanCastleK, whiteCanCastleQ,
                 blackCanCastleK, blackCanCastleQ,
                 enPassantRow, enPassantCol, whiteTurn, hash };
    }

    void restoreSnapshot(const StateSnapshot& s) {
        whiteCanCastleK = s.whiteCanCastleK; whiteCanCastleQ = s.whiteCanCastleQ;
        blackCanCastleK = s.blackCanCastleK; blackCanCastleQ = s.blackCanCastleQ;
        enPassantRow    = s.enPassantRow;    enPassantCol    = s.enPassantCol;
        whiteTurn       = s.whiteTurn;
        hash            = s.hash;            // ← O(1) hash restoration
    }

    void print() const {
        std::cout << "\n    a   b   c   d   e   f   g   h\n";
        std::cout << "  +---+---+---+---+---+---+---+---+\n";
        for (int r=0;r<8;r++) {
            std::cout << (8-r) << " |";
            for (int c=0;c<8;c++) std::cout << " " << pieceChar(grid[r][c]) << " |";
            std::cout << " " << (8-r) << "\n";
            std::cout << "  +---+---+---+---+---+---+---+---+\n";
        }
        std::cout << "    a   b   c   d   e   f   g   h\n\n";
        std::cout << (whiteTurn ? "  White to move\n" : "  Black to move\n");
    }

    char pieceChar(int p) const {
        switch (p) {
            case W_PAWN:   return 'P'; case W_KNIGHT: return 'N';
            case W_BISHOP: return 'B'; case W_ROOK:   return 'R';
            case W_QUEEN:  return 'Q'; case W_KING:   return 'K';
            case B_PAWN:   return 'p'; case B_KNIGHT: return 'n';
            case B_BISHOP: return 'b'; case B_ROOK:   return 'r';
            case B_QUEEN:  return 'q'; case B_KING:   return 'k';
            default:       return '.';
        }
    }
};