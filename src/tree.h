#ifndef TREE_H
#define TREE_H

#include <stdbool.h>

#include "chess.h"

/*
 * A study is a tree of moves. Each node is the position reached by one move;
 * a node's first child continues its line and any further children are the
 * other moves tried from the same position.
 */
typedef struct Node Node;
struct Node {
    Node *parent;
    Node **children;
    int n_children;
    int next; /* child that stepping forward follows: the one last visited */
    Move move;
    char san[SAN_MAX];
    Position pos;
    /* Annotations from the file, kept so that saving does not drop them. */
    char *comment_before;
    char *comment_after;
    char *nags;
};

typedef struct {
    char *name;
    char *value;
} Tag;

typedef struct {
    Node *root;
    Tag *tags;
    int n_tags;
    char *result;
    Node *saved_cursor; /* where the study was last left, if the file says */
    /*
     * The place left by swapping to another reply, to swap back to, and the reply
     * that was swapped to. Both or neither; kept in the file with the study.
     */
    Node *swap_back, *swap_into;
} Study;

Study *study_new(void);
void study_free(Study *study);

/* On failure returns NULL and sets *error to a message the caller frees. */
Study *study_parse(const char *text, char **error);
Study *study_load(const char *path, char **error);

/*
 * The cursor, when given, is recorded so the study reopens at that move. So is the
 * place to swap back to, when the study has one.
 */
char *study_to_pgn(const Study *study, const Node *cursor);
bool study_save(const Study *study, const Node *cursor, const char *path, char **error);

/* Where to open a study that has no recorded place: its first fork, else its end. */
Node *study_default_cursor(const Study *study);

/*
 * Plays a move from a node. A move already tried there is returned as is;
 * a new one is added after the existing ones, which are left untouched.
 * Returns NULL if the move is not legal.
 */
Node *node_add_move(Node *parent, Move move, bool *created);

/* Removes a move and everything after it. The root cannot be deleted. */
void node_delete(Node *node);

/* The nearest earlier position from which more than one move was tried, or NULL. */
Node *node_fork_behind(const Node *node);

/*
 * Of the moves tried from the first fork on the way from the start to a node, the
 * one the node's line goes through: the node itself when it is one of them. Forks
 * further down belong to that move's own lines. NULL when no fork lies behind.
 */
Node *node_first_reply(const Node *node);

/*
 * The move reached from `to` by the same moves that lead from `from` down to
 * `node`, which is `to` itself when `node` is `from`. NULL unless every one of
 * them has been tried there.
 */
Node *node_same_moves_from(const Node *node, const Node *from, Node *to);

int node_child_index(const Node *node);
int node_count_after(const Node *node);

/* "3. Bc4" or "3... Bc5"; the root is "Start". */
void node_label(const Node *node, char *out, int size);

#endif
