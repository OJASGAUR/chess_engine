#pragma once
#include "board.h"
#include "moves.h"
#include "ai.h"
#include <iostream>
#include <sstream>
#include <string>

// ─────────────────────────────────────────────────────────────────────────────
//  UCI — Universal Chess Interface implementation
//
//  Supported commands:
//    uci          → identify engine
//    isready      → readyok
//    ucinewgame   → reset board
//    position startpos [moves ...]
//    position fen <fen> [moves ...]
//    go movetime <ms>
//    go depth <d>
//    go infinite   (responds after fixed depth 6)
//    stop
//    quit
// ─────────────────────────────────────────────────────────────────────────────

class UCI {
public:
    Board         board;
    MoveGenerator gen;
    ChessAI       ai;

    void run() {
        // Flush immediately — GUIs read line by line
        std::cout.setf(std::ios::unitbuf);
        std::string line;
        while (std::getline(std::cin, line)) {
            handleLine(line);
        }
    }

private:

    // ── Piece char → internal value ──────────────────────────────────────────
    int charToPiece(char c, bool white) {
        int v = 0;
        switch (tolower(c)) {
            case 'p': v = 1; break;
            case 'n': v = 2; break;
            case 'b': v = 3; break;
            case 'q': v = 4; break;
            case 'k': v = 5; break;
            case 'r': v = 6; break;
        }
        return white ? v : -v;
    }

    // ── Parse FEN string into board ───────────────────────────────────────────
    void parseFEN(const std::string& fen) {
        board.reset();
        // Clear grid first
        for (int r=0;r<8;r++) for (int c=0;c<8;c++) board.grid[r][c] = EMPTY;
        // Also clear the hash — we'll recompute from scratch
        board.hash = 0;

        std::istringstream ss(fen);
        std::string ranks, side, castle, ep;
        ss >> ranks >> side >> castle >> ep;

        // ── Piece placement ──
        int row = 0, col = 0;
        for (char ch : ranks) {
            if (ch == '/') { row++; col = 0; }
            else if (isdigit(ch)) { col += ch - '0'; }
            else {
                bool white = isupper(ch);
                int  p     = charToPiece(ch, white);
                board.grid[row][col] = p;
                board.hash ^= Zobrist::PIECE[Zobrist::idx(p)][row][col];
                col++;
            }
        }

        // ── Side to move ──
        board.whiteTurn = (side == "w");
        if (!board.whiteTurn) board.hash ^= Zobrist::SIDE;

        // ── Castling rights ──
        board.whiteCanCastleK = board.whiteCanCastleQ = false;
        board.blackCanCastleK = board.blackCanCastleQ = false;
        for (char ch : castle) {
            if (ch == 'K') { board.whiteCanCastleK = true; board.hash ^= Zobrist::CASTLE[0]; }
            if (ch == 'Q') { board.whiteCanCastleQ = true; board.hash ^= Zobrist::CASTLE[1]; }
            if (ch == 'k') { board.blackCanCastleK = true; board.hash ^= Zobrist::CASTLE[2]; }
            if (ch == 'q') { board.blackCanCastleQ = true; board.hash ^= Zobrist::CASTLE[3]; }
        }

        // ── En passant ──
        board.enPassantRow = board.enPassantCol = -1;
        if (ep != "-" && ep.size() >= 2) {
            board.enPassantCol = ep[0] - 'a';
            board.enPassantRow = 8 - (ep[1] - '0');
            board.hash ^= Zobrist::EP_FILE[board.enPassantCol];
        }
    }

    // ── Apply a UCI move string ("e2e4", "e7e8q") ───────────────────────────
    bool applyUCIMove(const std::string& mv) {
        if (mv.size() < 4) return false;
        int fc = mv[0]-'a', fr = 8-(mv[1]-'0');
        int tc = mv[2]-'a', tr = 8-(mv[3]-'0');
        char promoChar = (mv.size() >= 5) ? mv[4] : 0;

        auto legal = gen.generateLegalMoves(board);
        for (Move& m : legal) {
            if (m.fromRow != fr || m.fromCol != fc) continue;
            if (m.toRow   != tr || m.toCol   != tc) continue;
            // Match promotion piece if specified
            if (promoChar) {
                int expected = charToPiece(promoChar, board.whiteTurn);
                if (m.promotionPiece != 0 && abs(m.promotionPiece) != abs(expected))
                    continue;
                if (m.promotionPiece != 0)
                    m.promotionPiece = expected;
            } else if (m.promotionPiece != 0) {
                // Default: promote to queen
                m.promotionPiece = board.whiteTurn ? W_QUEEN : B_QUEEN;
            }
            gen.makeMove(board, m);
            return true;
        }
        return false;
    }

    // ── UCI move string from Move struct ─────────────────────────────────────
    std::string moveToUCI(const Move& m) {
        std::string s;
        s += (char)('a' + m.fromCol);
        s += (char)('0' + 8 - m.fromRow);
        s += (char)('a' + m.toCol);
        s += (char)('0' + 8 - m.toRow);
        if (m.promotionPiece != 0) {
            switch (abs(m.promotionPiece)) {
                case 4: s += 'q'; break;
                case 6: s += 'r'; break;
                case 3: s += 'b'; break;
                case 2: s += 'n'; break;
            }
        }
        return s;
    }

    // ── Command dispatcher ────────────────────────────────────────────────────
    void handleLine(const std::string& line) {
        std::istringstream ss(line);
        std::string cmd;
        ss >> cmd;

        if (cmd == "uci") {
            std::cout << "id name ChessEngine v3\n";
            std::cout << "id author You\n";
            std::cout << "option name Skill Level type spin default 2 min 1 max 3\n";
            std::cout << "uciok\n";

        } else if (cmd == "isready") {
            std::cout << "readyok\n";

        } else if (cmd == "ucinewgame") {
            board.reset();

        } else if (cmd == "setoption") {
            // setoption name Skill Level value <n>
            std::string tok;
            while (ss >> tok) {
                if (tok == "value") {
                    int v; ss >> v;
                    if      (v == 1) ai.setEasy();
                    else if (v == 3) ai.setHard();
                    else             ai.setMedium();
                }
            }

        } else if (cmd == "position") {
            std::string type;
            ss >> type;
            if (type == "startpos") {
                board.reset();
            } else if (type == "fen") {
                // Read the 6 FEN fields
                std::string fenParts[6];
                int i = 0;
                std::string tok;
                while (i < 6 && ss >> tok && tok != "moves") {
                    if (i > 0) fenParts[0] += " ";
                    fenParts[0] += tok;
                    // Actually just collect full FEN until "moves"
                    i++;
                }
                // Re-read properly: collect until "moves" keyword
                // Reset and reparse the line
                std::string fenStr;
                std::istringstream reparse(line);
                std::string w;
                reparse >> w; // "position"
                reparse >> w; // "fen"
                while (reparse >> w && w != "moves") fenStr += w + " ";
                if (!fenStr.empty() && fenStr.back() == ' ') fenStr.pop_back();
                parseFEN(fenStr);
                if (w == "moves") {
                    while (reparse >> w) applyUCIMove(w);
                }
                return;
            }
            // Apply move list (for startpos)
            std::string tok;
            ss >> tok; // should be "moves" or EOF
            if (tok == "moves") {
                while (ss >> tok) applyUCIMove(tok);
            }

        } else if (cmd == "go") {
            std::string tok;
            long long moveTime = 1000;
            int       depth    = ai.maxDepth;
            bool      infinite = false;

            while (ss >> tok) {
                if (tok == "movetime") { ss >> moveTime; }
                else if (tok == "depth") { ss >> depth; }
                else if (tok == "infinite") { infinite = true; }
                else if (tok == "wtime" || tok == "btime") {
                    long long t; ss >> t;
                    // Simple time management: use 1/30th of remaining time
                    if ((tok == "wtime") == board.whiteTurn)
                        moveTime = std::max(100LL, t / 30);
                }
            }

            if (infinite) { depth = 7; moveTime = 30000; }

            // Apply depth + time to AI
            ai.maxDepth    = depth;
            ai.timeLimitMs = moveTime;

            Move best = ai.getBestMove(board);
            auto legal = gen.generateLegalMoves(board);

            // Output info line
            std::cout << "info depth " << depth
                      << " nodes " << ai.nodesVisited
                      << " score cp 0\n";

            if (!legal.empty() && best.fromRow >= 0)
                std::cout << "bestmove " << moveToUCI(best) << "\n";
            else
                std::cout << "bestmove 0000\n";

        } else if (cmd == "stop") {
            // Nothing to do (search is synchronous)
        } else if (cmd == "quit") {
            exit(0);
        }
    }
};