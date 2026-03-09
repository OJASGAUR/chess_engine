#pragma once
#include <cstdint>
#include <random>

// ─────────────────────────────────────────────────────────────────────────────
//  Zobrist hashing tables
//  Pieces are mapped as idx = piece + 6  (range: -6..6  →  0..12, 6 = empty)
// ─────────────────────────────────────────────────────────────────────────────
namespace Zobrist {

    static uint64_t PIECE[13][8][8];   // [piece+6][row][col]
    static uint64_t SIDE;              // XOR when it is black's turn
    static uint64_t CASTLE[4];        // [0]=WK  [1]=WQ  [2]=BK  [3]=BQ
    static uint64_t EP_FILE[8];       // en-passant file (col 0-7)
    static bool     initialized = false;

    static void init() {
        if (initialized) return;
        initialized = true;
        std::mt19937_64 rng(0xDEADBEEFCAFEBABEULL);
        for (int p = 0; p < 13; p++)
            for (int r = 0; r < 8; r++)
                for (int c = 0; c < 8; c++)
                    PIECE[p][r][c] = rng();
        SIDE = rng();
        for (auto& x : CASTLE)  x = rng();
        for (auto& x : EP_FILE) x = rng();
    }

    // Maps a piece value (-6..6) to table index (0..12)
    static inline int idx(int piece) { return piece + 6; }
}