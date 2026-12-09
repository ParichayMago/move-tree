#include "tree.h"

#include <glib.h>
#include <string.h>

#define CURSOR_TAG "StudyCursor"
#define SWAP_BACK_TAG "StudySwapBack"
#define SWAP_INTO_TAG "StudySwapReply"
#define WRAP_COLUMN 80

/* ---- Tree ---------------------------------------------------------------- */

static void node_free(Node *node)
{
    for (int i = 0; i < node->n_children; i++)
        node_free(node->children[i]);
    g_free(node->children);
    g_free(node->comment_before);
    g_free(node->comment_after);
    g_free(node->nags);
    g_free(node);
}

Study *study_new(void)
{
    Study *study = g_new0(Study, 1);
    study->root = g_new0(Node, 1);
    position_start(&study->root->pos);
    study->result = g_strdup("*");
    return study;
}

void study_free(Study *study)
{
    if (!study)
        return;
    node_free(study->root);
    for (int i = 0; i < study->n_tags; i++) {
        g_free(study->tags[i].name);
        g_free(study->tags[i].value);
    }
    g_free(study->tags);
    g_free(study->result);
    g_free(study);
}

Node *node_add_move(Node *parent, Move move, bool *created)
{
    char san[SAN_MAX];
    Node *node;

    if (created)
        *created = false;
    for (int i = 0; i < parent->n_children; i++)
        if (move_equal(parent->children[i]->move, move))
            return parent->children[i];
    if (!move_to_san(&parent->pos, move, san))
        return NULL;

    node = g_new0(Node, 1);
    node->parent = parent;
    node->move = move;
    g_strlcpy(node->san, san, sizeof node->san);
    node->pos = parent->pos;
    make_move(&node->pos, move);

    parent->children = g_renew(Node *, parent->children, parent->n_children + 1);
    parent->children[parent->n_children++] = node;
    if (created)
        *created = true;
    return node;
}

int node_child_index(const Node *node)
{
    if (!node->parent)
        return -1;
    for (int i = 0; i < node->parent->n_children; i++)
        if (node->parent->children[i] == node)
            return i;
    return -1;
}

void node_delete(Node *node)
{
    Node *parent = node->parent;
    int index = node_child_index(node);

    if (!parent || index < 0)
        return;
    memmove(&parent->children[index], &parent->children[index + 1],
            sizeof(Node *) * (size_t)(parent->n_children - index - 1));
    parent->n_children--;
    if (parent->next > index)
        parent->next--;
    else if (parent->next == index)
        parent->next = 0;
    node_free(node);
}

Node *node_fork_behind(const Node *node)
{
    for (Node *n = node->parent; n; n = n->parent)
        if (n->n_children > 1)
            return n;
    return NULL;
}

Node *node_first_reply(const Node *node)
{
    const Node *reply = NULL;

    for (const Node *n = node; n->parent; n = n->parent)
        if (n->parent->n_children > 1)
            reply = n;
    return (Node *)reply;
}

Node *node_same_moves_from(const Node *node, const Node *from, Node *to)
{
    Node *before;

    if (node == from)
        return to;
    if (!node->parent)
        return NULL;
    before = node_same_moves_from(node->parent, from, to);
    for (int i = 0; before && i < before->n_children; i++)
        if (move_equal(before->children[i]->move, node->move))
            return before->children[i];
    return NULL;
}

int node_count_after(const Node *node)
{
    int count = 0;
    for (int i = 0; i < node->n_children; i++)
        count += 1 + node_count_after(node->children[i]);
    return count;
}

void node_label(const Node *node, char *out, int size)
{
    if (!node->parent)
        g_snprintf(out, (gulong)size, "Start");
    else
        g_snprintf(out, (gulong)size, "%d%s %s", node->parent->pos.fullmove,
                   node->parent->pos.side == WHITE ? "." : "...", node->san);
}

Node *study_default_cursor(const Study *study)
{
    Node *node = study->root;
    while (node->n_children == 1)
        node = node->children[0];
    return node;
}

/* ---- Reading PGN --------------------------------------------------------- */

typedef struct {
    const char *s;
    int line;
} Reader;

typedef struct {
    Node *tip;  /* last move of the line the variation interrupts */
    Node *base; /* node that line itself started from */
} Frame;

static char *fail(const Reader *r, const char *format, ...) G_GNUC_PRINTF(2, 3);

static char *fail(const Reader *r, const char *format, ...)
{
    va_list args;
    char *detail, *message;

    va_start(args, format);
    detail = g_strdup_vprintf(format, args);
    va_end(args);
    message = g_strdup_printf("line %d: %s", r->line, detail);
    g_free(detail);
    return message;
}

static void skip_space(Reader *r)
{
    while (*r->s && g_ascii_isspace(*r->s)) {
        if (*r->s == '\n')
            r->line++;
        r->s++;
    }
}

static void skip_to_line_end(Reader *r)
{
    while (*r->s && *r->s != '\n')
        r->s++;
}

static void append_text(char **target, const char *text)
{
    char *joined;
    if (!*text)
        return;
    if (!*target) {
        *target = g_strdup(text);
        return;
    }
    joined = g_strconcat(*target, " ", text, NULL);
    g_free(*target);
    *target = joined;
}

static void add_tag(Study *study, const char *name, const char *value)
{
    study->tags = g_renew(Tag, study->tags, study->n_tags + 1);
    study->tags[study->n_tags].name = g_strdup(name);
    study->tags[study->n_tags].value = g_strdup(value);
    study->n_tags++;
}

static const char *find_tag(const Study *study, const char *name)
{
    for (int i = 0; i < study->n_tags; i++)
        if (strcmp(study->tags[i].name, name) == 0)
            return study->tags[i].value;
    return NULL;
}

static void remove_tag(Study *study, const char *name)
{
    for (int i = 0; i < study->n_tags; i++) {
        if (strcmp(study->tags[i].name, name) != 0)
            continue;
        g_free(study->tags[i].name);
        g_free(study->tags[i].value);
        memmove(&study->tags[i], &study->tags[i + 1],
                sizeof(Tag) * (size_t)(study->n_tags - i - 1));
        study->n_tags--;
        i--;
    }
}

static char *read_tags(Reader *r, Study *study)
{
    for (;;) {
        GString *name, *value;

        skip_space(r);
        if (*r->s != '[')
            return NULL;
        r->s++;

        name = g_string_new(NULL);
        while (g_ascii_isalnum(*r->s) || *r->s == '_')
            g_string_append_c(name, *r->s++);
        while (*r->s == ' ' || *r->s == '\t')
            r->s++;
        if (!name->len || *r->s != '"') {
            g_string_free(name, TRUE);
            return fail(r, "this header line is not in the form [Name \"value\"]");
        }
        r->s++;

        value = g_string_new(NULL);
        while (*r->s && *r->s != '"' && *r->s != '\n') {
            if (*r->s == '\\' && (r->s[1] == '"' || r->s[1] == '\\'))
                r->s++;
            g_string_append_c(value, *r->s++);
        }
        if (*r->s == '"')
            r->s++;
        while (*r->s == ' ' || *r->s == '\t')
            r->s++;
        if (*r->s != ']') {
            g_string_free(name, TRUE);
            g_string_free(value, TRUE);
            return fail(r, "this header line is not in the form [Name \"value\"]");
        }
        r->s++;

        add_tag(study, name->str, value->str);
        g_string_free(name, TRUE);
        g_string_free(value, TRUE);
    }
}

/* "1-0", "0-1", "1/2-1/2" or "*" standing alone; returns its length or 0. */
static size_t result_token(const char *s)
{
    static const char *const results[] = {"1/2-1/2", "1-0", "0-1", "*"};
    for (size_t i = 0; i < G_N_ELEMENTS(results); i++) {
        size_t len = strlen(results[i]);
        if (strncmp(s, results[i], len) == 0 && (!s[len] || g_ascii_isspace(s[len])))
            return len;
    }
    return 0;
}

static const char *suffix_nag(const char *suffix)
{
    static const char *const table[][2] = {
        {"!", "$1"}, {"?", "$2"}, {"!!", "$3"}, {"??", "$4"}, {"!?", "$5"}, {"?!", "$6"},
    };
    for (size_t i = 0; i < G_N_ELEMENTS(table); i++)
        if (strcmp(suffix, table[i][0]) == 0)
            return table[i][1];
    return NULL;
}

static char *read_moves(Reader *r, Study *study)
{
    GArray *stack = g_array_new(FALSE, FALSE, sizeof(Frame));
    Node *cur = study->root, *base = study->root;
    char *pending_before = NULL, *error = NULL;
    const char *text_start = r->s;
    bool finished = false;

    while (!finished && !error) {
        char c;

        skip_space(r);
        c = *r->s;
        if (!c)
            break;

        if (c == '{') {
            const char *end = strchr(r->s, '}');
            char *raw, **words, *comment;
            if (!end) {
                error = fail(r, "the comment that starts with \"{\" is never closed");
                break;
            }
            raw = g_strndup(r->s + 1, (gsize)(end - r->s - 1));
            for (const char *p = r->s; p < end; p++)
                if (*p == '\n')
                    r->line++;
            r->s = end + 1;
            words = g_strsplit_set(raw, " \t\r\n", -1);
            comment = NULL;
            for (char **w = words; *w; w++)
                append_text(&comment, *w);
            if (comment) {
                if (cur != base)
                    append_text(&cur->comment_after, comment);
                else if (stack->len == 0)
                    append_text(&study->root->comment_after, comment);
                else
                    append_text(&pending_before, comment);
            }
            g_free(comment);
            g_strfreev(words);
            g_free(raw);
        } else if (c == ';' || (c == '%' && (r->s == text_start || r->s[-1] == '\n'))) {
            skip_to_line_end(r);
        } else if (c == '(') {
            Frame frame = {cur, base};
            if (cur == base) {
                error = fail(r, "\"(\" starts an alternative, but no move comes before it");
                break;
            }
            g_array_append_val(stack, frame);
            cur = base = cur->parent;
            r->s++;
        } else if (c == ')') {
            Frame frame;
            if (stack->len == 0) {
                error = fail(r, "\")\" has no matching \"(\"");
                break;
            }
            frame = g_array_index(stack, Frame, stack->len - 1);
            g_array_set_size(stack, stack->len - 1);
            cur = frame.tip;
            base = frame.base;
            g_clear_pointer(&pending_before, g_free);
            r->s++;
        } else if (c == '$') {
            const char *start = r->s++;
            char *nag;
            while (g_ascii_isdigit(*r->s))
                r->s++;
            nag = g_strndup(start, (gsize)(r->s - start));
            if (cur != base && nag[1])
                append_text(&cur->nags, nag);
            g_free(nag);
        } else if (c == '[') {
            error = fail(r, "a second game starts here; this version reads one game per file");
        } else if (result_token(r->s)) {
            size_t len = result_token(r->s);
            g_free(study->result);
            study->result = g_strndup(r->s, len);
            r->s += len;
            finished = true;
        } else if (g_ascii_isdigit(c) || c == '.') {
            /* Move numbers carry no information the tree doesn't already have. */
            while (g_ascii_isdigit(*r->s))
                r->s++;
            while (*r->s == '.')
                r->s++;
        } else {
            const char *start = r->s;
            char *token, *suffix;
            Move move;
            Node *node;
            bool created;

            while (*r->s && !g_ascii_isspace(*r->s) && !strchr("(){};$[", *r->s))
                r->s++;
            token = g_strndup(start, (gsize)(r->s - start));
            suffix = token + strlen(token);
            while (suffix > token && (suffix[-1] == '!' || suffix[-1] == '?'))
                suffix--;

            if (!move_from_san(&cur->pos, token, &move)) {
                char where[32];
                node_label(cur, where, sizeof where);
                if (cur->parent)
                    error = fail(r, "\"%s\" is not a legal move after %s", token, where);
                else
                    error = fail(r, "\"%s\" is not a legal first move", token);
                g_free(token);
                break;
            }
            node = node_add_move(cur, move, &created);
            if (created && pending_before) {
                node->comment_before = pending_before;
                pending_before = NULL;
            }
            if (suffix_nag(suffix))
                append_text(&node->nags, suffix_nag(suffix));
            g_free(token);
            cur = node;
        }
    }

    if (!error && stack->len > 0)
        error = fail(r, "a \"(\" is never closed with \")\"");
    if (!error) {
        skip_space(r);
        if (*r->s)
            error = fail(r, "a second game starts here; this version reads one game per file");
    }
    g_free(pending_before);
    g_array_free(stack, TRUE);
    return error;
}

/*
 * The move reached from the start by the moves named, e.g. "e4 e5 Nf3". Where they
 * stop matching the study, the last move that did match, or NULL if `exact`.
 */
static Node *follow_path(const Study *study, const char *path, bool exact)
{
    char **moves = g_strsplit(path, " ", -1);
    Node *node = study->root;

    for (char **m = moves; *m && node; m++) {
        Node *match = NULL;
        for (int i = 0; i < node->n_children; i++)
            if (strcmp(node->children[i]->san, *m) == 0)
                match = node->children[i];
        if (!match) {
            if (exact)
                node = NULL;
            break;
        }
        node = match;
    }
    g_strfreev(moves);
    return node;
}

Study *study_parse(const char *text, char **error)
{
    Study *study = study_new();
    Reader r = {text, 1};
    char *problem;
    const char *fen, *cursor;

    if (g_str_has_prefix(r.s, "\xEF\xBB\xBF"))
        r.s += 3;

    problem = read_tags(&r, study);
    fen = find_tag(study, "FEN");
    if (!problem && fen && !position_from_fen(&study->root->pos, fen))
        problem = g_strdup("the FEN header does not describe a playable position");
    if (!problem)
        problem = read_moves(&r, study);
    if (problem) {
        if (error)
            *error = problem;
        else
            g_free(problem);
        study_free(study);
        return NULL;
    }

    cursor = find_tag(study, CURSOR_TAG);
    if (cursor) {
        study->saved_cursor = follow_path(study, cursor, false);
        remove_tag(study, CURSOR_TAG);
    }
    if (find_tag(study, SWAP_BACK_TAG) && find_tag(study, SWAP_INTO_TAG)) {
        study->swap_back = follow_path(study, find_tag(study, SWAP_BACK_TAG), true);
        study->swap_into = follow_path(study, find_tag(study, SWAP_INTO_TAG), true);
        if (!study->swap_back || !study->swap_into)
            study->swap_back = study->swap_into = NULL;
    }
    remove_tag(study, SWAP_BACK_TAG);
    remove_tag(study, SWAP_INTO_TAG);
    return study;
}

Study *study_load(const char *path, char **error)
{
    char *text = NULL;
    GError *gerror = NULL;
    Study *study;

    if (!g_file_get_contents(path, &text, NULL, &gerror)) {
        if (error)
            *error = g_strdup(gerror->message);
        g_error_free(gerror);
        return NULL;
    }
    study = study_parse(text, error);
    g_free(text);
    return study;
}

/* ---- Writing PGN --------------------------------------------------------- */

typedef struct {
    GPtrArray *words;
    bool glue; /* the next token joins the previous word, as after "(" */
} Writer;

static void emit(Writer *w, const char *token)
{
    if (w->glue && w->words->len > 0) {
        GString *last = g_ptr_array_index(w->words, w->words->len - 1);
        g_string_append(last, token);
    } else {
        g_ptr_array_add(w->words, g_string_new(token));
    }
    w->glue = false;
}

static void emit_comment(Writer *w, const char *comment)
{
    char *text = g_strdup_printf("{%s}", comment);
    emit(w, text);
    g_free(text);
}

static void write_move(Writer *w, const Node *node, bool numbered)
{
    const Position *before = &node->parent->pos;
    char number[16];

    if (node->comment_before)
        emit_comment(w, node->comment_before);
    if (before->side == WHITE || numbered) {
        g_snprintf(number, sizeof number, "%d%s", before->fullmove,
                   before->side == WHITE ? "." : "...");
        emit(w, number);
    }
    emit(w, node->san);
    if (node->nags)
        emit(w, node->nags);
    if (node->comment_after)
        emit_comment(w, node->comment_after);
}

static void write_line(Writer *w, const Node *from, bool numbered)
{
    const Node *node = from;

    while (node->n_children > 0) {
        const Node *main_move = node->children[0];

        write_move(w, main_move, numbered);
        numbered = main_move->comment_after != NULL;
        for (int i = 1; i < node->n_children; i++) {
            const Node *other = node->children[i];
            emit(w, "(");
            w->glue = true;
            write_move(w, other, true);
            write_line(w, other, other->comment_after != NULL);
            w->glue = true;
            emit(w, ")");
            numbered = true;
        }
        node = main_move;
    }
}

static void append_tag(GString *out, const char *name, const char *value)
{
    g_string_append_printf(out, "[%s \"", name);
    for (const char *c = value; *c; c++) {
        if (*c == '"' || *c == '\\')
            g_string_append_c(out, '\\');
        g_string_append_c(out, *c);
    }
    g_string_append(out, "\"]\n");
}

/* Records a move as the moves that lead to it from the start. */
static void append_path_tag(GString *out, const char *name, const Node *node)
{
    GString *path = g_string_new(NULL);

    for (const Node *n = node; n->parent; n = n->parent) {
        if (path->len)
            g_string_prepend_c(path, ' ');
        g_string_prepend(path, n->san);
    }
    append_tag(out, name, path->str);
    g_string_free(path, TRUE);
}

char *study_to_pgn(const Study *study, const Node *cursor)
{
    static const char *const roster[][2] = {
        {"Event", "?"}, {"Site", "?"}, {"Date", "????.??.??"}, {"Round", "?"},
        {"White", "?"}, {"Black", "?"}, {"Result", "*"},
    };
    GString *out = g_string_new(NULL);
    Writer w = {g_ptr_array_new(), false};
    int column = 0;

    if (study->n_tags == 0) {
        for (size_t i = 0; i < G_N_ELEMENTS(roster); i++)
            append_tag(out, roster[i][0], roster[i][1]);
    }
    for (int i = 0; i < study->n_tags; i++)
        append_tag(out, study->tags[i].name, study->tags[i].value);
    if (cursor && cursor->parent)
        append_path_tag(out, CURSOR_TAG, cursor);
    if (study->swap_back && study->swap_into) {
        append_path_tag(out, SWAP_BACK_TAG, study->swap_back);
        append_path_tag(out, SWAP_INTO_TAG, study->swap_into);
    }
    g_string_append_c(out, '\n');

    if (study->root->comment_after)
        emit_comment(&w, study->root->comment_after);
    write_line(&w, study->root, true);
    emit(&w, study->result);

    for (guint i = 0; i < w.words->len; i++) {
        GString *word = g_ptr_array_index(w.words, i);
        int width = (int)g_utf8_strlen(word->str, -1);
        if (column > 0 && column + 1 + width > WRAP_COLUMN) {
            g_string_append_c(out, '\n');
            column = 0;
        } else if (column > 0) {
            g_string_append_c(out, ' ');
            column++;
        }
        g_string_append(out, word->str);
        column += width;
        g_string_free(word, TRUE);
    }
    g_string_append_c(out, '\n');
    g_ptr_array_free(w.words, TRUE);
    return g_string_free(out, FALSE);
}

bool study_save(const Study *study, const Node *cursor, const char *path, char **error)
{
    char *text = study_to_pgn(study, cursor);
    GError *gerror = NULL;
    bool ok = g_file_set_contents(path, text, -1, &gerror);

    if (!ok) {
        if (error)
            *error = g_strdup(gerror->message);
        g_error_free(gerror);
    }
    g_free(text);
    return ok;
}
