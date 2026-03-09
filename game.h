#pragma once
#include "board.h"
#include "moves.h"
#include "ai.h"
#include <string>
#include <iostream>
#include <algorithm>
#include <chrono>   // FIX: was missing, caused implicit reliance on ai.h's include

enum class GameStatus { PLAYING, CHECKMATE, STALEMATE };

class Game {
public:
    Board         board;
    MoveGenerator gen;
    ChessAI       ai;
    bool          humanIsWhite;  // true = human White, false = human Black

    Game() : humanIsWhite(true) {}

    // ── Color selection ──────────────────────────────────────────────────────

    void chooseColor() {
        std::cout << "\n  Play as:\n";
        std::cout << "    1  White  (you move first)\n";
        std::cout << "    2  Black  (AI moves first)\n";
        std::cout << "  Choice: ";
        std::string in; std::cin >> in;
        if (in == "2") { humanIsWhite = false; std::cout << "  >> Playing as Black\n"; }
        else           { humanIsWhite = true;  std::cout << "  >> Playing as White\n"; }
    }

    // ── Difficulty selection ─────────────────────────────────────────────────

    void chooseDifficulty() {
        std::cout << "\n  Select difficulty:\n";
        std::cout << "    1  Easy    (depth 3, ~500ms,  ELO ~900)\n";
        std::cout << "    2  Medium  (depth 5, ~2000ms, ELO ~1300)\n";
        std::cout << "    3  Hard    (depth 7, ~5000ms, ELO ~1700)\n";
        std::cout << "  Choice: ";
        std::string in; std::cin >> in;
        if      (in == "1") { ai.setEasy();   std::cout << "  >> Easy mode\n";   }
        else if (in == "3") { ai.setHard();   std::cout << "  >> Hard mode\n";   }
        else                { ai.setMedium(); std::cout << "  >> Medium mode\n"; }
    }

    // ── Game state ───────────────────────────────────────────────────────────

    GameStatus getStatus() {
        auto legal = gen.generateLegalMoves(board);
        if (!legal.empty()) return GameStatus::PLAYING;
        return gen.isInCheck(board, board.whiteTurn)
               ? GameStatus::CHECKMATE : GameStatus::STALEMATE;
    }

    // ── Parse and apply a user move (e.g. "e2e4") ───────────────────────────

    bool parseAndApply(const std::string& input) {
        if (input.size() < 4) return false;
        int fc = input[0]-'a', fr = 8-(input[1]-'0');
        int tc = input[2]-'a', tr = 8-(input[3]-'0');
        if (fc<0||fc>7||fr<0||fr>7||tc<0||tc>7||tr<0||tr>7) return false;
        auto legal = gen.generateLegalMoves(board);
        for (Move& m : legal) {
            if (m.fromRow==fr && m.fromCol==fc && m.toRow==tr && m.toCol==tc) {
                if (m.promotionPiece != 0)
                    m.promotionPiece = board.whiteTurn ? W_QUEEN : B_QUEEN;
                gen.makeMove(board, m);
                return true;
            }
        }
        return false;
    }

    // ── Undo two half-moves (AI + player) so it's human's turn again ─────────

    void undo() {
        if (board.moveHistory.size() < 2) {
            if (!board.moveHistory.empty()) {
                Move last = board.moveHistory.back();
                gen.undoMove(board, last);
                std::cout << "  Move undone.\n";
            } else {
                std::cout << "  Nothing to undo.\n";
            }
            return;
        }
        Move m2 = board.moveHistory.back(); gen.undoMove(board, m2);
        Move m1 = board.moveHistory.back(); gen.undoMove(board, m1);
        std::cout << "  Last move pair undone.\n";
    }

    // ── Status line ──────────────────────────────────────────────────────────

    void printStatus() {
        std::string side = board.whiteTurn ? "White" : "Black";
        bool inCheck = gen.isInCheck(board, board.whiteTurn);
        if (inCheck) std::cout << "  *** " << side << " is in CHECK! ***\n";
        switch (getStatus()) {
            case GameStatus::CHECKMATE:
                std::cout << "  CHECKMATE! "
                          << (board.whiteTurn ? "Black" : "White") << " wins!\n";
                break;
            case GameStatus::STALEMATE:
                std::cout << "  STALEMATE — draw.\n";
                break;
            default:
                std::cout << "  " << side << " to move.\n";
        }
    }

    void printHelp() {
        std::cout << "\n  Commands:\n";
        std::cout << "    e2e4       make a move (from-square to-square)\n";
        std::cout << "    undo       take back your last move pair\n";
        std::cout << "    diff       change difficulty mid-game\n";
        std::cout << "    hint       show AI's recommended move\n";
        std::cout << "    help       show this message\n";
        std::cout << "    quit       exit\n\n";
    }

    // ── Main game loop ───────────────────────────────────────────────────────

    void run() {
        std::cout << "\n╔══════════════════════════════════════╗\n";
        std::cout << "║        CHESS ENGINE  v3.0            ║\n";
        std::cout << "╚══════════════════════════════════════╝\n";

        chooseColor();
        chooseDifficulty();
        printHelp();

        while (true) {
            board.print();
            printStatus();

            auto s = getStatus();
            if (s == GameStatus::CHECKMATE || s == GameStatus::STALEMATE) break;

            // ── AI's turn ──
            if (board.whiteTurn != humanIsWhite) {
                std::cout << "  AI is thinking...\n";
                auto start = std::chrono::steady_clock::now();
                Move best  = ai.getBestMove(board);
                auto ms    = std::chrono::duration_cast<std::chrono::milliseconds>
                             (std::chrono::steady_clock::now() - start).count();

                gen.makeMove(board, best);

                char fc = 'a' + best.fromCol, tc = 'a' + best.toCol;
                int  fr = 8 - best.fromRow,   tr = 8 - best.toRow;
                std::cout << "  AI played: " << fc << fr << tc << tr;
                if (best.capturedPiece)  std::cout << " (capture)";
                if (best.isCastle)       std::cout << " (castle)";
                if (best.promotionPiece) std::cout << " (promotion)";
                std::cout << "   [" << ms << "ms, "
                          << ai.nodesVisited << " nodes]\n";
                continue;
            }

            // ── Human's turn ──
            std::cout << "\n  Your move: ";
            std::string in; std::cin >> in;
            std::transform(in.begin(), in.end(), in.begin(), ::tolower);

            if (in == "quit") { std::cout << "  Goodbye!\n"; break; }
            if (in == "undo") { undo(); continue; }
            if (in == "diff") { chooseDifficulty(); continue; }
            if (in == "hint") {
                std::cout << "  Calculating hint...\n";
                Move hint = ai.getBestMove(board);
                char fc   = 'a' + hint.fromCol, tc = 'a' + hint.toCol;
                std::cout << "  Hint: " << fc << (8-hint.fromRow)
                          << tc << (8-hint.toRow) << "\n";
                continue;
            }
            if (in == "help") { printHelp(); continue; }

            if (!parseAndApply(in))
                std::cout << "  Illegal move — try again (e.g. e2e4)\n";
        }
    }
};