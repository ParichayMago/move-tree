#include <glib-unix.h>
#include <gtk/gtk.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "chess.h"
#include "tree.h"

#define DEFAULT_STUDY "study.pgn"
#define STARTER_STUDY "fixtures/opening.pgn"

/*
 * Two things are pointed out, in colours that are never shared: gold is the move
 * that led to the position on the board, green is the move about to be played.
 * Grey says which of the moves tried from a position is saved as the main line,
 * and looks the same whichever of them is gold or green at the time.
 */
#define MARK_ON_LIGHT "#f8dc4e"
#define MARK_ON_DARK "#e9c22e"
#define MARK_EDGE "#8a5d00"
#define REPLY_GREEN "#1f7a38"
#define MAIN_GREY "#6a6e73"

#define BOARD_MARGIN 12
#define DRAG_THRESHOLD 4.0
#define MAX_INDENT 6

typedef struct {
    int start, end;
    Node *node;
} Span;

typedef struct {
    Study *study;
    Node *cur;
    Node *opened_at, *opened_swap_back, *opened_swap_into; /* as the file has them */
    char *path;
    bool unsaved; /* the tree has changes that are not in the file yet */
    bool terminating;
    /* For the swap key, by fork: the reply last stood in, and the one before it. */
    GHashTable *reply_in, *reply_before;
    char *message;
    char *save_error;

    GtkWidget *window, *board, *title, *title_mark, *status, *feedback;
    GtkWidget *choices, *tried_section, *tried_keys, *tried_box, *next_keys, *next_box, *next_hint;
    GtkWidget *shown_choice; /* row to keep in view when the choices scroll */
    guint reveal_source;
    GtkWidget *moves_view;
    GtkWidget *btn_start, *btn_fork, *btn_back, *btn_forward, *btn_end, *btn_delete;
    GArray *spans;
    bool list_stale, list_break, list_space;
    Node *clicked;

    bool flipped;
    int selected;
    Move targets[64];
    int n_targets;
    bool pressing, dragging, deselect_on_release;
    double press_x, press_y, pointer_x, pointer_y;
    bool promoting;
    int promo_from, promo_to;

    double board_x, board_y, square;
    bool trace;
} App;

static const int promo_order[4] = {QUEEN, KNIGHT, ROOK, BISHOP};

static void refresh(App *app);

/* ---- Study state --------------------------------------------------------- */

static void set_message(App *app, char *message)
{
    g_free(app->message);
    app->message = message;
}

static void save(App *app)
{
    char *error = NULL;

    g_clear_pointer(&app->save_error, g_free);
    if (study_save(app->study, app->cur, app->path, &error)) {
        app->unsaved = false;
        app->opened_at = app->cur;
        app->opened_swap_back = app->study->swap_back;
        app->opened_swap_into = app->study->swap_into;
    } else {
        app->save_error = g_strdup_printf(
            "Couldn't save to %s (%s). Your moves are only in this window for now.",
            app->path, error);
        g_free(error);
    }
}

static void clear_selection(App *app)
{
    app->selected = -1;
    app->n_targets = 0;
    app->pressing = app->dragging = app->deselect_on_release = false;
    app->promoting = false;
}

static bool is_within(const Node *node, const Node *line)
{
    for (; node; node = node->parent)
        if (node == line)
            return true;
    return false;
}

/*
 * Records which reply at the first fork the board now stands in, and keeps the
 * different one it stood in before: that is the reply the swap key goes to.
 */
static void note_reply(App *app, Node *node)
{
    Node *reply = node_first_reply(node), *last;

    if (!reply)
        return;
    last = g_hash_table_lookup(app->reply_in, reply->parent);
    if (last && last != reply)
        g_hash_table_insert(app->reply_before, reply->parent, last);
    g_hash_table_insert(app->reply_in, reply->parent, reply);
}

static gboolean reply_is_within(gpointer fork, gpointer reply, gpointer line)
{
    return is_within(fork, line) || is_within(reply, line);
}

static void forget_swap(App *app)
{
    app->study->swap_back = app->study->swap_into = NULL;
}

static void forget_replies_within(App *app, Node *line)
{
    Study *study = app->study;

    g_hash_table_foreach_remove(app->reply_in, reply_is_within, line);
    g_hash_table_foreach_remove(app->reply_before, reply_is_within, line);
    if (study->swap_back && (is_within(study->swap_back, line) || is_within(study->swap_into, line)))
        forget_swap(app);
}

/* Whether the place the study would reopen at differs from the one in the file. */
static bool place_changed(const App *app)
{
    return app->cur != app->opened_at || app->study->swap_back != app->opened_swap_back ||
           app->study->swap_into != app->opened_swap_into;
}

/* Goes to a move and remembers the way, so stepping forward later retraces it. */
static void visit(App *app, Node *node)
{
    for (Node *n = node; n->parent; n = n->parent)
        n->parent->next = node_child_index(n);
    app->cur = node;
    note_reply(app, node);
    /* The place to swap back to lasts until the board stands in some other reply. */
    if (node_first_reply(node) && node_first_reply(node) != app->study->swap_into)
        forget_swap(app);
    clear_selection(app);
}

static void go_to(App *app, Node *node)
{
    set_message(app, NULL);
    visit(app, node);
    refresh(app);
}

static Node *next_of(const Node *node)
{
    if (node->n_children == 0)
        return NULL;
    return node->children[CLAMP(node->next, 0, node->n_children - 1)];
}

static void go_back(App *app)
{
    if (app->cur->parent)
        go_to(app, app->cur->parent);
}

static void go_forward(App *app)
{
    if (next_of(app->cur))
        go_to(app, next_of(app->cur));
}

static void go_start(App *app)
{
    go_to(app, app->study->root);
}

/* Back to the nearest position that offers a choice, ready to pick another move there. */
static void go_fork(App *app)
{
    Node *fork = node_fork_behind(app->cur);

    if (fork) {
        go_to(app, fork);
    } else {
        set_message(app, g_strdup("There is no earlier position with more than one move."));
        refresh(app);
    }
}

static void go_end(App *app)
{
    Node *node = app->cur;
    while (next_of(node))
        node = next_of(node);
    go_to(app, node);
}

/* Flips between the moves tried from one position. */
static void switch_choice(App *app, int step)
{
    Node *cur = app->cur, *parent = cur->parent;

    if (parent && parent->n_children > 1) {
        int count = parent->n_children;
        go_to(app, parent->children[(node_child_index(cur) + step + count) % count]);
    } else if (cur->n_children > 1) {
        cur->next = (CLAMP(cur->next, 0, cur->n_children - 1) + step + cur->n_children) %
                    cur->n_children;
        clear_selection(app);
        refresh(app);
    }
}

/* The first move on the way down from `from` to `node` that `to` has no counterpart of. */
static const Node *first_missing_under(const Node *node, const Node *from, Node *to)
{
    const Node *missing = NULL;

    for (const Node *n = node; n != from; n = n->parent)
        if (!node_same_moves_from(n, from, to))
            missing = n;
    return missing;
}

/*
 * Changes places with another reply at the first fork behind, from that reply or
 * from anywhere in its lines: to the same moves in the other reply where it has
 * them, and to the reply itself where it does not. The move it was pressed on is
 * kept, and the next press returns there from wherever the board has got to in
 * the other reply. The other reply is the one last stood in, or the next in the
 * list before there has been one. Each press says where it went, or why not.
 */
static void swap_reply(App *app)
{
    Study *study = app->study;
    Node *from = app->cur, *here = node_first_reply(from), *fork, *other, *target;
    Node *back = study->swap_back, *back_reply = back ? node_first_reply(back) : NULL;
    char to[32], reply[32];

    if (!here) {
        set_message(app, g_strdup(from->n_children > 1
                                      ? "S swaps the reply you are in. Step into one of these first."
                                      : "Nothing to swap: no other reply has been tried on the "
                                        "way here."));
        refresh(app);
        return;
    }
    fork = here->parent;
    forget_swap(app);
    if (back_reply && back_reply != here && back_reply->parent == fork) {
        node_label(back, to, sizeof to);
        node_label(back_reply, reply, sizeof reply);
        set_message(app, back == back_reply ? g_strdup_printf("Back on %s.", to)
                                            : g_strdup_printf("Back on %s under %s.", to, reply));
        visit(app, back);
        refresh(app);
        return;
    }

    other = g_hash_table_lookup(app->reply_before, fork);
    if (!other || other == here || other->parent != fork)
        other = fork->children[(node_child_index(here) + 1) % fork->n_children];
    target = node_same_moves_from(from, here, other);
    node_label(other, reply, sizeof reply);
    if (target == other) {
        set_message(app, g_strdup_printf("Swapped to %s.", reply));
    } else if (target) {
        node_label(target, to, sizeof to);
        set_message(app, g_strdup_printf("Swapped to %s under %s.", to, reply));
    } else {
        const Node *missing = first_missing_under(from, here, other);
        char lacks[32], after[48] = "";

        node_label(missing, lacks, sizeof lacks);
        if (missing->parent != here) {
            node_label(missing->parent, to, sizeof to);
            g_snprintf(after, sizeof after, " after %s", to);
        }
        node_label(from, to, sizeof to);
        set_message(app, g_strdup_printf("%s has no %s%s, so you are on %s itself. "
                                         "Press S to go back to %s.",
                                         reply, lacks, after, reply, to));
        target = other;
    }
    visit(app, target);
    study->swap_back = from;
    study->swap_into = other;
    refresh(app);
}

static char *list_of_labels(Node **nodes, int count)
{
    GString *text = g_string_new(NULL);
    char label[32];

    for (int i = 0; i < count; i++) {
        node_label(nodes[i], label, sizeof label);
        if (i > 0)
            g_string_append(text, i == count - 1 ? " and " : ", ");
        g_string_append(text, label);
    }
    return g_string_free(text, FALSE);
}

static void play_move(App *app, Move move)
{
    Node *parent = app->cur, *node;
    int others = parent->n_children;
    bool created;

    node = node_add_move(parent, move, &created);
    if (!node)
        return;

    set_message(app, NULL);
    if (created && others > 0) {
        char label[32], *kept;
        node_label(node, label, sizeof label);
        if (others <= 3) {
            char *names = list_of_labels(parent->children, others);
            kept = g_strdup_printf("%s %s kept", names, others == 1 ? "is" : "are");
            g_free(names);
        } else {
            kept = g_strdup_printf("the other %d moves are kept", others);
        }
        set_message(app, g_strdup_printf("Added %s as another option here; %s.", label, kept));
        g_free(kept);
    }

    visit(app, node);
    if (created) {
        app->list_stale = true;
        app->unsaved = true;
        save(app);
    }
    refresh(app);
}

/* Runs a modal question. Being told to quit meanwhile destroys the dialog under us. */
static int run_dialog(GtkWidget *dialog)
{
    int response;

    g_object_add_weak_pointer(G_OBJECT(dialog), (gpointer *)&dialog);
    response = gtk_dialog_run(GTK_DIALOG(dialog));
    if (dialog) {
        g_object_remove_weak_pointer(G_OBJECT(dialog), (gpointer *)&dialog);
        gtk_widget_destroy(dialog);
    }
    return response;
}

static void delete_current(App *app)
{
    Node *node = app->cur, *parent = node->parent;
    char label[32];
    int after;

    if (!parent)
        return;
    node_label(node, label, sizeof label);
    after = node_count_after(node);

    if (after > 0) {
        GtkWidget *dialog = gtk_message_dialog_new(
            GTK_WINDOW(app->window), GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
            GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE,
            after == 1 ? "Delete %s and the move after it?"
                       : "Delete %s and the %d moves after it?",
            label, after);
        GtkWidget *confirm;

        gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog),
                                                 "This can't be undone.");
        gtk_dialog_add_button(GTK_DIALOG(dialog), "Cancel", GTK_RESPONSE_CANCEL);
        confirm = gtk_dialog_add_button(GTK_DIALOG(dialog), "Delete", GTK_RESPONSE_ACCEPT);
        gtk_style_context_add_class(gtk_widget_get_style_context(confirm), "destructive-action");
        gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_CANCEL);
        if (run_dialog(dialog) != GTK_RESPONSE_ACCEPT)
            return;
    }

    forget_replies_within(app, node);
    node_delete(node);
    app->cur = parent;
    note_reply(app, parent);
    clear_selection(app);
    app->list_stale = true;
    if (after == 0)
        set_message(app, g_strdup_printf("Deleted %s.", label));
    else
        set_message(app, g_strdup_printf("Deleted %s and the %d move%s after it.", label, after,
                                         after == 1 ? "" : "s"));
    app->unsaved = true;
    save(app);
    refresh(app);
}

/* ---- Board --------------------------------------------------------------- */

static void board_geometry(App *app)
{
    int width = gtk_widget_get_allocated_width(app->board);
    int height = gtk_widget_get_allocated_height(app->board);
    double side = MIN(width, height) - 2 * BOARD_MARGIN;
    double x, y, square = MAX(floor(side / 8), 8);

    x = floor((width - square * 8) / 2);
    y = floor((height - square * 8) / 2);
    if (app->trace && (x != app->board_x || y != app->board_y || square != app->square)) {
        int wx = 0, wy = 0;
        gtk_widget_translate_coordinates(app->board, app->window, (int)x, (int)y, &wx, &wy);
        printf("board %d %d %d\n", wx, wy, (int)square);
        gtk_widget_translate_coordinates(app->btn_fork, app->window,
                                         gtk_widget_get_allocated_width(app->btn_fork) / 2,
                                         gtk_widget_get_allocated_height(app->btn_fork) / 2,
                                         &wx, &wy);
        printf("fork-button %d %d\n", wx, wy);
        fflush(stdout);
    }
    app->board_x = x;
    app->board_y = y;
    app->square = square;
}

static void square_cell(const App *app, int sq, int *col, int *row)
{
    *col = app->flipped ? 7 - SQ_FILE(sq) : SQ_FILE(sq);
    *row = app->flipped ? SQ_RANK(sq) : 7 - SQ_RANK(sq);
}

static void square_origin(const App *app, int sq, double *x, double *y)
{
    int col, row;
    square_cell(app, sq, &col, &row);
    *x = app->board_x + col * app->square;
    *y = app->board_y + row * app->square;
}

static int square_at(const App *app, double x, double y)
{
    int col = (int)floor((x - app->board_x) / app->square);
    int row = (int)floor((y - app->board_y) / app->square);

    if (col < 0 || col > 7 || row < 0 || row > 7)
        return -1;
    return app->flipped ? SQ(7 - col, row) : SQ(col, 7 - row);
}

/* The promotion choices run from the promotion square towards the middle. */
static int promo_square(const App *app, int index)
{
    int file = SQ_FILE(app->promo_to), rank = SQ_RANK(app->promo_to);
    return SQ(file, rank == 7 ? 7 - index : index);
}

static bool is_target(const App *app, int sq)
{
    for (int i = 0; i < app->n_targets; i++)
        if (app->targets[i].to == sq)
            return true;
    return false;
}

static void select_square(App *app, int sq)
{
    Move moves[MAX_MOVES];
    int count = legal_moves(&app->cur->pos, moves);

    app->selected = sq;
    app->n_targets = 0;
    for (int i = 0; i < count; i++)
        if (moves[i].from == sq && app->n_targets < (int)G_N_ELEMENTS(app->targets))
            app->targets[app->n_targets++] = moves[i];
}

static void try_move(App *app, int from, int to)
{
    for (int i = 0; i < app->n_targets; i++) {
        Move move = app->targets[i];
        if (move.from != from || move.to != to)
            continue;
        if (move.promo) {
            app->promoting = true;
            app->promo_from = from;
            app->promo_to = to;
            app->pressing = app->dragging = false;
            gtk_widget_queue_draw(app->board);
        } else {
            play_move(app, move);
        }
        return;
    }
}

static void set_color(cairo_t *cr, double r, double g, double b, double a)
{
    cairo_set_source_rgba(cr, r, g, b, a);
}

static void draw_piece(cairo_t *cr, int piece, double cx, double cy, double size, double alpha)
{
    /* The filled chess glyphs, used for both sides so their shapes match. */
    static const char *const glyphs[] = {
        "", "\u265F", "\u265E", "\u265D", "\u265C", "\u265B", "\u265A",
    };
    PangoLayout *layout = pango_cairo_create_layout(cr);
    PangoFontDescription *font = pango_font_description_from_string("DejaVu Sans");
    PangoRectangle ink, box;
    int type = PIECE_TYPE(piece);
    double x, y;

    pango_font_description_set_absolute_size(font, size * 0.82 * PANGO_SCALE);
    pango_layout_set_font_description(layout, font);
    pango_layout_set_text(layout, glyphs[type], -1);
    pango_layout_get_extents(layout, &ink, &box);
    x = cx - (ink.x + ink.width / 2.0) / PANGO_SCALE;
    y = cy - (box.y + box.height / 2.0) / PANGO_SCALE;

    cairo_push_group(cr);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    cairo_move_to(cr, x, y);
    pango_cairo_layout_path(cr, layout);
    if (PIECE_COLOR(piece) == WHITE) {
        set_color(cr, 0.13, 0.12, 0.11, 1);
        cairo_set_line_width(cr, size * 0.055);
        cairo_stroke_preserve(cr);
        set_color(cr, 1, 1, 1, 1);
        cairo_fill(cr);
    } else {
        set_color(cr, 1, 1, 1, 0.75);
        cairo_set_line_width(cr, size * 0.035);
        cairo_stroke_preserve(cr);
        set_color(cr, 0.13, 0.12, 0.11, 1);
        cairo_fill(cr);
    }
    cairo_pop_group_to_source(cr);
    cairo_paint_with_alpha(cr, alpha);

    pango_font_description_free(font);
    g_object_unref(layout);
}

static void set_hex(cairo_t *cr, const char *hex, double alpha)
{
    GdkRGBA color;

    gdk_rgba_parse(&color, hex);
    cairo_set_source_rgba(cr, color.red, color.green, color.blue, alpha);
}

/* How a square takes part in the move that led to the position on the board. */
enum { MARK_NONE, MARK_DEPARTED, MARK_ARRIVED };

/* Widths of the dark outer edge, the gold band and the dark inner line of the mark. */
static void mark_widths(double size, double *edge, double *band, double *line)
{
    *edge = MAX(2.0, floor(size * 0.05));
    *band = MAX(3.0, floor(size * 0.075));
    *line = MAX(1.0, floor(size * 0.02));
}

static void stroke_inset(cairo_t *cr, double x, double y, double size, double inset, double width)
{
    cairo_set_line_width(cr, width);
    cairo_rectangle(cr, x + inset + width / 2, y + inset + width / 2, size - 2 * inset - width,
                    size - 2 * inset - width);
    cairo_stroke(cr);
}

/*
 * The piece's arrival square is solid gold; the square it left is a gold outline
 * around the untouched square. Both carry the same dark edge, which is what keeps
 * the outline legible where gold alone is too close to the square's own colour.
 */
static void draw_last_move_mark(cairo_t *cr, double x, double y, double size, int mark, bool light)
{
    double edge, band, line;

    mark_widths(size, &edge, &band, &line);
    if (mark == MARK_ARRIVED) {
        set_hex(cr, light ? MARK_ON_LIGHT : MARK_ON_DARK, 1);
        cairo_rectangle(cr, x, y, size, size);
        cairo_fill(cr);
    } else {
        set_hex(cr, MARK_ON_LIGHT, 1);
        stroke_inset(cr, x, y, size, edge, band);
        set_hex(cr, MARK_EDGE, 1);
        stroke_inset(cr, x, y, size, edge + band, line);
    }
    set_hex(cr, MARK_EDGE, 1);
    stroke_inset(cr, x, y, size, 0, edge);
}

static void draw_coordinate(cairo_t *cr, const char *text, double x, double y, double size,
                            bool right_bottom, bool on_light, int mark)
{
    PangoLayout *layout = pango_cairo_create_layout(cr);
    PangoFontDescription *font = pango_font_description_from_string("Sans Bold");
    int width, height;
    double pad = size * 0.05;

    if (mark == MARK_DEPARTED) {
        /* Keep the label inside the outline instead of under it. */
        double edge, band, line;
        mark_widths(size, &edge, &band, &line);
        pad = edge + band + line + size * 0.02;
    }

    pango_font_description_set_absolute_size(font, size * 0.16 * PANGO_SCALE);
    pango_layout_set_font_description(layout, font);
    pango_layout_set_text(layout, text, -1);
    pango_layout_get_pixel_size(layout, &width, &height);
    if (mark == MARK_ARRIVED)
        set_hex(cr, MARK_EDGE, 1);
    else if (on_light)
        set_color(cr, 0.71, 0.53, 0.39, 1);
    else
        set_color(cr, 0.94, 0.85, 0.71, 1);
    if (right_bottom)
        cairo_move_to(cr, x + size - width - pad, y + size - height - pad / 2);
    else
        cairo_move_to(cr, x + pad, y + pad / 2);
    pango_cairo_show_layout(cr, layout);
    pango_font_description_free(font);
    g_object_unref(layout);
}

static void draw_arrow(cairo_t *cr, const App *app, Move move, bool followed)
{
    double s = app->square, x1, y1, x2, y2, length, ux, uy, px, py;
    double shaft = s * (followed ? 0.085 : 0.06), head = s * 0.34, wing = s * 0.2;
    double sx, sy, bx, by;

    square_origin(app, move.from, &x1, &y1);
    square_origin(app, move.to, &x2, &y2);
    x1 += s / 2, y1 += s / 2, x2 += s / 2, y2 += s / 2;
    length = hypot(x2 - x1, y2 - y1);
    if (length < 1)
        return;
    ux = (x2 - x1) / length, uy = (y2 - y1) / length;
    px = -uy, py = ux;
    sx = x1 + ux * s * 0.3, sy = y1 + uy * s * 0.3;
    x2 -= ux * s * 0.1, y2 -= uy * s * 0.1;
    bx = x2 - ux * head, by = y2 - uy * head;

    cairo_move_to(cr, sx + px * shaft, sy + py * shaft);
    cairo_line_to(cr, bx + px * shaft, by + py * shaft);
    cairo_line_to(cr, bx + px * wing, by + py * wing);
    cairo_line_to(cr, x2, y2);
    cairo_line_to(cr, bx - px * wing, by - py * wing);
    cairo_line_to(cr, bx - px * shaft, by - py * shaft);
    cairo_line_to(cr, sx - px * shaft, sy - py * shaft);
    cairo_close_path(cr);
    if (followed)
        set_hex(cr, REPLY_GREEN, 0.80);
    else
        set_color(cr, 0.10, 0.33, 0.62, 0.62);
    cairo_fill(cr);
}

static gboolean on_board_draw(GtkWidget *widget G_GNUC_UNUSED, cairo_t *cr, gpointer data)
{
    App *app = data;
    const Position *pos = &app->cur->pos;
    double s, x, y;
    int dragged = app->dragging ? app->selected : -1;

    board_geometry(app);
    s = app->square;

    for (int sq = 0; sq < 64; sq++) {
        bool light = (SQ_FILE(sq) + SQ_RANK(sq)) % 2 == 1;
        int mark = MARK_NONE, col, row;
        char text[2] = {0, 0};

        square_origin(app, sq, &x, &y);
        square_cell(app, sq, &col, &row);
        if (light)
            set_color(cr, 0.94, 0.85, 0.71, 1);
        else
            set_color(cr, 0.71, 0.53, 0.39, 1);
        cairo_rectangle(cr, x, y, s, s);
        cairo_fill(cr);

        if (app->cur->parent && sq == app->cur->move.to)
            mark = MARK_ARRIVED;
        else if (app->cur->parent && sq == app->cur->move.from)
            mark = MARK_DEPARTED;
        if (mark != MARK_NONE)
            draw_last_move_mark(cr, x, y, s, mark, light);
        if (sq == app->selected) {
            set_hex(cr, REPLY_GREEN, 0.50);
            cairo_rectangle(cr, x, y, s, s);
            cairo_fill(cr);
        }
        if (pos->board[sq] == PIECE(pos->side, KING) && in_check(pos, pos->side)) {
            double cx = x + s / 2, cy = y + s / 2;
            cairo_pattern_t *glow = cairo_pattern_create_radial(cx, cy, s * 0.1, cx, cy, s * 0.6);
            cairo_pattern_add_color_stop_rgba(glow, 0, 0.90, 0.10, 0.10, 0.95);
            cairo_pattern_add_color_stop_rgba(glow, 1, 0.90, 0.10, 0.10, 0);
            cairo_set_source(cr, glow);
            cairo_rectangle(cr, x, y, s, s);
            cairo_fill(cr);
            cairo_pattern_destroy(glow);
        }

        if (col == 0) {
            text[0] = (char)('1' + SQ_RANK(sq));
            draw_coordinate(cr, text, x, y, s, false, light, mark);
        }
        if (row == 7) {
            text[0] = (char)('a' + SQ_FILE(sq));
            draw_coordinate(cr, text, x, y, s, true, light, mark);
        }
    }

    for (int sq = 0; sq < 64; sq++) {
        if (!pos->board[sq])
            continue;
        square_origin(app, sq, &x, &y);
        draw_piece(cr, pos->board[sq], x + s / 2, y + s / 2, s, sq == dragged ? 0.3 : 1.0);
    }

    /* At a fork, show every move tried from here on the board itself. */
    if (app->cur->n_children > 1 && !app->promoting) {
        Node *followed = next_of(app->cur);
        for (int i = 0; i < app->cur->n_children; i++)
            if (app->cur->children[i] != followed)
                draw_arrow(cr, app, app->cur->children[i]->move, false);
        draw_arrow(cr, app, followed->move, true);
    }

    for (int i = 0; i < app->n_targets && !app->promoting; i++) {
        int to = app->targets[i].to;
        if (app->targets[i].promo && app->targets[i].promo != QUEEN)
            continue;
        square_origin(app, to, &x, &y);
        set_hex(cr, REPLY_GREEN, 0.55);
        if (pos->board[to]) {
            cairo_set_line_width(cr, s * 0.08);
            cairo_arc(cr, x + s / 2, y + s / 2, s * 0.44, 0, 2 * G_PI);
            cairo_stroke(cr);
        } else {
            cairo_arc(cr, x + s / 2, y + s / 2, s * 0.15, 0, 2 * G_PI);
            cairo_fill(cr);
        }
    }

    if (dragged >= 0)
        draw_piece(cr, pos->board[dragged], app->pointer_x, app->pointer_y, s * 1.1, 1.0);

    if (app->promoting) {
        set_color(cr, 0, 0, 0, 0.45);
        cairo_rectangle(cr, app->board_x, app->board_y, s * 8, s * 8);
        cairo_fill(cr);
        for (int i = 0; i < 4; i++) {
            square_origin(app, promo_square(app, i), &x, &y);
            set_color(cr, 0.97, 0.97, 0.95, 1);
            cairo_rectangle(cr, x, y, s, s);
            cairo_fill(cr);
            set_color(cr, 0.3, 0.3, 0.3, 1);
            cairo_set_line_width(cr, 1);
            cairo_rectangle(cr, x + 0.5, y + 0.5, s - 1, s - 1);
            cairo_stroke(cr);
            draw_piece(cr, PIECE(pos->side, promo_order[i]), x + s / 2, y + s / 2, s, 1.0);
        }
    }
    return FALSE;
}

static gboolean on_board_press(GtkWidget *widget, GdkEventButton *event, gpointer data)
{
    App *app = data;
    const Position *pos = &app->cur->pos;
    int sq;

    if (event->button != 1 || event->type != GDK_BUTTON_PRESS)
        return TRUE;
    gtk_widget_grab_focus(widget);
    sq = square_at(app, event->x, event->y);

    if (app->promoting) {
        Move move = {(signed char)app->promo_from, (signed char)app->promo_to, 0};
        for (int i = 0; i < 4; i++)
            if (sq == promo_square(app, i))
                move.promo = (signed char)promo_order[i];
        clear_selection(app);
        if (move.promo)
            play_move(app, move);
        gtk_widget_queue_draw(widget);
        return TRUE;
    }

    if (sq >= 0 && app->selected >= 0 && sq != app->selected && is_target(app, sq)) {
        try_move(app, app->selected, sq);
        return TRUE;
    }
    if (sq >= 0 && pos->board[sq] && PIECE_COLOR(pos->board[sq]) == pos->side) {
        bool was_selected = sq == app->selected;
        select_square(app, sq);
        app->deselect_on_release = was_selected;
        app->pressing = true;
        app->dragging = false;
        app->press_x = app->pointer_x = event->x;
        app->press_y = app->pointer_y = event->y;
    } else {
        clear_selection(app);
    }
    gtk_widget_queue_draw(widget);
    return TRUE;
}

static gboolean on_board_motion(GtkWidget *widget, GdkEventMotion *event, gpointer data)
{
    App *app = data;

    if (!app->pressing)
        return FALSE;
    app->pointer_x = event->x;
    app->pointer_y = event->y;
    if (!app->dragging &&
        hypot(event->x - app->press_x, event->y - app->press_y) > DRAG_THRESHOLD)
        app->dragging = true;
    if (app->dragging)
        gtk_widget_queue_draw(widget);
    return TRUE;
}

static gboolean on_board_release(GtkWidget *widget, GdkEventButton *event, gpointer data)
{
    App *app = data;

    if (event->button != 1 || !app->pressing)
        return TRUE;
    app->pressing = false;
    if (app->dragging) {
        int to = square_at(app, event->x, event->y);
        app->dragging = false;
        if (to >= 0 && to != app->selected && is_target(app, to)) {
            try_move(app, app->selected, to);
            return TRUE;
        }
    } else if (app->deselect_on_release) {
        clear_selection(app);
    }
    gtk_widget_queue_draw(widget);
    return TRUE;
}

/* ---- Move list ----------------------------------------------------------- */

static GtkTextBuffer *list_buffer(App *app)
{
    return gtk_text_view_get_buffer(GTK_TEXT_VIEW(app->moves_view));
}

static void list_put(App *app, const char *text, int depth, const char *style)
{
    GtkTextBuffer *buffer = list_buffer(app);
    GtkTextIter end;
    char indent[16];

    g_snprintf(indent, sizeof indent, "indent%d", MIN(depth, MAX_INDENT));
    gtk_text_buffer_get_end_iter(buffer, &end);
    gtk_text_buffer_insert_with_tags_by_name(buffer, &end, text, -1, indent, style, NULL);
}

static void list_separate(App *app, int depth)
{
    if (app->list_break)
        list_put(app, "\n", depth, "plain");
    else if (app->list_space)
        list_put(app, " ", depth, "plain");
    app->list_break = app->list_space = false;
}

static void list_move(App *app, Node *node, int depth, bool numbered)
{
    const Position *before = &node->parent->pos;
    Span span;

    list_separate(app, depth);
    span.node = node;
    span.start = gtk_text_buffer_get_char_count(list_buffer(app));
    if (before->side == WHITE || numbered) {
        char number[16];
        g_snprintf(number, sizeof number, "%d%s", before->fullmove,
                   before->side == WHITE ? ". " : "... ");
        list_put(app, number, depth, "number");
    }
    list_put(app, node->san, depth, depth == 0 ? "main" : "plain");
    span.end = gtk_text_buffer_get_char_count(list_buffer(app));
    g_array_append_val(app->spans, span);
    app->list_space = true;
}

static void list_line(App *app, Node *from, int depth, bool numbered)
{
    Node *node = from;

    while (node->n_children > 0) {
        Node *main_move = node->children[0];

        list_move(app, main_move, depth, numbered);
        numbered = false;
        for (int i = 1; i < node->n_children; i++) {
            Node *other = node->children[i];
            app->list_break = true;
            list_separate(app, depth + 1);
            list_put(app, "(", depth + 1, "number");
            list_move(app, other, depth + 1, true);
            list_line(app, other, depth + 1, false);
            list_put(app, ")", depth + 1, "number");
            app->list_break = true;
            numbered = true;
        }
        node = main_move;
    }
}

static void rebuild_move_list(App *app)
{
    gtk_text_buffer_set_text(list_buffer(app), "", 0);
    g_array_set_size(app->spans, 0);
    app->list_break = app->list_space = false;
    list_line(app, app->study->root, 0, true);
    if (app->spans->len == 0)
        list_put(app, "No moves yet.", 0, "number");
    app->list_stale = false;
}

static void mark_current_move(App *app)
{
    GtkTextBuffer *buffer = list_buffer(app);
    GtkTextIter start, end;

    gtk_text_buffer_get_bounds(buffer, &start, &end);
    gtk_text_buffer_remove_tag_by_name(buffer, "current", &start, &end);
    for (guint i = 0; i < app->spans->len; i++) {
        Span *span = &g_array_index(app->spans, Span, i);
        GtkTextMark *mark;
        if (span->node != app->cur)
            continue;
        gtk_text_buffer_get_iter_at_offset(buffer, &start, span->start);
        gtk_text_buffer_get_iter_at_offset(buffer, &end, span->end);
        gtk_text_buffer_apply_tag_by_name(buffer, "current", &start, &end);
        mark = gtk_text_buffer_get_mark(buffer, "current");
        if (mark)
            gtk_text_buffer_move_mark(buffer, mark, &start);
        else
            mark = gtk_text_buffer_create_mark(buffer, "current", &start, TRUE);
        gtk_text_view_scroll_mark_onscreen(GTK_TEXT_VIEW(app->moves_view), mark);
        return;
    }
}

static Node *list_node_at(App *app, GdkWindow *window, double x, double y)
{
    GtkTextView *view = GTK_TEXT_VIEW(app->moves_view);
    GtkTextIter iter;
    int bx, by, offset;

    gtk_text_view_window_to_buffer_coords(view, gtk_text_view_get_window_type(view, window),
                                          (int)x, (int)y, &bx, &by);
    if (!gtk_text_view_get_iter_at_location(view, &iter, bx, by))
        return NULL;
    offset = gtk_text_iter_get_offset(&iter);
    for (guint i = 0; i < app->spans->len; i++) {
        Span *span = &g_array_index(app->spans, Span, i);
        if (offset >= span->start && offset < span->end)
            return span->node;
    }
    return NULL;
}

static gboolean on_list_press(GtkWidget *widget G_GNUC_UNUSED, GdkEventButton *event, gpointer data)
{
    App *app = data;
    Node *node;

    if (event->button == 1 && event->type == GDK_BUTTON_PRESS) {
        node = list_node_at(app, event->window, event->x, event->y);
        if (node)
            go_to(app, node);
    }
    return TRUE;
}

static gboolean on_list_motion(GtkWidget *widget, GdkEventMotion *event, gpointer data)
{
    App *app = data;
    GdkWindow *text = gtk_text_view_get_window(GTK_TEXT_VIEW(widget), GTK_TEXT_WINDOW_TEXT);
    GdkCursor *cursor = gdk_cursor_new_from_name(
        gtk_widget_get_display(widget),
        list_node_at(app, event->window, event->x, event->y) ? "pointer" : "default");

    gdk_window_set_cursor(text, cursor);
    g_clear_object(&cursor);
    return TRUE;
}

/* ---- Side panel ---------------------------------------------------------- */

static void add_class(GtkWidget *widget, const char *name)
{
    gtk_style_context_add_class(gtk_widget_get_style_context(widget), name);
}

static gboolean go_to_clicked(gpointer data)
{
    App *app = data;
    Node *node = app->clicked;

    app->clicked = NULL;
    if (node)
        go_to(app, node);
    return G_SOURCE_REMOVE;
}

/* The row that was clicked is rebuilt by the move, so act once the click has finished. */
static void on_choice_clicked(GtkButton *button, gpointer data)
{
    App *app = data;

    app->clicked = g_object_get_data(G_OBJECT(button), "node");
    g_idle_add_full(G_PRIORITY_HIGH, go_to_clicked, app, NULL);
}

static gboolean reveal_choice(gpointer data)
{
    App *app = data;
    GtkWidget *viewport = gtk_widget_get_parent(app->choices);
    GtkAdjustment *scroll = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(viewport));
    int y = 0;

    app->reveal_source = 0;
    if (app->shown_choice &&
        gtk_widget_translate_coordinates(app->shown_choice, app->choices, 0, 0, NULL, &y))
        gtk_adjustment_clamp_page(scroll, y - 4,
                                  y + gtk_widget_get_allocated_height(app->shown_choice) + 4);
    return G_SOURCE_REMOVE;
}

/* For the window tests: where the main-line mark was drawn, in window coordinates. */
static gboolean trace_main_mark(GtkWidget *mark, cairo_t *cr G_GNUC_UNUSED, gpointer data)
{
    App *app = data;
    int x = 0, y = 0;

    if (gtk_widget_translate_coordinates(mark, app->window, 0, 0, &x, &y)) {
        printf("main-mark %d %d %d %d\n", x, y, gtk_widget_get_allocated_width(mark),
               gtk_widget_get_allocated_height(mark));
        fflush(stdout);
    }
    return FALSE;
}

/*
 * `role` is "current" for the move on the board, "followed" for the one about to be
 * played. `main_line` marks the move that is saved outside the parentheses.
 */
static GtkWidget *add_choice(App *app, GtkWidget *box, Node *node, const char *role,
                             bool main_line, const char *note)
{
    GtkWidget *button = gtk_button_new();
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *name, *aside;
    char label[32];

    node_label(node, label, sizeof label);
    name = gtk_label_new(label);
    add_class(name, "study-name");
    gtk_label_set_xalign(GTK_LABEL(name), 0);
    gtk_box_pack_start(GTK_BOX(row), name, TRUE, TRUE, 0);
    if (note) {
        aside = gtk_label_new(note);
        add_class(aside, "study-note");
        gtk_box_pack_end(GTK_BOX(row), aside, FALSE, FALSE, 0);
    }
    if (main_line) {
        GtkWidget *mark = gtk_label_new("main line");
        add_class(mark, "study-main");
        gtk_widget_set_valign(mark, GTK_ALIGN_CENTER);
        gtk_widget_set_tooltip_text(mark, "Saved as the main line. The other moves tried here "
                                          "are saved in parentheses.");
        gtk_box_pack_end(GTK_BOX(row), mark, FALSE, FALSE, 0);
        g_object_set_data(G_OBJECT(button), "main-mark", mark);
        if (app->trace)
            g_signal_connect(mark, "draw", G_CALLBACK(trace_main_mark), app);
    }
    gtk_container_add(GTK_CONTAINER(button), row);

    add_class(button, "study-choice");
    if (role)
        add_class(button, role);
    gtk_widget_set_focus_on_click(button, FALSE);
    g_object_set_data(G_OBJECT(button), "node", node);
    g_signal_connect(button, "clicked", G_CALLBACK(on_choice_clicked), app);
    gtk_box_pack_start(GTK_BOX(box), button, FALSE, FALSE, 0);
    return button;
}

static void empty_box(GtkWidget *box)
{
    GList *children = gtk_container_get_children(GTK_CONTAINER(box));
    for (GList *item = children; item; item = item->next)
        gtk_widget_destroy(item->data);
    g_list_free(children);
}

static void rebuild_choices(App *app)
{
    Node *cur = app->cur, *parent = cur->parent;
    bool tried = parent && parent->n_children > 1;
    bool over = position_status(&cur->pos) != STATUS_ONGOING;

    app->shown_choice = NULL;
    empty_box(app->tried_box);
    if (tried) {
        for (int i = 0; i < parent->n_children; i++) {
            Node *option = parent->children[i];
            GtkWidget *row = add_choice(app, app->tried_box, option,
                                        option == cur ? "current" : NULL, i == 0, NULL);
            if (option == cur)
                app->shown_choice = row;
        }
        gtk_widget_show_all(app->tried_box);
    }
    /* The swap key works on the first fork's replies; a fork inside a reply has the arrows. */
    gtk_label_set_text(GTK_LABEL(app->tried_keys), node_first_reply(cur) == cur
                                                       ? "\u2191 \u2193 or S to switch"
                                                       : "\u2191 \u2193 to switch");
    gtk_widget_set_visible(app->tried_section, tried);

    empty_box(app->next_box);
    for (int i = 0; i < cur->n_children; i++) {
        bool followed = cur->n_children > 1 && cur->children[i] == next_of(cur);
        GtkWidget *row;

        row = add_choice(app, app->next_box, cur->children[i], followed ? "followed" : NULL,
                         cur->n_children > 1 && i == 0, followed ? "\u2192" : NULL);
        if (followed)
            gtk_widget_set_tooltip_text(row, tried ? "\u2192 steps into this move"
                                                   : "\u2192 steps into this move; "
                                                     "\u2191 \u2193 pick another");
        if (followed && !tried)
            app->shown_choice = row;
    }
    gtk_widget_show_all(app->next_box);
    if (!app->reveal_source)
        app->reveal_source = g_idle_add(reveal_choice, app);

    /* The keys choose among next moves only while they are not switching the current one. */
    gtk_widget_set_visible(app->next_keys, cur->n_children > 1 && !tried);

    if (over)
        gtk_label_set_text(GTK_LABEL(app->next_hint), "This line ends here.");
    else if (cur->n_children == 0)
        gtk_label_set_text(GTK_LABEL(app->next_hint),
                           "Play a move on the board to continue this line.");
    else if (cur->n_children == 1)
        gtk_label_set_text(GTK_LABEL(app->next_hint),
                           "Or play a different move on the board. It is added beside this one; "
                           "nothing is replaced.");
    else
        gtk_label_set_text(GTK_LABEL(app->next_hint),
                           "Or play a different move on the board. It is added beside these; "
                           "nothing is replaced.");
}

/*
 * Prints the moves in one list of choices that carry the main-line mark, and
 * those that are gold as the move on the board, or "-".
 */
static void trace_choices(const char *list, GtkWidget *box, bool shown)
{
    GList *rows = gtk_container_get_children(GTK_CONTAINER(box));
    GString *marked = g_string_new(NULL), *gold = g_string_new(NULL);

    for (GList *item = rows; item && shown; item = item->next) {
        char label[32];
        node_label(g_object_get_data(item->data, "node"), label, sizeof label);
        if (g_object_get_data(item->data, "main-mark"))
            g_string_append_printf(marked, "%s%s", marked->len ? ", " : "", label);
        if (gtk_style_context_has_class(gtk_widget_get_style_context(item->data), "current"))
            g_string_append_printf(gold, "%s%s", gold->len ? ", " : "", label);
    }
    printf("%s-main-line %s\n", list, marked->len ? marked->str : "-");
    printf("%s-gold %s\n", list, gold->len ? gold->str : "-");
    g_string_free(marked, TRUE);
    g_string_free(gold, TRUE);
    g_list_free(rows);
}

/* For the window tests: what the panel shows, read back from the widgets themselves. */
static void trace_panel(App *app)
{
    GtkTextBuffer *buffer = list_buffer(app);
    GtkTextTag *tag = gtk_text_tag_table_lookup(gtk_text_buffer_get_tag_table(buffer), "current");
    GtkTextIter start, end;
    char *text;

    gtk_text_buffer_get_bounds(buffer, &start, &end);
    text = gtk_text_buffer_get_text(buffer, &start, &end, FALSE);
    printf("moves %s\n", g_strdelimit(text, "\n", '|'));
    g_free(text);

    if (gtk_text_iter_starts_tag(&start, tag) || gtk_text_iter_forward_to_tag_toggle(&start, tag)) {
        GtkTextIter first, last;
        char *before, *after;

        end = start;
        gtk_text_iter_forward_to_tag_toggle(&end, tag);
        text = gtk_text_buffer_get_text(buffer, &start, &end, FALSE);
        printf("list-mark %s\n", text);
        /* The same with its surroundings, to tell apart moves that are written alike. */
        gtk_text_buffer_get_bounds(buffer, &first, &last);
        before = gtk_text_buffer_get_text(buffer, &first, &start, FALSE);
        after = gtk_text_buffer_get_text(buffer, &end, &last, FALSE);
        printf("list-marked %s[%s]%s\n", g_strdelimit(before, "\n", '|'), text,
               g_strdelimit(after, "\n", '|'));
        g_free(before);
        g_free(after);
        g_free(text);
    } else {
        printf("list-mark -\nlist-marked -\n");
    }
    printf("back-to-fork %s\n", gtk_widget_get_sensitive(app->btn_fork) ? "on" : "off");
    printf("tried-keys %s\n", gtk_widget_get_visible(app->tried_section)
                                  ? gtk_label_get_text(GTK_LABEL(app->tried_keys))
                                  : "-");
    trace_choices("tried", app->tried_box, gtk_widget_get_visible(app->tried_section));
    trace_choices("next", app->next_box, true);
}

static void refresh(App *app)
{
    Node *cur = app->cur, *fork;
    const Position *pos = &cur->pos;
    const char *mover = pos->side == WHITE ? "White" : "Black";
    char label[32], *text;

    node_label(cur, label, sizeof label);
    text = cur->parent ? g_strdup_printf("After %s", label) : g_strdup("Starting position");
    gtk_label_set_text(GTK_LABEL(app->title), text);
    g_free(text);
    gtk_widget_set_visible(app->title_mark, cur->parent != NULL);

    switch (position_status(pos)) {
    case STATUS_CHECKMATE:
        text = g_strdup_printf("Checkmate. %s wins.", pos->side == WHITE ? "Black" : "White");
        break;
    case STATUS_STALEMATE:
        text = g_strdup("Stalemate. The game is drawn.");
        break;
    default:
        text = g_strdup_printf(in_check(pos, pos->side) ? "%s to move, in check" : "%s to move",
                               mover);
    }
    gtk_label_set_text(GTK_LABEL(app->status), text);
    g_free(text);

    rebuild_choices(app);
    if (app->list_stale)
        rebuild_move_list(app);
    mark_current_move(app);

    gtk_widget_set_sensitive(app->btn_start, cur->parent != NULL);
    gtk_widget_set_sensitive(app->btn_back, cur->parent != NULL);
    gtk_widget_set_sensitive(app->btn_forward, cur->n_children > 0);
    fork = node_fork_behind(cur);
    gtk_widget_set_sensitive(app->btn_fork, fork != NULL);
    if (fork) {
        char where[32];
        node_label(fork, where, sizeof where);
        text = fork->parent
                   ? g_strdup_printf("Back to the position after %s, the nearest one behind you "
                                     "with more than one move tried (B)", where)
                   : g_strdup("Back to the starting position, the nearest one behind you "
                              "with more than one move tried (B)");
    } else {
        text = g_strdup("No position behind you has more than one move tried");
    }
    gtk_widget_set_tooltip_text(app->btn_fork, text);
    g_free(text);
    gtk_widget_set_sensitive(app->btn_end, cur->n_children > 0);
    gtk_widget_set_sensitive(app->btn_delete, cur->parent != NULL);

    if (app->save_error) {
        gtk_label_set_text(GTK_LABEL(app->feedback), app->save_error);
        add_class(app->feedback, "error");
    } else {
        gtk_label_set_text(GTK_LABEL(app->feedback), app->message ? app->message : "");
        gtk_style_context_remove_class(gtk_widget_get_style_context(app->feedback), "error");
    }

    gtk_widget_queue_draw(app->board);

    if (app->trace) {
        GString *path = g_string_new(NULL);

        trace_panel(app);
        for (Node *n = cur; n->parent; n = n->parent) {
            if (path->len)
                g_string_prepend_c(path, ' ');
            g_string_prepend(path, n->san);
        }
        printf("path %s\n", path->len ? path->str : "-");
        text = g_strdup(gtk_label_get_text(GTK_LABEL(app->feedback)));
        printf("feedback %s\n", *text ? g_strdelimit(text, "\n", ' ') : "-");
        g_free(text);
        g_string_free(path, TRUE);
        printf("at %s\n", label);
        fflush(stdout);
    }
}

static void on_start_clicked(GtkButton *b G_GNUC_UNUSED, gpointer data) { go_start(data); }
static void on_back_clicked(GtkButton *b G_GNUC_UNUSED, gpointer data) { go_back(data); }
static void on_forward_clicked(GtkButton *b G_GNUC_UNUSED, gpointer data) { go_forward(data); }
static void on_fork_clicked(GtkButton *b G_GNUC_UNUSED, gpointer data) { go_fork(data); }
static void on_end_clicked(GtkButton *b G_GNUC_UNUSED, gpointer data) { go_end(data); }
static void on_delete_clicked(GtkButton *b G_GNUC_UNUSED, gpointer data) { delete_current(data); }

static void flip_board(App *app)
{
    app->flipped = !app->flipped;
    clear_selection(app);
    gtk_widget_queue_draw(app->board);
}

static void on_flip_clicked(GtkButton *button G_GNUC_UNUSED, gpointer data) { flip_board(data); }

static gboolean on_key(GtkWidget *widget, GdkEventKey *event, gpointer data)
{
    App *app = data;
    guint mods = event->state & gtk_accelerator_get_default_mod_mask();

    if (mods == GDK_CONTROL_MASK && (event->keyval == GDK_KEY_q || event->keyval == GDK_KEY_w)) {
        gtk_window_close(GTK_WINDOW(widget));
        return TRUE;
    }
    if (mods & ~GDK_SHIFT_MASK)
        return FALSE;

    switch (event->keyval) {
    case GDK_KEY_Left:
    case GDK_KEY_KP_Left:
        go_back(app);
        return TRUE;
    case GDK_KEY_Right:
    case GDK_KEY_KP_Right:
        go_forward(app);
        return TRUE;
    case GDK_KEY_Up:
    case GDK_KEY_KP_Up:
        switch_choice(app, -1);
        return TRUE;
    case GDK_KEY_Down:
    case GDK_KEY_KP_Down:
        switch_choice(app, 1);
        return TRUE;
    case GDK_KEY_Home:
    case GDK_KEY_KP_Home:
        go_start(app);
        return TRUE;
    case GDK_KEY_End:
    case GDK_KEY_KP_End:
        go_end(app);
        return TRUE;
    case GDK_KEY_Delete:
    case GDK_KEY_KP_Delete:
        delete_current(app);
        return TRUE;
    case GDK_KEY_b:
    case GDK_KEY_B:
        go_fork(app);
        return TRUE;
    case GDK_KEY_s:
    case GDK_KEY_S:
        swap_reply(app);
        return TRUE;
    case GDK_KEY_f:
    case GDK_KEY_F:
        flip_board(app);
        return TRUE;
    case GDK_KEY_Escape:
        clear_selection(app);
        gtk_widget_queue_draw(app->board);
        return TRUE;
    default:
        return FALSE;
    }
}

static gboolean on_window_delete(GtkWidget *widget G_GNUC_UNUSED, GdkEvent *event G_GNUC_UNUSED,
                                 gpointer data)
{
    App *app = data;
    bool losing_moves = app->unsaved;

    /* Remember where the study was left, unless there is nothing new to record. */
    if (app->unsaved || place_changed(app))
        save(app);
    if (!app->save_error || !losing_moves)
        return FALSE;

    g_printerr("chess-study: %s\n", app->save_error);
    if (!app->terminating) {
        GtkWidget *dialog = gtk_message_dialog_new(
            GTK_WINDOW(app->window), GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
            GTK_MESSAGE_WARNING, GTK_BUTTONS_NONE, "Your latest moves are not saved");
        GtkWidget *discard;

        gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog), "%s",
                                                 app->save_error);
        gtk_dialog_add_button(GTK_DIALOG(dialog), "Keep open", GTK_RESPONSE_CANCEL);
        discard = gtk_dialog_add_button(GTK_DIALOG(dialog), "Close without saving",
                                        GTK_RESPONSE_ACCEPT);
        gtk_style_context_add_class(gtk_widget_get_style_context(discard), "destructive-action");
        gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_CANCEL);
        if (run_dialog(dialog) != GTK_RESPONSE_ACCEPT) {
            if (!app->terminating)
                refresh(app);
            return TRUE;
        }
    }
    return FALSE;
}

static void on_window_destroy(GtkWidget *widget G_GNUC_UNUSED, gpointer data)
{
    App *app = data;

    if (app->reveal_source)
        g_source_remove(app->reveal_source);
    app->reveal_source = 0;
    gtk_main_quit();
}

static gboolean on_terminate(gpointer data)
{
    App *app = data;

    if (app->terminating)
        return G_SOURCE_CONTINUE;
    app->terminating = true;
    if (app->unsaved || place_changed(app))
        save(app);
    if (app->save_error && app->unsaved)
        g_printerr("chess-study: %s\n", app->save_error);
    /* Destroyed directly: a close request is ignored while a dialog is open. */
    gtk_widget_destroy(app->window);
    return G_SOURCE_CONTINUE;
}

static GtkWidget *nav_button(App *app, const char *label, const char *tooltip, GCallback callback)
{
    GtkWidget *button = gtk_button_new_with_label(label);

    gtk_widget_set_tooltip_text(button, tooltip);
    gtk_widget_set_focus_on_click(button, FALSE);
    g_signal_connect(button, "clicked", callback, app);
    return button;
}

static GtkWidget *wrapped_label(const char *text, const char *css_class)
{
    GtkWidget *label = gtk_label_new(text);

    gtk_label_set_xalign(GTK_LABEL(label), 0);
    gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(label), 34);
    add_class(label, css_class);
    return label;
}

static void build_window(App *app)
{
    static const char css[] =
        ".study-title { font-size: 150%; font-weight: bold; }"
        ".study-section { font-weight: bold; }"
        ".study-hint, .study-note { opacity: 0.7; font-size: 90%; }"
        ".study-choice { padding: 5px 10px; }"
        ".study-mark { background-color: " MARK_ON_LIGHT "; border: 2px solid " MARK_EDGE "; }"
        ".study-choice.current, .study-choice.current:hover {"
        "  background-image: none; background-color: " MARK_ON_LIGHT ";"
        "  border-color: " MARK_EDGE "; text-shadow: none; box-shadow: none; }"
        ".study-choice.current label { color: #1b1b1b; opacity: 1; }"
        ".study-choice.current .study-name { font-weight: bold; }"
        ".study-choice.followed { box-shadow: inset 5px 0 0 " REPLY_GREEN "; }"
        ".study-choice.followed .study-note { background-color: " REPLY_GREEN "; color: #ffffff;"
        "  opacity: 1; font-weight: bold; border-radius: 9px; padding: 0 8px; }"
        ".study-choice .study-main, .study-choice.current .study-main {"
        "  background-color: " MAIN_GREY "; color: #ffffff; opacity: 1; font-size: 90%;"
        "  font-weight: normal; text-shadow: none; border-radius: 9px; padding: 0 8px; }"
        ".study-feedback.error { color: #b3261e; }"
        ".study-moves { font-size: 115%; }";
    GtkCssProvider *provider = gtk_css_provider_new();
    GtkWidget *content, *side, *row, *nav, *choices, *section, *header, *scroller, *tools;
    GtkWidget *flip;
    GtkTextBuffer *buffer;
    char *title, *name;

    gtk_css_provider_load_from_data(provider, css, -1, NULL);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),
                                              GTK_STYLE_PROVIDER(provider),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);

    app->window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    name = g_path_get_basename(app->path);
    title = g_strdup_printf("Chess study \u2014 %s", name);
    gtk_window_set_title(GTK_WINDOW(app->window), title);
    g_free(title);
    g_free(name);
    gtk_window_set_default_size(GTK_WINDOW(app->window), 1060, 740);
    g_signal_connect(app->window, "key-press-event", G_CALLBACK(on_key), app);
    g_signal_connect(app->window, "delete-event", G_CALLBACK(on_window_delete), app);
    g_signal_connect(app->window, "destroy", G_CALLBACK(on_window_destroy), app);

    content = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_container_add(GTK_CONTAINER(app->window), content);

    app->board = gtk_drawing_area_new();
    gtk_widget_set_size_request(app->board, 360, 360);
    gtk_widget_set_can_focus(app->board, TRUE);
    gtk_widget_add_events(app->board, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK |
                                          GDK_BUTTON1_MOTION_MASK);
    g_signal_connect(app->board, "draw", G_CALLBACK(on_board_draw), app);
    g_signal_connect(app->board, "button-press-event", G_CALLBACK(on_board_press), app);
    g_signal_connect(app->board, "motion-notify-event", G_CALLBACK(on_board_motion), app);
    g_signal_connect(app->board, "button-release-event", G_CALLBACK(on_board_release), app);
    gtk_box_pack_start(GTK_BOX(content), app->board, TRUE, TRUE, 0);

    side = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_size_request(side, 330, -1);
    gtk_widget_set_margin_top(side, 14);
    gtk_widget_set_margin_bottom(side, 12);
    gtk_widget_set_margin_end(side, 14);
    gtk_box_pack_start(GTK_BOX(content), side, FALSE, FALSE, 0);

    /* The swatch beside the title is the key to the mark on the board and in the list. */
    header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    app->title_mark = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    add_class(app->title_mark, "study-mark");
    gtk_widget_set_size_request(app->title_mark, 16, 16);
    gtk_widget_set_valign(app->title_mark, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(app->title_mark,
                                "This move is marked in this colour on the board and in the "
                                "move list");
    gtk_widget_set_no_show_all(app->title_mark, TRUE);
    gtk_box_pack_start(GTK_BOX(header), app->title_mark, FALSE, FALSE, 0);
    app->title = wrapped_label("", "study-title");
    gtk_box_pack_start(GTK_BOX(header), app->title, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(side), header, FALSE, FALSE, 0);
    app->status = wrapped_label("", "study-status");
    gtk_box_pack_start(GTK_BOX(side), app->status, FALSE, FALSE, 0);

    row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    nav = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_set_homogeneous(GTK_BOX(nav), TRUE);
    add_class(nav, "linked");
    app->btn_start = nav_button(app, "|\u25C0", "Back to the start (Home)",
                                G_CALLBACK(on_start_clicked));
    app->btn_back = nav_button(app, "\u25C0", "Back one move (\u2190)",
                               G_CALLBACK(on_back_clicked));
    app->btn_forward = nav_button(app, "\u25B6", "Forward one move (\u2192)",
                                  G_CALLBACK(on_forward_clicked));
    app->btn_end = nav_button(app, "\u25B6|", "To the end of this line (End)",
                              G_CALLBACK(on_end_clicked));
    gtk_box_pack_start(GTK_BOX(nav), app->btn_start, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(nav), app->btn_back, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(nav), app->btn_forward, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(nav), app->btn_end, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(row), nav, TRUE, TRUE, 0);
    /* Labelled, unlike the arrows: its destination is not something an icon can say. */
    app->btn_fork = nav_button(app, "Back to fork", NULL, G_CALLBACK(on_fork_clicked));
    gtk_box_pack_start(GTK_BOX(row), app->btn_fork, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(side), row, FALSE, FALSE, 0);

    /* A position with many tried moves scrolls rather than pushing the window taller. */
    choices = app->choices = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    scroller = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroller), GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroller), TRUE);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scroller), 330);
    gtk_scrolled_window_set_overlay_scrolling(GTK_SCROLLED_WINDOW(scroller), FALSE);
    gtk_container_add(GTK_CONTAINER(scroller), choices);
    gtk_box_pack_start(GTK_BOX(side), scroller, FALSE, FALSE, 0);

    app->tried_section = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_margin_top(app->tried_section, 6);
    header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    section = wrapped_label("Moves tried here", "study-section");
    gtk_box_pack_start(GTK_BOX(header), section, TRUE, TRUE, 0);
    app->tried_keys = gtk_label_new("");
    add_class(app->tried_keys, "study-hint");
    gtk_box_pack_end(GTK_BOX(header), app->tried_keys, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app->tried_section), header, FALSE, FALSE, 0);
    app->tried_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_box_pack_start(GTK_BOX(app->tried_section), app->tried_box, FALSE, FALSE, 0);
    gtk_widget_set_no_show_all(app->tried_section, TRUE);
    gtk_widget_show_all(header);
    gtk_widget_show(app->tried_box);
    gtk_box_pack_start(GTK_BOX(choices), app->tried_section, FALSE, FALSE, 0);

    header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_top(header, 6);
    section = wrapped_label("Next move", "study-section");
    gtk_box_pack_start(GTK_BOX(header), section, TRUE, TRUE, 0);
    app->next_keys = gtk_label_new("\u2191 \u2193 to choose, \u2192 to go");
    add_class(app->next_keys, "study-hint");
    gtk_widget_set_no_show_all(app->next_keys, TRUE);
    gtk_box_pack_end(GTK_BOX(header), app->next_keys, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(choices), header, FALSE, FALSE, 0);
    app->next_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_box_pack_start(GTK_BOX(choices), app->next_box, FALSE, FALSE, 0);
    app->next_hint = wrapped_label("", "study-hint");
    gtk_box_pack_start(GTK_BOX(choices), app->next_hint, FALSE, FALSE, 0);

    section = wrapped_label("Moves", "study-section");
    gtk_widget_set_margin_top(section, 6);
    gtk_box_pack_start(GTK_BOX(side), section, FALSE, FALSE, 0);
    app->moves_view = gtk_text_view_new();
    add_class(app->moves_view, "study-moves");
    gtk_text_view_set_editable(GTK_TEXT_VIEW(app->moves_view), FALSE);
    gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(app->moves_view), FALSE);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(app->moves_view), GTK_WRAP_WORD);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(app->moves_view), 8);
    gtk_text_view_set_right_margin(GTK_TEXT_VIEW(app->moves_view), 8);
    gtk_text_view_set_top_margin(GTK_TEXT_VIEW(app->moves_view), 6);
    gtk_text_view_set_bottom_margin(GTK_TEXT_VIEW(app->moves_view), 6);
    gtk_text_view_set_pixels_above_lines(GTK_TEXT_VIEW(app->moves_view), 2);
    gtk_text_view_set_pixels_below_lines(GTK_TEXT_VIEW(app->moves_view), 2);
    gtk_widget_set_can_focus(app->moves_view, FALSE);
    gtk_widget_add_events(app->moves_view, GDK_POINTER_MOTION_MASK);
    g_signal_connect(app->moves_view, "button-press-event", G_CALLBACK(on_list_press), app);
    g_signal_connect(app->moves_view, "motion-notify-event", G_CALLBACK(on_list_motion), app);
    buffer = list_buffer(app);
    gtk_text_buffer_create_tag(buffer, "plain", NULL);
    gtk_text_buffer_create_tag(buffer, "main", "weight", PANGO_WEIGHT_BOLD, NULL);
    gtk_text_buffer_create_tag(buffer, "number", "foreground", "#7a7a7a", NULL);
    gtk_text_buffer_create_tag(buffer, "current", "background", MARK_ON_LIGHT, "foreground",
                               "#1b1b1b", NULL);
    for (int depth = 0; depth <= MAX_INDENT; depth++) {
        char indent[16];
        g_snprintf(indent, sizeof indent, "indent%d", depth);
        gtk_text_buffer_create_tag(buffer, indent, "left-margin", 8 + 18 * depth, NULL);
    }
    scroller = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroller), GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(scroller), GTK_SHADOW_IN);
    gtk_container_add(GTK_CONTAINER(scroller), app->moves_view);
    gtk_box_pack_start(GTK_BOX(side), scroller, TRUE, TRUE, 0);

    app->feedback = wrapped_label("", "study-feedback");
    gtk_box_pack_start(GTK_BOX(side), app->feedback, FALSE, FALSE, 0);

    tools = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    flip = nav_button(app, "Flip board", "See the board from the other side (F)",
                      G_CALLBACK(on_flip_clicked));
    gtk_box_pack_start(GTK_BOX(tools), flip, FALSE, FALSE, 0);
    app->btn_delete = nav_button(app, "Delete move",
                                 "Delete this move and everything after it (Delete)",
                                 G_CALLBACK(on_delete_clicked));
    gtk_box_pack_end(GTK_BOX(tools), app->btn_delete, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(side), tools, FALSE, FALSE, 0);
}

/* ---- Start-up ------------------------------------------------------------ */

static void report_unreadable(const char *path, const char *problem)
{
    GtkWidget *dialog = gtk_message_dialog_new(NULL, 0, GTK_MESSAGE_ERROR, GTK_BUTTONS_CLOSE,
                                               "Couldn't open %s", path);

    g_printerr("chess-study: couldn't open %s: %s\n", path, problem);
    gtk_message_dialog_format_secondary_text(
        GTK_MESSAGE_DIALOG(dialog),
        "%s.\n\nThe file has not been changed. Correct it, or move it out of the way, "
        "and start again.",
        problem);
    gtk_window_set_title(GTK_WINDOW(dialog), "Chess study");
    gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
}

static void usage(FILE *out)
{
    fprintf(out,
            "Usage: chess-study [STUDY.pgn]\n"
            "\n"
            "Opens a study and saves every change back to it. Without an argument the\n"
            "study is %s in the current folder, started from %s\n"
            "the first time.\n",
            DEFAULT_STUDY, STARTER_STUDY);
}

int main(int argc, char **argv)
{
    App app = {0};
    const char *source = NULL;
    char *error = NULL;
    int exit_code;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            usage(stdout);
            return 0;
        }
    }
    if (!gtk_init_check(&argc, &argv)) {
        fprintf(stderr, "chess-study: no display to open a window on\n");
        return 1;
    }
    if (argc > 2 || (argc == 2 && argv[1][0] == '-')) {
        usage(stderr);
        return 2;
    }

    app.path = g_strdup(argc == 2 ? argv[1] : DEFAULT_STUDY);
    if (g_file_test(app.path, G_FILE_TEST_EXISTS))
        source = app.path;
    else if (argc < 2 && g_file_test(STARTER_STUDY, G_FILE_TEST_EXISTS))
        source = STARTER_STUDY;

    if (source) {
        app.study = study_load(source, &error);
        if (!app.study) {
            report_unreadable(source, error);
            return 1;
        }
        if (source != app.path)
            app.message = g_strdup_printf("Started from %s. Your changes are saved to %s.",
                                          STARTER_STUDY, app.path);
    } else {
        app.study = study_new();
    }

    app.trace = g_getenv("CHESS_STUDY_TRACE") != NULL;
    app.spans = g_array_new(FALSE, FALSE, sizeof(Span));
    app.reply_in = g_hash_table_new(NULL, NULL);
    app.reply_before = g_hash_table_new(NULL, NULL);
    app.list_stale = true;
    app.selected = -1;
    app.board_x = app.board_y = app.square = -1;
    visit(&app, app.study->saved_cursor ? app.study->saved_cursor
                                        : study_default_cursor(app.study));
    app.opened_at = app.cur;
    app.opened_swap_back = app.study->swap_back;
    app.opened_swap_into = app.study->swap_into;

    build_window(&app);
    refresh(&app);
    gtk_widget_show_all(app.window);
    gtk_widget_grab_focus(app.board);
    g_unix_signal_add(SIGTERM, on_terminate, &app);
    g_unix_signal_add(SIGINT, on_terminate, &app);
    gtk_main();

    exit_code = app.unsaved ? 1 : 0;
    study_free(app.study);
    g_array_free(app.spans, TRUE);
    g_hash_table_destroy(app.reply_in);
    g_hash_table_destroy(app.reply_before);
    g_free(app.path);
    g_free(app.message);
    g_free(app.save_error);
    return exit_code;
}
