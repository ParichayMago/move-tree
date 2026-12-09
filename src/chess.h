#ifndef CHESS_H
#define CHESS_H

#include <stdbool.h>

enum { EMPTY = 0, PAWN, KNIGHT, BISHOP, ROOK, QUEEN, KING };
enum { WHITE = 0, BLACK = 1 };

/* A piece is its type plus its colour in bit 3; 0 is an empty square. */
#define PIECE(color, type) ((type) | ((color) << 3))
#define PIECE_TYPE(piece) ((piece) & 7)
#define PIECE_COLOR(piece) ((piece) >> 3)

/* Squares run a1 = 0, b1 = 1 ... h8 = 63. */
#define SQ(file, rank) ((rank) * 8 + (file))
#define SQ_FILE(sq) ((sq) & 7)
#define SQ_RANK(sq) ((sq) >> 3)

enum { CASTLE_WK = 1, CASTLE_WQ = 2, CASTLE_BK = 4, CASTLE_BQ = 8 };

typedef struct {
    unsigned char board[64];
    int side;
    int castling;
    int ep; /* square a pawn may capture onto en passant, or -1 */
    int halfmove;
    int fullmove;
} Position;

typedef struct {
    signed char from, to;
    signed char promo; /* piece type promoted to, or 0 */
} Move;

#define MAX_MOVES 256
#define SAN_MAX 12

enum { STATUS_ONGOING, STATUS_CHECKMATE, STATUS_STALEMATE };

void position_start(Position *pos);
bool position_from_fen(Position *pos, const char *fen);

bool square_attacked(const Position *pos, int sq, int by_color);
bool in_check(const Position *pos, int color);
int legal_moves(const Position *pos, Move *out);
int position_status(const Position *pos);

/* The move must be legal in the position. */
void make_move(Position *pos, Move move);

bool move_equal(Move a, Move b);
bool move_to_san(const Position *pos, Move move, char *out);
bool move_from_san(const Position *pos, const char *san, Move *out);

#endif
