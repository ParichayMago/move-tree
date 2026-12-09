# Shared by the window tests; meant to be sourced. Sets up a scratch folder to
# run the app from and a private, invisible X display, and provides the steps
# the tests are written in. Set SHOTS=dir to keep screenshots.

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
app="$root/build/chess-study"
work=$(mktemp -d)
run="$work/run"
study="$run/study.pgn" # the file the app saves to; a test that opens another says so here
xvfb_pid=""
app_pid=""

cleanup() {
    [ -n "$app_pid" ] && kill "$app_pid" 2>/dev/null || true
    [ -n "$xvfb_pid" ] && kill "$xvfb_pid" 2>/dev/null || true
    rm -rf "$work"
}
trap cleanup EXIT

fail() {
    echo "FAIL: $*" >&2
    echo "--- trace" >&2
    cat "$work/trace.log" >&2 || true
    echo "--- $(basename "$study")" >&2
    cat "$study" >&2 || true
    exit 1
}

# The app is run from a folder holding nothing but the starter study, the way
# it is first run from the repository. The harness keeps its own files outside.
mkdir -p "$run/fixtures"
cp "$root/fixtures/opening.pgn" "$run/fixtures/"
cd "$run"

timeout 300 Xvfb -displayfd 3 -screen 0 1280x860x24 -nolisten tcp 3>"$work/display" 2>/dev/null &
xvfb_pid=$!
for _ in $(seq 50); do
    [ -s "$work/display" ] && break
    sleep 0.1
done
[ -s "$work/display" ] || { echo "FAIL: Xvfb did not start" >&2; exit 1; }
DISPLAY=":$(cat "$work/display")"
export DISPLAY

# Arguments are passed on to the app, e.g. the name of a study to open.
start_app() {
    : >"$work/trace.log"
    CHESS_STUDY_TRACE=1 timeout -k 5 120 "$app" "$@" >"$work/trace.log" 2>>"$work/errors.log" &
    app_pid=$!
    window=$(timeout 15 xdotool search --sync --onlyvisible --name "Chess study" | head -n 1)
    [ -n "$window" ] || fail "the window did not appear"
    xdotool windowfocus --sync "$window"
}

# Opens a study that does not exist yet and plays in the moves up to 3. Bc4.
new_study() {
    study="$run/$1"
    [ ! -e "$study" ] || fail "$1 should not exist yet"
    start_app "$1"
    expect_at "Start"
    expect_list "No moves yet."
    play e2 e4; expect_at "1. e4"
    play e7 e5; expect_at "1... e5"
    play g1 f3; expect_at "2. Nf3"
    play b8 c6; expect_at "2... Nc6"
    play f1 c4; expect_at "3. Bc4"
    # One line and nothing to swap yet.
    expect_nothing_to_swap "3. Bc4"
}

stop_app() {
    kill -TERM "$app_pid"
    for _ in $(seq 50); do
        kill -0 "$app_pid" 2>/dev/null || break
        sleep 0.1
    done
    if kill -0 "$app_pid" 2>/dev/null; then
        pkill -KILL -P "$app_pid" || true
        fail "the app did not exit when asked to"
    fi
    wait "$app_pid" || fail "the app did not exit cleanly"
    app_pid=""
}

# What the window last reported for one kind of trace line, e.g. "at".
reported() {
    grep "^$1 " "$work/trace.log" | tail -n 1 | cut -d' ' -f2-
}

# Waits until the window's latest report of one kind is the expected one.
expect_reported() {
    for _ in $(seq 50); do
        [ "$(reported "$1")" = "$2" ] && return 0
        sleep 0.1
    done
    fail "expected '$1' to be '$2', the window reports '$(reported "$1")'"
}

# Waits until the app reports being at the given move.
expect_at() {
    expect_reported at "$1"
}

# The move list as shown, with "|" where a new line starts.
expect_list() {
    expect_reported moves "$1"
}

# The move highlighted in the move list, or "-" when none is.
expect_list_mark() {
    expect_reported list-mark "$1"
}

# The move list with the highlighted move in brackets, which tells apart two
# moves that are written the same: "...|(3... Nf6 [4. d3])|4. c3|(4. d3)".
expect_list_marked() {
    expect_reported list-marked "$1"
}

# The line at the bottom of the panel, or "-" when it is empty.
expect_feedback() {
    expect_reported feedback "$1"
}

# Presses S where there is no other reply to go to: the window says so and stays
# on the move given.
expect_nothing_to_swap() {
    after key s
    expect_at "$1"
    expect_feedback "${2:-Nothing to swap: no other reply has been tried on the way here.}"
}

# Every move from the start to the one on the board: "e4 e5 Nf3", or "-" at the start.
expect_path() {
    expect_reported path "$1"
}

# Whether the "Back to fork" button can be pressed: "on", or "off" when greyed.
expect_fork_button() {
    expect_reported back-to-fork "$1"
}

# Which move carries the "main line" mark in a list of choices: "tried" for
# "Moves tried here", "next" for "Next move". "-" when no move in it does.
expect_main_line() {
    expect_reported "$1-main-line" "$2"
}

# Waits until a screenshot shows the "main line" mark where the window says it
# drew it, in its own grey: the same whether its row is gold, green or neither.
expect_main_mark_grey() {
    local seen="" x y width height
    for _ in $(seq 25); do
        if read -r x y width height <<<"$(reported main-mark)" && [ -n "$height" ]; then
            scrot -o "$work/mark.png"
            seen=$(python3 "$root/tests/colour_at.py" "$work/mark.png" $((x + 4)) $((y + height / 2)))
            [ "$seen" = "#6a6e73" ] && return 0
        fi
        sleep 0.2
    done
    fail "expected the main-line mark in grey, the window shows '$seen' there"
}

updates() {
    grep -c '^at ' "$work/trace.log" || true
}

# Does something and waits for the window to answer it, even if only by
# staying where it is.
after() {
    local before
    before=$(updates)
    "$@"
    for _ in $(seq 50); do
        [ "$(updates)" -gt "$before" ] && return 0
        sleep 0.1
    done
    fail "the window did not respond to: $*"
}

# Does something the window should take no notice of at all.
expect_ignored() {
    local before
    before=$(updates)
    "$@"
    sleep 0.6
    [ "$(updates)" -eq "$before" ] || fail "the window should have ignored: $*"
}

expect_saved() {
    for _ in $(seq 50); do
        grep -qF -- "$1" "$study" 2>/dev/null && return 0
        sleep 0.1
    done
    fail "expected $(basename "$study") to contain: $1"
}

# Waits until the saved study's moves are exactly these: nothing more, nothing twice.
expect_moves() {
    for _ in $(seq 50); do
        [ "$(tail -n 1 "$study" 2>/dev/null)" = "$1" ] && return 0
        sleep 0.1
    done
    fail "expected the study's moves to be: $1"
}

# Waits until a screenshot shows the last move marked as given, written
# departure>arrival: the square left is outlined, the square reached is solid.
# A second argument says the board is seen from Black's side.
expect_marks() {
    local seen="" board
    for _ in $(seq 25); do
        board=$(reported board)
        scrot -o "$work/marks.png"
        # shellcheck disable=SC2086
        seen=$(python3 "$root/tests/board_marks.py" "$work/marks.png" $board ${2:-})
        [ "$seen" = "$1" ] && return 0
        sleep 0.2
    done
    fail "expected the last move marked on '$1', the board shows '$seen'"
}

key() {
    xdotool key "$1"
}

# Pointer position of the middle of a square such as "d7" (White at the bottom).
square_xy() {
    local file rank x y size
    read -r x y size <<<"$(reported board)"
    file=$(($(printf '%d' "'${1:0:1}") - 97))
    rank=${1:1:1}
    echo "$((x + file * size + size / 2)) $((y + (8 - rank) * size + size / 2))"
}

click_fork_button() {
    local x y
    read -r x y <<<"$(reported fork-button)"
    xdotool mousemove --sync "$x" "$y" click 1
}

click_square() {
    # shellcheck disable=SC2046
    xdotool mousemove --sync $(square_xy "$1") click 1
}

# Plays a move by clicking its two squares, e.g. "play g1 f3".
play() {
    click_square "$1"
    click_square "$2"
}

drag() {
    # shellcheck disable=SC2046
    xdotool mousemove --sync $(square_xy "$1") mousedown 1
    # shellcheck disable=SC2046
    xdotool mousemove --sync $(square_xy "$2") sleep 0.1 mouseup 1
}

# Answers "Delete" to the question asked before a move with moves after it is
# deleted: clicks the right-hand button of the two along the question's bottom edge.
confirm_delete() {
    local dialog="" X Y WIDTH HEIGHT
    for _ in $(seq 50); do
        dialog=$(xdotool search --onlyvisible --class "chess-study" | grep -vx "$window" | head -n 1) ||
            true
        [ -n "$dialog" ] && break
        sleep 0.1
    done
    [ -n "$dialog" ] || fail "the question about deleting did not appear"
    eval "$(xdotool getwindowgeometry --shell "$dialog" | grep -E '^(X|Y|WIDTH|HEIGHT)=[0-9]+$')"
    xdotool mousemove --sync $((X + WIDTH * 3 / 4)) $((Y + HEIGHT - 18)) click 1
}

shot() {
    if [ -n "${SHOTS:-}" ]; then
        mkdir -p "$SHOTS"
        sleep 0.4
        scrot -o "$SHOTS/$1.png"
    fi
}

# Ends a test: the starter study must be as it was and the app must have been quiet.
finish() {
    cmp -s "$root/fixtures/opening.pgn" "$run/fixtures/opening.pgn" ||
        fail "the starter study was modified"
    [ ! -s "$work/errors.log" ] || { cat "$work/errors.log" >&2; fail "the app printed warnings"; }
    echo "$1 passed"
}
