/* Rules, notation and move-tree tests. Run from the repository root. */

#include <glib.h>
#include <stdio.h>
#include <string.h>

#include "../src/chess.h"
#include "../src/tree.h"

static int failures;

#define CHECK(cond) \
    do { \
        if (!(cond)) { \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            failures++; \
        } \
    } while (0)

#define CHECK_STR(actual, expected) \
    do { \
        const char *a_ = (actual), *e_ = (expected); \
        if (!a_ || strcmp(a_, e_) != 0) { \
            printf("FAIL %s:%d: got \"%s\", expected \"%s\"\n", __FILE__, __LINE__, \
                   a_ ? a_ : "(null)", e_); \
            failures++; \
        } \
    } while (0)

static long perft(const Position *pos, int depth)
{
    Move moves[MAX_MOVES];
    int count = legal_moves(pos, moves);
    long total = 0;

    if (depth == 1)
        return count;
    for (int i = 0; i < count; i++) {
        Position after = *pos;
        make_move(&after, moves[i]);
        total += perft(&after, depth - 1);
    }
    return total;
}

static long perft_fen(const char *fen, int depth)
{
    Position pos;
    if (!position_from_fen(&pos, fen))
        return -1;
    return perft(&pos, depth);
}

static void test_move_generation(void)
{
    const char *start = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
    const char *kiwipete = "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1";
    const char *endgame = "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1";
    const char *promotions = "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1";
    const char *tricky = "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8";

    CHECK(perft_fen(start, 1) == 20);
    CHECK(perft_fen(start, 3) == 8902);
    CHECK(perft_fen(start, 4) == 197281);
    CHECK(perft_fen(kiwipete, 1) == 48);
    CHECK(perft_fen(kiwipete, 3) == 97862);
    CHECK(perft_fen(endgame, 5) == 674624);
    CHECK(perft_fen(promotions, 4) == 422333);
    CHECK(perft_fen(tricky, 3) == 62379);
}

/* Plays a move given in SAN and checks it is written back as `expected`. */
static bool play(Position *pos, const char *san, const char *expected)
{
    Move move;
    char written[SAN_MAX];

    if (!move_from_san(pos, san, &move)) {
        printf("FAIL: \"%s\" was not accepted\n", san);
        failures++;
        return false;
    }
    CHECK(move_to_san(pos, move, written));
    CHECK_STR(written, expected);
    make_move(pos, move);
    return true;
}

static void test_notation(void)
{
    Position pos;
    Move move;

    position_start(&pos);
    play(&pos, "e4", "e4");
    play(&pos, "e5", "e5");
    play(&pos, "Nf3", "Nf3");
    play(&pos, "Nc6", "Nc6");
    play(&pos, "Bc4", "Bc4");
    CHECK(pos.side == BLACK && pos.fullmove == 3);
    CHECK(pos.board[SQ(2, 3)] == PIECE(WHITE, BISHOP));
    CHECK(!move_from_san(&pos, "Bc9", &move));
    CHECK(!move_from_san(&pos, "Nd5", &move));
    play(&pos, "Nf6", "Nf6");
    play(&pos, "0-0", "O-O");

    /* Which knight: file is enough. */
    CHECK(position_from_fen(&pos, "rnbqkbnr/pppppppp/8/8/8/5N2/PPP1PPPP/RNBQKB1R w KQkq - 0 1"));
    CHECK(!move_from_san(&pos, "Nd2", &move));
    play(&pos, "Nbd2", "Nbd2");

    /* Rooks on one file need the rank; an unneeded hint is tolerated. */
    CHECK(position_from_fen(&pos, "4k3/8/8/R7/8/8/8/R3K3 w - - 0 1"));
    play(&pos, "R1a3", "R1a3");
    CHECK(position_from_fen(&pos, "4k3/8/8/8/8/8/8/R3K3 w - - 0 1"));
    play(&pos, "Raa3", "Ra3");

    /* Three queens can reach e1: both file and rank are needed. */
    CHECK(position_from_fen(&pos, "1k6/8/8/8/4Q2Q/8/8/K6Q w - - 0 1"));
    play(&pos, "Qh4e1", "Qh4e1");

    CHECK(position_from_fen(&pos, "r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1"));
    play(&pos, "O-O-O", "O-O-O");
    play(&pos, "O-O", "O-O");
    CHECK(pos.castling == 0);
    CHECK(pos.board[SQ(3, 0)] == PIECE(WHITE, ROOK) && pos.board[SQ(5, 7)] == PIECE(BLACK, ROOK));

    CHECK(position_from_fen(&pos, "r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1"));
    play(&pos, "Rxh8+", "Rxh8+");
    CHECK(pos.castling == (CASTLE_WQ | CASTLE_BQ));

    CHECK(position_from_fen(&pos, "3rk3/4P3/8/8/8/8/8/4K3 w - - 0 1"));
    play(&pos, "exd8Q", "exd8=Q+");
    CHECK(pos.board[SQ(3, 7)] == PIECE(WHITE, QUEEN));
    CHECK(position_from_fen(&pos, "3rk3/4P3/8/8/8/8/8/4K3 w - - 0 1"));
    CHECK(!move_from_san(&pos, "exd8", &move));
    play(&pos, "exd8=N", "exd8=N");

    position_start(&pos);
    play(&pos, "e4", "e4");
    play(&pos, "a6", "a6");
    play(&pos, "e5", "e5");
    play(&pos, "d5", "d5");
    play(&pos, "exd6", "exd6");
    CHECK(pos.board[SQ(3, 4)] == EMPTY && pos.board[SQ(3, 5)] == PIECE(WHITE, PAWN));

    position_start(&pos);
    play(&pos, "f3", "f3");
    play(&pos, "e5", "e5");
    play(&pos, "g4", "g4");
    CHECK(position_status(&pos) == STATUS_ONGOING);
    play(&pos, "Qh4", "Qh4#");
    CHECK(position_status(&pos) == STATUS_CHECKMATE);

    CHECK(position_from_fen(&pos, "7k/5Q2/6K1/8/8/8/8/8 b - - 0 1"));
    CHECK(position_status(&pos) == STATUS_STALEMATE);

    CHECK(!position_from_fen(&pos, "8/8/8/8/8/8/8/8 w - - 0 1"));
    CHECK(!position_from_fen(&pos, "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR"));
    CHECK(!position_from_fen(&pos, "4k3/8/8/8/8/8/8/4K2R w KQkq - 0 1") || pos.castling == CASTLE_WK);
}

static Node *child(Node *node, const char *san)
{
    for (int i = 0; i < node->n_children; i++)
        if (strcmp(node->children[i]->san, san) == 0)
            return node->children[i];
    return NULL;
}

static Node *add(Node *node, const char *san, bool *created)
{
    Move move;
    if (!move_from_san(&node->pos, san, &move))
        return NULL;
    return node_add_move(node, move, created);
}

/* Everything after the header block. */
static const char *movetext(const char *pgn)
{
    const char *blank = strstr(pgn, "\n\n");
    return blank ? blank + 2 : pgn;
}

static void test_opening_fixture(void)
{
    char *error = NULL, *original = NULL, *written, label[32];
    Study *study = study_load("fixtures/opening.pgn", &error);
    Node *fork, *bc5, *nf6, *d6, *again;
    bool created;

    CHECK(study != NULL);
    if (!study) {
        printf("  %s\n", error);
        g_free(error);
        return;
    }

    /* The study opens just after 3. Bc4, where the two replies part. */
    fork = study_default_cursor(study);
    node_label(fork, label, sizeof label);
    CHECK_STR(label, "3. Bc4");
    CHECK(study->saved_cursor == NULL);
    CHECK(fork->pos.side == BLACK);
    CHECK(fork->n_children == 2);
    bc5 = child(fork, "Bc5");
    nf6 = child(fork, "Nf6");
    CHECK(bc5 && nf6 && fork->children[0] == bc5 && fork->children[1] == nf6);
    node_label(nf6, label, sizeof label);
    CHECK_STR(label, "3... Nf6");
    CHECK(bc5->pos.board[SQ(2, 4)] == PIECE(BLACK, BISHOP));
    CHECK(nf6->pos.board[SQ(5, 5)] == PIECE(BLACK, KNIGHT));
    CHECK(nf6->pos.board[SQ(2, 4)] == EMPTY);

    /* Saving an untouched study reproduces the file. */
    g_file_get_contents("fixtures/opening.pgn", &original, NULL, NULL);
    written = study_to_pgn(study, NULL);
    CHECK_STR(written, original);
    g_free(written);
    g_free(original);

    /* Replaying a known reply goes to it rather than duplicating it. */
    again = add(fork, "Nf6", &created);
    CHECK(again == nf6 && !created && fork->n_children == 2);

    /* So does playing the whole main line in again from the starting position. */
    {
        static const char *const line[] = {"e4", "e5", "Nf3", "Nc6", "Bc4"};
        Node *node = study->root;
        for (size_t i = 0; i < G_N_ELEMENTS(line) && node; i++) {
            node = add(node, line[i], &created);
            CHECK(node && !created && node->parent->n_children == 1);
        }
        CHECK(node == fork && fork->n_children == 2);
        CHECK(fork->children[0] == bc5 && fork->children[1] == nf6);
        written = study_to_pgn(study, NULL);
        CHECK_STR(movetext(written), "1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5 (3... Nf6) *\n");
        g_free(written);
    }

    /* A different reply is added beside the others; nothing is replaced. */
    d6 = add(fork, "d6", &created);
    CHECK(d6 && created && fork->n_children == 3);
    CHECK(fork->children[0] == bc5 && fork->children[1] == nf6 && fork->children[2] == d6);
    CHECK(add(nf6, "Ng5", &created) && created);
    CHECK(add(child(nf6, "Ng5"), "d5", &created) && created);
    CHECK(bc5->n_children == 0);

    /* From anywhere down a reply, the fork is the nearest place to choose again. */
    CHECK(node_fork_behind(child(child(nf6, "Ng5"), "d5")) == fork);
    CHECK(node_fork_behind(bc5) == fork);
    CHECK(node_fork_behind(fork) == NULL);
    CHECK(node_fork_behind(study->root) == NULL);

    /* ...and the reply that was taken there is the one to swap for another. */
    CHECK(node_first_reply(child(child(nf6, "Ng5"), "d5")) == nf6);
    CHECK(node_first_reply(nf6) == nf6);
    CHECK(node_first_reply(bc5) == bc5);
    CHECK(node_first_reply(fork) == NULL);
    CHECK(node_first_reply(fork->parent) == NULL);
    CHECK(node_first_reply(study->root) == NULL);

    CHECK(add(fork, "Ke7", &created) != NULL);
    CHECK(add(fork, "Qh4", &created) != NULL);
    CHECK(add(fork, "Bc4", &created) == NULL);
    node_delete(child(fork, "Ke7"));
    node_delete(child(fork, "Qh4"));
    CHECK(fork->n_children == 3);

    written = study_to_pgn(study, child(nf6, "Ng5"));
    CHECK_STR(movetext(written),
              "1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5 (3... Nf6 4. Ng5 d5) (3... d6) *\n");
    CHECK(strstr(written, "[StudyCursor \"e4 e5 Nf3 Nc6 Bc4 Nf6 Ng5\"]\n") != NULL);

    /* What was saved reads back as the same tree, at the same place. */
    {
        Study *reread = study_parse(written, &error);
        char *rewritten;
        CHECK(reread != NULL);
        if (reread) {
            node_label(reread->saved_cursor, label, sizeof label);
            CHECK_STR(label, "4. Ng5");
            CHECK(reread->n_tags == study->n_tags);
            rewritten = study_to_pgn(reread, reread->saved_cursor);
            CHECK_STR(rewritten, written);
            g_free(rewritten);
            study_free(reread);
        }
    }
    g_free(written);

    /* Deleting a reply takes its continuation with it and leaves the rest. */
    CHECK(node_count_after(nf6) == 2);
    fork->next = 1;
    node_delete(nf6);
    CHECK(fork->n_children == 2 && fork->children[0] == bc5 && fork->children[1] == d6);
    CHECK(fork->next == 0);
    node_delete(bc5);
    CHECK(fork->n_children == 1 && fork->children[0] == d6);
    written = study_to_pgn(study, NULL);
    CHECK_STR(movetext(written), "1. e4 e5 2. Nf3 Nc6 3. Bc4 d6 *\n");
    g_free(written);
    node_delete(study->root);
    CHECK(study->root->n_children == 1);

    study_free(study);
}

/* Plays moves in from the start, e.g. "e4 e5 Nf3"; returns the last one. */
static Node *play_line(Study *study, const char *line)
{
    char **moves = g_strsplit(line, " ", -1);
    Node *node = study->root;

    for (char **m = moves; *m && node; m++)
        node = add(node, *m, NULL);
    g_strfreev(moves);
    return node;
}

/* The moves of a study built by playing each line in from the start, in the order given. */
static char *played(const char *const *lines)
{
    Study *study = study_new();
    char *written, *moves;

    for (; *lines; lines++)
        CHECK(play_line(study, *lines) != NULL);
    written = study_to_pgn(study, NULL);
    moves = g_strdup(movetext(written));
    g_free(written);
    study_free(study);
    return moves;
}

static void test_entry_order(void)
{
    static const char *const bc5_first[] = {"e4 e5 Nf3 Nc6 Bc4 Bc5", "e4 e5 Nf3 Nc6 Bc4 Nf6", NULL};
    static const char *const nf6_first[] = {"e4 e5 Nf3 Nc6 Bc4 Nf6", "e4 e5 Nf3 Nc6 Bc4 Bc5", NULL};
    static const char *const late_try[] = {"e4 e5 Nf3 Nc6 Bc4 Bc5 c3 Nf6", "e4 c5", "d4", NULL};
    char *first = played(bc5_first), *second = played(nf6_first), *third = played(late_try);
    char *error = NULL;
    Study *study;

    /* The reply played first is the main line; the second goes beside it. */
    CHECK_STR(first, "1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5 (3... Nf6) *\n");
    CHECK_STR(second, "1. e4 e5 2. Nf3 Nc6 3. Bc4 Nf6 (3... Bc5) *\n");
    /* A move tried later never goes in front of a line that was already there. */
    CHECK_STR(third, "1. e4 (1. d4) 1... e5 (1... c5) 2. Nf3 Nc6 3. Bc4 Bc5 4. c3 Nf6 *\n");
    g_free(first);
    g_free(third);

    /* A saved study reads back in the order it was saved, and stays in it. */
    study = study_parse(second, &error);
    CHECK(study != NULL);
    if (study) {
        Node *fork = study_default_cursor(study), *nf6, *bc5, *d6, *be7;
        char *written = study_to_pgn(study, NULL);
        bool created;

        CHECK_STR(movetext(written), second);
        g_free(written);
        CHECK(fork->n_children == 2);
        nf6 = fork->children[0];
        bc5 = fork->children[1];
        CHECK_STR(nf6->san, "Nf6");
        CHECK_STR(bc5->san, "Bc5");

        /* Replies added afterwards follow the ones already there, in the order played. */
        fork->next = 1;
        d6 = add(fork, "d6", &created);
        CHECK(d6 && created);
        be7 = add(fork, "Be7", &created);
        CHECK(be7 && created && fork->n_children == 4);
        CHECK(fork->children[0] == nf6 && fork->children[1] == bc5);
        CHECK(fork->children[2] == d6 && fork->children[3] == be7);
        CHECK(fork->children[fork->next] == bc5);
        CHECK(add(fork, "Bc5", &created) == bc5 && !created && fork->n_children == 4);
        written = study_to_pgn(study, NULL);
        CHECK_STR(movetext(written),
                  "1. e4 e5 2. Nf3 Nc6 3. Bc4 Nf6 (3... Bc5) (3... d6) (3... Be7) *\n");
        g_free(written);

        /* Whichever reply the line is in, the fork offers the same replies to swap to. */
        CHECK(node_first_reply(nf6) == nf6 && node_first_reply(bc5) == bc5);
        CHECK(node_first_reply(be7) == be7);
        study_free(study);
    } else {
        printf("  %s\n", error);
        g_free(error);
    }
    g_free(second);
}

/* Each reply at 3. Bc4 with White tries of its own: where the swap key lands. */
static void test_same_moves(void)
{
    static const char *const lines[] = {
        "e4 e5 Nf3 Nc6 Bc4 Bc5 c3 Nf6 d4", "e4 e5 Nf3 Nc6 Bc4 Bc5 d3 Nf6",
        "e4 e5 Nf3 Nc6 Bc4 Nf6 d3 Bc5", NULL,
    };
    Study *study = study_new();
    Node *fork, *bc5, *nf6, *bc5_c3, *bc5_d3, *nf6_d3;
    char *written;

    for (const char *const *line = lines; *line; line++)
        CHECK(play_line(study, *line) != NULL);
    written = study_to_pgn(study, NULL);
    CHECK_STR(movetext(written), "1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5 (3... Nf6 4. d3 Bc5) 4. c3 (4. d3 Nf6) "
                                 "4... Nf6\n5. d4 *\n");
    g_free(written);

    fork = study_default_cursor(study);
    bc5 = child(fork, "Bc5");
    nf6 = child(fork, "Nf6");
    bc5_c3 = child(bc5, "c3");
    bc5_d3 = child(bc5, "d3");
    nf6_d3 = child(nf6, "d3");
    CHECK(bc5_c3 && bc5_d3 && nf6_d3 && bc5_d3 != nf6_d3);

    /* White's tries under 3... Bc5 are part of that reply, not replies to swap between. */
    CHECK(node_first_reply(bc5_d3) == bc5 && node_first_reply(bc5_c3) == bc5);
    CHECK(node_first_reply(child(bc5_c3, "Nf6")) == bc5);
    CHECK(node_first_reply(nf6_d3) == nf6);
    CHECK(node_fork_behind(bc5_d3) == bc5);

    /* The same move in the other reply, in either direction; the replies themselves match. */
    CHECK(node_same_moves_from(bc5_d3, bc5, nf6) == nf6_d3);
    CHECK(node_same_moves_from(nf6_d3, nf6, bc5) == bc5_d3);
    CHECK(node_same_moves_from(bc5, bc5, nf6) == nf6);
    /* A move the other reply does not have, or only starts on, has no counterpart. */
    CHECK(node_same_moves_from(bc5_c3, bc5, nf6) == NULL);
    CHECK(node_same_moves_from(child(bc5_c3, "Nf6"), bc5, nf6) == NULL);
    CHECK(node_same_moves_from(child(bc5_d3, "Nf6"), bc5, nf6) == NULL);
    CHECK(node_same_moves_from(child(nf6_d3, "Bc5"), nf6, bc5) == NULL);
    /* A move that is not in the line asked about has none either. */
    CHECK(node_same_moves_from(fork, bc5, nf6) == NULL);

    /* The place to swap back to is saved with the study and read back with it. */
    study->swap_back = bc5_c3;
    study->swap_into = nf6;
    written = study_to_pgn(study, nf6_d3);
    CHECK(strstr(written, "[StudyCursor \"e4 e5 Nf3 Nc6 Bc4 Nf6 d3\"]\n"
                          "[StudySwapBack \"e4 e5 Nf3 Nc6 Bc4 Bc5 c3\"]\n"
                          "[StudySwapReply \"e4 e5 Nf3 Nc6 Bc4 Nf6\"]\n\n") != NULL);
    {
        char *error = NULL, *rewritten, label[32];
        Study *reread = study_parse(written, &error);

        CHECK(reread != NULL);
        if (reread) {
            CHECK(reread->swap_back && reread->swap_into);
            CHECK(reread->swap_back == child(child(study_default_cursor(reread), "Bc5"), "c3"));
            CHECK(reread->swap_into == child(study_default_cursor(reread), "Nf6"));
            node_label(reread->saved_cursor, label, sizeof label);
            CHECK_STR(label, "4. d3");
            CHECK(node_first_reply(reread->saved_cursor) == reread->swap_into);
            rewritten = study_to_pgn(reread, reread->saved_cursor);
            CHECK_STR(rewritten, written);
            g_free(rewritten);
            /* Without one, nothing about it is written. */
            reread->swap_back = reread->swap_into = NULL;
            rewritten = study_to_pgn(reread, reread->saved_cursor);
            CHECK(strstr(rewritten, "StudySwap") == NULL);
            g_free(rewritten);
            study_free(reread);
        } else {
            printf("  %s\n", error);
            g_free(error);
        }
    }
    g_free(written);
    study_free(study);

    /* A place the study no longer has, or only half of the pair, is dropped. */
    {
        static const char *const stale[] = {
            "[StudySwapBack \"e4 c5\"]\n[StudySwapReply \"e4 e5\"]\n\n1. e4 e5 (1... d5) *\n",
            "[StudySwapBack \"e4 d5\"]\n\n1. e4 e5 (1... d5) *\n",
            "[StudySwapReply \"e4 e5\"]\n\n1. e4 e5 (1... d5) *\n",
        };
        for (size_t i = 0; i < G_N_ELEMENTS(stale); i++) {
            Study *reread = study_parse(stale[i], NULL);
            CHECK(reread != NULL);
            if (!reread)
                continue;
            CHECK(reread->swap_back == NULL && reread->swap_into == NULL);
            written = study_to_pgn(reread, NULL);
            CHECK(strstr(written, "StudySwap") == NULL);
            CHECK_STR(movetext(written), "1. e4 e5 (1... d5) *\n");
            g_free(written);
            study_free(reread);
        }
    }
}

static void test_pgn_details(void)
{
    const char *annotated =
        "[Event \"A \\\"quoted\\\" name\"]\n"
        "[Result \"1/2-1/2\"]\n"
        "\n"
        "{Opening\nnote} 1.e4! e5 {solid} 2.Nf3 (2.f4 exf4 (2...d5 {Falkbeer}) 3.Nf3)\n"
        "; a rest-of-line comment (ignored\n"
        "2...Nc6 $14 ( {before} 2...Nf6 ) 3. Bb5 1/2-1/2\n";
    const char *expected =
        "[Event \"A \\\"quoted\\\" name\"]\n"
        "[Result \"1/2-1/2\"]\n"
        "\n"
        "{Opening note} 1. e4 $1 e5 {solid} 2. Nf3 (2. f4 exf4 (2... d5 {Falkbeer}) 3.\n"
        "Nf3) 2... Nc6 $14 ({before} 2... Nf6) 3. Bb5 1/2-1/2\n";
    char *error = NULL, *written;
    Study *study = study_parse(annotated, &error);

    CHECK(study != NULL);
    if (study) {
        Node *e5 = study->root->children[0]->children[0];
        Node *f4 = e5->children[1];
        CHECK(e5->n_children == 2);
        CHECK(study_default_cursor(study) == e5);
        /* Forks inside a side line are found before the one it left the main line at. */
        CHECK(f4->n_children == 2);
        CHECK(node_fork_behind(f4->children[0]->children[0]) == f4);
        CHECK(node_fork_behind(f4) == e5);
        CHECK(node_fork_behind(e5) == NULL);
        /* ...but the replies to swap between are those at the first fork, however deep. */
        CHECK(node_first_reply(f4->children[0]->children[0]) == f4);
        CHECK(node_first_reply(f4->children[1]) == f4);
        CHECK(node_first_reply(f4) == f4);
        CHECK(node_first_reply(e5->children[0]) == e5->children[0]);
        CHECK(node_first_reply(e5) == NULL);
        written = study_to_pgn(study, NULL);
        CHECK_STR(written, expected);
        g_free(written);
        study_free(study);
    } else {
        printf("  %s\n", error);
        g_free(error);
    }

    /* A study from a set-up position, Black to move. */
    study = study_parse("[FEN \"4k3/8/8/8/8/8/4P3/4K3 b - - 0 40\"]\n\n40... Kd7 41. e4 *\n", &error);
    CHECK(study != NULL);
    if (study) {
        written = study_to_pgn(study, NULL);
        CHECK_STR(movetext(written), "40... Kd7 41. e4 *\n");
        g_free(written);
        study_free(study);
    }

    /* A line with no fork opens at its end; an empty study at the start. */
    study = study_parse("1. d4 d5 2. c4 *", &error);
    CHECK(study && strcmp(study_default_cursor(study)->san, "c4") == 0);
    study_free(study);
    study = study_parse("", &error);
    CHECK(study && study_default_cursor(study) == study->root);
    if (study) {
        written = study_to_pgn(study, study->root);
        CHECK(g_str_has_prefix(written, "[Event \"?\"]\n"));
        CHECK_STR(movetext(written), "*\n");
        g_free(written);
    }
    study_free(study);

    /* A recorded place that no longer exists falls back to the last move that does. */
    study = study_parse("[StudyCursor \"e4 c5 Nf3\"]\n\n1. e4 e5 *", &error);
    CHECK(study && study->saved_cursor == study->root->children[0]);
    study_free(study);
}

static void expect_error(const char *pgn, const char *message)
{
    char *error = NULL;
    Study *study = study_parse(pgn, &error);

    if (study) {
        printf("FAIL: accepted a broken file, wanted \"%s\"\n", message);
        failures++;
        study_free(study);
        return;
    }
    CHECK_STR(error, message);
    g_free(error);
}

static void test_pgn_errors(void)
{
    expect_error("[Event \"x\"]\n\n1. e4 e5\n2. Nf3 Nc6 3. Bc4 Bc9 *\n",
                 "line 4: \"Bc9\" is not a legal move after 3. Bc4");
    expect_error("1. e5 *", "line 1: \"e5\" is not a legal first move");
    expect_error("1. e4 (1. d4 *", "line 1: a \"(\" is never closed with \")\"");
    expect_error("1. e4 ) *", "line 1: \")\" has no matching \"(\"");
    expect_error("(1. e4) *", "line 1: \"(\" starts an alternative, but no move comes before it");
    expect_error("1. e4 {oops *", "line 1: the comment that starts with \"{\" is never closed");
    expect_error("[Event \"a\"]\n\n1. e4 *\n\n[Event \"b\"]\n\n1. d4 *\n",
                 "line 5: a second game starts here; this version reads one game per file");
    expect_error("[Event broken]\n", "line 1: this header line is not in the form [Name \"value\"]");
    expect_error("[FEN \"nonsense\"]\n\n*", "the FEN header does not describe a playable position");
}

int main(void)
{
    test_move_generation();
    test_notation();
    test_opening_fixture();
    test_entry_order();
    test_same_moves();
    test_pgn_details();
    test_pgn_errors();

    if (failures) {
        printf("%d check(s) failed\n", failures);
        return 1;
    }
    printf("core tests passed\n");
    return 0;
}
