#include "chess.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const int knight_steps[8][2] = {
    {1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2},
};

/* Even entries are rook directions, odd entries bishop directions. */
static const int king_steps[8][2] = {
    {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1},
};

static const char piece_letters[] = "PNBRQK";

static bool on_board(int file, int rank)
{
    return file >= 0 && file < 8 && rank >= 0 && rank < 8;
}

void position_start(Position *pos)
{
    position_from_fen(pos, "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
}

bool position_from_fen(Position *pos, const char *fen)
{
    const char *s = fen;
    int file = 0, rank = 7, kings[2] = {0, 0};

    memset(pos, 0, sizeof *pos);
    pos->ep = -1;
    pos->fullmove = 1;

    while (*s == ' ')
        s++;
    for (; *s && *s != ' '; s++) {
        char c = *s;
        if (c == '/') {
            if (file != 8 || rank == 0)
                return false;
            file = 0;
            rank--;
        } else if (c >= '1' && c <= '8') {
            file += c - '0';
            if (file > 8)
                return false;
        } else {
            const char *found = strchr(piece_letters, toupper((unsigned char)c));
            int color = islower((unsigned char)c) ? BLACK : WHITE;
            int type;
            if (!found || file > 7)
                return false;
            type = (int)(found - piece_letters) + 1;
            if (type == KING)
                kings[color]++;
            if (type == PAWN && (rank == 0 || rank == 7))
                return false;
            pos->board[SQ(file, rank)] = PIECE(color, type);
            file++;
        }
    }
    if (rank != 0 || file != 8 || kings[WHITE] != 1 || kings[BLACK] != 1)
        return false;

    while (*s == ' ')
        s++;
    if (*s == 'w')
        pos->side = WHITE;
    else if (*s == 'b')
        pos->side = BLACK;
    else
        return false;
    s++;

    while (*s == ' ')
        s++;
    if (*s == '-') {
        s++;
    } else {
        for (; *s && *s != ' '; s++) {
            switch (*s) {
            case 'K': pos->castling |= CASTLE_WK; break;
            case 'Q': pos->castling |= CASTLE_WQ; break;
            case 'k': pos->castling |= CASTLE_BK; break;
            case 'q': pos->castling |= CASTLE_BQ; break;
            default: return false;
            }
        }
    }
    /* Rights only count while the king and rook still stand at home. */
    if (pos->board[SQ(4, 0)] != PIECE(WHITE, KING))
        pos->castling &= ~(CASTLE_WK | CASTLE_WQ);
    if (pos->board[SQ(7, 0)] != PIECE(WHITE, ROOK))
        pos->castling &= ~CASTLE_WK;
    if (pos->board[SQ(0, 0)] != PIECE(WHITE, ROOK))
        pos->castling &= ~CASTLE_WQ;
    if (pos->board[SQ(4, 7)] != PIECE(BLACK, KING))
        pos->castling &= ~(CASTLE_BK | CASTLE_BQ);
    if (pos->board[SQ(7, 7)] != PIECE(BLACK, ROOK))
        pos->castling &= ~CASTLE_BK;
    if (pos->board[SQ(0, 7)] != PIECE(BLACK, ROOK))
        pos->castling &= ~CASTLE_BQ;

    while (*s == ' ')
        s++;
    if (*s == '-') {
        s++;
    } else if (*s) {
        int ep_file = s[0] - 'a', ep_rank = s[1] - '1';
        int want_rank = pos->side == WHITE ? 5 : 2;
        int pawn_rank = pos->side == WHITE ? 4 : 3;
        if (ep_file < 0 || ep_file > 7 || (ep_rank != 2 && ep_rank != 5))
            return false;
        if (ep_rank == want_rank && !pos->board[SQ(ep_file, ep_rank)] &&
            pos->board[SQ(ep_file, pawn_rank)] == PIECE(!pos->side, PAWN))
            pos->ep = SQ(ep_file, ep_rank);
        s += 2;
    }

    sscanf(s, "%d %d", &pos->halfmove, &pos->fullmove);
    if (pos->halfmove < 0)
        pos->halfmove = 0;
    if (pos->fullmove < 1)
        pos->fullmove = 1;

    /* The side that just moved cannot have left its own king in check. */
    return !in_check(pos, !pos->side);
}

bool square_attacked(const Position *pos, int sq, int by)
{
    int file = SQ_FILE(sq), rank = SQ_RANK(sq);
    int pawn_rank = rank + (by == WHITE ? -1 : 1);

    if (pawn_rank >= 0 && pawn_rank < 8) {
        if (file > 0 && pos->board[SQ(file - 1, pawn_rank)] == PIECE(by, PAWN))
            return true;
        if (file < 7 && pos->board[SQ(file + 1, pawn_rank)] == PIECE(by, PAWN))
            return true;
    }
    for (int i = 0; i < 8; i++) {
        int f = file + knight_steps[i][0], r = rank + knight_steps[i][1];
        if (on_board(f, r) && pos->board[SQ(f, r)] == PIECE(by, KNIGHT))
            return true;
        f = file + king_steps[i][0];
        r = rank + king_steps[i][1];
        if (on_board(f, r) && pos->board[SQ(f, r)] == PIECE(by, KING))
            return true;
    }
    for (int i = 0; i < 8; i++) {
        int slider = (i % 2) ? BISHOP : ROOK;
        int f = file + king_steps[i][0], r = rank + king_steps[i][1];
        for (; on_board(f, r); f += king_steps[i][0], r += king_steps[i][1]) {
            int piece = pos->board[SQ(f, r)];
            if (!piece)
                continue;
            if (PIECE_COLOR(piece) == by &&
                (PIECE_TYPE(piece) == QUEEN || PIECE_TYPE(piece) == slider))
                return true;
            break;
        }
    }
    return false;
}

bool in_check(const Position *pos, int color)
{
    for (int sq = 0; sq < 64; sq++)
        if (pos->board[sq] == PIECE(color, KING))
            return square_attacked(pos, sq, !color);
    return false;
}

static int add_move(Move *out, int n, int from, int to, int promo)
{
    out[n].from = (signed char)from;
    out[n].to = (signed char)to;
    out[n].promo = (signed char)promo;
    return n + 1;
}

static int add_pawn_move(Move *out, int n, int from, int to, bool promotes)
{
    if (!promotes)
        return add_move(out, n, from, to, 0);
    n = add_move(out, n, from, to, QUEEN);
    n = add_move(out, n, from, to, ROOK);
    n = add_move(out, n, from, to, BISHOP);
    return add_move(out, n, from, to, KNIGHT);
}

/* Moves that obey how the pieces move but may leave the mover's king in check. */
static int pseudo_moves(const Position *pos, Move *out)
{
    int n = 0, us = pos->side;

    for (int sq = 0; sq < 64; sq++) {
        int piece = pos->board[sq];
        int file = SQ_FILE(sq), rank = SQ_RANK(sq), type = PIECE_TYPE(piece);

        if (!piece || PIECE_COLOR(piece) != us)
            continue;

        if (type == PAWN) {
            int dir = us == WHITE ? 1 : -1;
            int home = us == WHITE ? 1 : 6, last = us == WHITE ? 7 : 0;
            int next = rank + dir;
            if (next < 0 || next > 7)
                continue;
            if (!pos->board[SQ(file, next)]) {
                n = add_pawn_move(out, n, sq, SQ(file, next), next == last);
                if (rank == home && !pos->board[SQ(file, rank + 2 * dir)])
                    n = add_move(out, n, sq, SQ(file, rank + 2 * dir), 0);
            }
            for (int df = -1; df <= 1; df += 2) {
                int to, target;
                if (file + df < 0 || file + df > 7)
                    continue;
                to = SQ(file + df, next);
                target = pos->board[to];
                if ((target && PIECE_COLOR(target) != us) || (!target && to == pos->ep))
                    n = add_pawn_move(out, n, sq, to, next == last);
            }
        } else if (type == KNIGHT || type == KING) {
            const int (*steps)[2] = type == KNIGHT ? knight_steps : king_steps;
            for (int i = 0; i < 8; i++) {
                int f = file + steps[i][0], r = rank + steps[i][1];
                int target;
                if (!on_board(f, r))
                    continue;
                target = pos->board[SQ(f, r)];
                if (!target || PIECE_COLOR(target) != us)
                    n = add_move(out, n, sq, SQ(f, r), 0);
            }
            if (type == KING && file == 4 && rank == (us == WHITE ? 0 : 7) &&
                !square_attacked(pos, sq, !us)) {
                int short_right = us == WHITE ? CASTLE_WK : CASTLE_BK;
                int long_right = us == WHITE ? CASTLE_WQ : CASTLE_BQ;
                if ((pos->castling & short_right) && !pos->board[SQ(5, rank)] &&
                    !pos->board[SQ(6, rank)] &&
                    pos->board[SQ(7, rank)] == PIECE(us, ROOK) &&
                    !square_attacked(pos, SQ(5, rank), !us))
                    n = add_move(out, n, sq, SQ(6, rank), 0);
                if ((pos->castling & long_right) && !pos->board[SQ(3, rank)] &&
                    !pos->board[SQ(2, rank)] && !pos->board[SQ(1, rank)] &&
                    pos->board[SQ(0, rank)] == PIECE(us, ROOK) &&
                    !square_attacked(pos, SQ(3, rank), !us))
                    n = add_move(out, n, sq, SQ(2, rank), 0);
            }
        } else {
            for (int i = 0; i < 8; i++) {
                int f, r;
                if (type == ROOK && (i % 2))
                    continue;
                if (type == BISHOP && !(i % 2))
                    continue;
                f = file + king_steps[i][0];
                r = rank + king_steps[i][1];
                for (; on_board(f, r); f += king_steps[i][0], r += king_steps[i][1]) {
                    int target = pos->board[SQ(f, r)];
                    if (target && PIECE_COLOR(target) == us)
                        break;
                    n = add_move(out, n, sq, SQ(f, r), 0);
                    if (target)
                        break;
                }
            }
        }
    }
    return n;
}

static int castling_rights_lost(int sq)
{
    switch (sq) {
    case SQ(4, 0): return CASTLE_WK | CASTLE_WQ;
    case SQ(7, 0): return CASTLE_WK;
    case SQ(0, 0): return CASTLE_WQ;
    case SQ(4, 7): return CASTLE_BK | CASTLE_BQ;
    case SQ(7, 7): return CASTLE_BK;
    case SQ(0, 7): return CASTLE_BQ;
    default: return 0;
    }
}

void make_move(Position *pos, Move move)
{
    int piece = pos->board[move.from], us = pos->side, type = PIECE_TYPE(piece);
    bool capture = pos->board[move.to] != EMPTY;

    pos->board[move.from] = EMPTY;
    if (type == PAWN && move.to == pos->ep && SQ_FILE(move.to) != SQ_FILE(move.from)) {
        pos->board[SQ(SQ_FILE(move.to), SQ_RANK(move.from))] = EMPTY;
        capture = true;
    }
    pos->board[move.to] = move.promo ? PIECE(us, move.promo) : piece;

    if (type == KING && abs(SQ_FILE(move.to) - SQ_FILE(move.from)) == 2) {
        int rank = SQ_RANK(move.from);
        bool short_side = SQ_FILE(move.to) == 6;
        pos->board[SQ(short_side ? 7 : 0, rank)] = EMPTY;
        pos->board[SQ(short_side ? 5 : 3, rank)] = PIECE(us, ROOK);
    }

    pos->castling &= ~(castling_rights_lost(move.from) | castling_rights_lost(move.to));
    pos->ep = -1;
    if (type == PAWN && abs(move.to - move.from) == 16)
        pos->ep = (move.from + move.to) / 2;
    pos->halfmove = (type == PAWN || capture) ? 0 : pos->halfmove + 1;
    if (us == BLACK)
        pos->fullmove++;
    pos->side = !us;
}

int legal_moves(const Position *pos, Move *out)
{
    Move pseudo[MAX_MOVES];
    int count = pseudo_moves(pos, pseudo), n = 0;

    for (int i = 0; i < count; i++) {
        Position after = *pos;
        make_move(&after, pseudo[i]);
        if (!in_check(&after, pos->side))
            out[n++] = pseudo[i];
    }
    return n;
}

int position_status(const Position *pos)
{
    Move moves[MAX_MOVES];
    if (legal_moves(pos, moves) > 0)
        return STATUS_ONGOING;
    return in_check(pos, pos->side) ? STATUS_CHECKMATE : STATUS_STALEMATE;
}

bool move_equal(Move a, Move b)
{
    return a.from == b.from && a.to == b.to && a.promo == b.promo;
}

bool move_to_san(const Position *pos, Move move, char *out)
{
    Move legal[MAX_MOVES];
    int count = legal_moves(pos, legal), type, found = 0;
    char *s = out;
    Position after;

    for (int i = 0; i < count; i++)
        if (move_equal(legal[i], move))
            found = 1;
    if (!found)
        return false;

    type = PIECE_TYPE(pos->board[move.from]);
    if (type == KING && abs(SQ_FILE(move.to) - SQ_FILE(move.from)) == 2) {
        strcpy(s, SQ_FILE(move.to) == 6 ? "O-O" : "O-O-O");
        s += strlen(s);
    } else {
        bool capture = pos->board[move.to] != EMPTY ||
                       (type == PAWN && SQ_FILE(move.from) != SQ_FILE(move.to));
        if (type == PAWN) {
            if (capture)
                *s++ = (char)('a' + SQ_FILE(move.from));
        } else {
            bool rival = false, shares_file = false, shares_rank = false;
            *s++ = piece_letters[type - 1];
            for (int i = 0; i < count; i++) {
                if (legal[i].to != move.to || legal[i].from == move.from ||
                    PIECE_TYPE(pos->board[legal[i].from]) != type)
                    continue;
                rival = true;
                if (SQ_FILE(legal[i].from) == SQ_FILE(move.from))
                    shares_file = true;
                if (SQ_RANK(legal[i].from) == SQ_RANK(move.from))
                    shares_rank = true;
            }
            if (rival && (!shares_file || shares_rank))
                *s++ = (char)('a' + SQ_FILE(move.from));
            if (rival && shares_file)
                *s++ = (char)('1' + SQ_RANK(move.from));
        }
        if (capture)
            *s++ = 'x';
        *s++ = (char)('a' + SQ_FILE(move.to));
        *s++ = (char)('1' + SQ_RANK(move.to));
        if (move.promo) {
            *s++ = '=';
            *s++ = piece_letters[move.promo - 1];
        }
    }

    after = *pos;
    make_move(&after, move);
    if (in_check(&after, after.side))
        *s++ = position_status(&after) == STATUS_CHECKMATE ? '#' : '+';
    *s = '\0';
    return true;
}

bool move_from_san(const Position *pos, const char *san, Move *out)
{
    Move legal[MAX_MOVES];
    int count = legal_moves(pos, legal);
    char text[16];
    size_t len = 0;
    int type = PAWN, promo = 0, from_file = -1, from_rank = -1, to = -1, matches = 0;
    bool castle_short = false, castle_long = false;
    const char *found;

    /* Keep only what identifies the move: drop captures, checks and annotations. */
    for (const char *c = san; *c; c++) {
        if (strchr("x:+#!?", *c))
            continue;
        if (len + 1 >= sizeof text)
            return false;
        text[len++] = *c == '0' ? 'O' : *c;
    }
    text[len] = '\0';
    if (len >= 4 && strcmp(text + len - 4, "e.p.") == 0)
        text[len -= 4] = '\0';

    if (strcmp(text, "O-O") == 0) {
        castle_short = true;
    } else if (strcmp(text, "O-O-O") == 0) {
        castle_long = true;
    } else {
        char squeezed[16], *s = squeezed;
        size_t n = 0;
        for (char *c = text; *c; c++)
            if (*c != '-' && *c != '=')
                squeezed[n++] = *c;
        squeezed[n] = '\0';

        if (n >= 3 && (found = strchr("NBRQ", squeezed[n - 1]))) {
            promo = (int)(strchr(piece_letters, *found) - piece_letters) + 1;
            squeezed[--n] = '\0';
        }
        if ((found = strchr(piece_letters, s[0])) && *found && s[0] != 'P') {
            type = (int)(found - piece_letters) + 1;
            s++;
            n--;
        }
        if (n < 2 || n > 4)
            return false;
        if (s[n - 2] < 'a' || s[n - 2] > 'h' || s[n - 1] < '1' || s[n - 1] > '8')
            return false;
        to = SQ(s[n - 2] - 'a', s[n - 1] - '1');
        for (size_t i = 0; i + 2 < n; i++) {
            if (s[i] >= 'a' && s[i] <= 'h' && from_file < 0)
                from_file = s[i] - 'a';
            else if (s[i] >= '1' && s[i] <= '8' && from_rank < 0)
                from_rank = s[i] - '1';
            else
                return false;
        }
        if (type == PAWN && from_file < 0)
            from_file = SQ_FILE(to);
    }

    for (int i = 0; i < count; i++) {
        Move m = legal[i];
        int piece_type = PIECE_TYPE(pos->board[m.from]);
        if (castle_short || castle_long) {
            if (piece_type != KING || SQ_FILE(m.from) != 4 ||
                SQ_FILE(m.to) != (castle_short ? 6 : 2))
                continue;
        } else {
            if (piece_type != type || m.to != to || m.promo != promo)
                continue;
            if (from_file >= 0 && SQ_FILE(m.from) != from_file)
                continue;
            if (from_rank >= 0 && SQ_RANK(m.from) != from_rank)
                continue;
            if (type == KING && abs(SQ_FILE(m.to) - SQ_FILE(m.from)) == 2)
                continue;
        }
        *out = m;
        matches++;
    }
    return matches == 1;
}
