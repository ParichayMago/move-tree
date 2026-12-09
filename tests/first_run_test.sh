#!/usr/bin/env bash
# A first run, with nothing on disk but the starter study: play the main line
# in from the initial position, go a few moves down one reply, and come back
# to where the replies part with the "Back to fork" button. Drives the real
# window on a private, invisible X display. Set SHOTS=dir to keep screenshots.
set -euo pipefail
# shellcheck source=tests/gui_lib.sh
. "$(dirname "$0")/gui_lib.sh"

starter="1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5|(3... Nf6)"

files_on_disk() {
    (cd "$run" && find . -type f | sort | tr '\n' ' ')
}

[ "$(files_on_disk)" = "./fixtures/opening.pgn " ] ||
    fail "expected only the starter study on disk, found: $(files_on_disk)"

start_app

# With no saved study the window opens where the starter study's replies part.
expect_at "3. Bc4"
expect_list "$starter"

# At the initial position there is no fork to go back to: the button is greyed,
# clicking it does nothing, and B leaves you standing there.
key Home;   expect_at "Start"
expect_marks ""
expect_list_mark "-"
expect_fork_button off
shot first-01-initial
expect_ignored click_fork_button
after key b
expect_at "Start"
expect_marks ""

# Playing the main line in on the board walks through the moves already there.
# The move just played is marked on the board and highlighted in the move list.
play e2 e4; expect_at "1. e4";    expect_marks "e2>e4"; expect_list_mark "1. e4"
play e7 e5; expect_at "1... e5";  expect_marks "e7>e5"; expect_list_mark "e5"
play g1 f3; expect_at "2. Nf3";   expect_marks "g1>f3"; expect_list_mark "2. Nf3"
play b8 c6; expect_at "2... Nc6"; expect_marks "b8>c6"; expect_list_mark "Nc6"
expect_fork_button off
play f1 c4; expect_at "3. Bc4"
# c4, where the bishop landed, is solid; f1, which it left, is outlined.
expect_marks "f1>c4"
expect_list_mark "3. Bc4"
shot first-02-played-in

# There is still one copy of the line, with both replies under 3. Bc4, and
# nothing was written because nothing new was played.
expect_list "$starter"
expect_fork_button off
[ "$(files_on_disk)" = "./fixtures/opening.pgn " ] ||
    fail "replaying moves already in the study should not write anything: $(files_on_disk)"

# A few moves down the first reply.
play f8 c5; expect_at "3... Bc5"; expect_marks "f8>c5"
expect_fork_button on
play c2 c3; expect_at "4. c3"
play g8 f6; expect_at "4... Nf6"
play d2 d4; expect_at "5. d4"
expect_marks "d2>d4"
expect_list_mark "5. d4"
expect_list "$starter|4. c3 Nf6 5. d4"
expect_moves "1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5 (3... Nf6) 4. c3 Nf6 5. d4 *"
expect_fork_button on
shot first-03-deep

# One click on "Back to fork" returns to the 3. Bc4 split, marked as before.
click_fork_button
expect_at "3. Bc4"
expect_marks "f1>c4"
expect_list_mark "3. Bc4"
expect_fork_button off
shot first-04-back-at-fork

# Both replies are there to choose from, and the line just played is kept.
key Right;  expect_at "3... Bc5"
key Down;   expect_at "3... Nf6"
expect_marks "g8>f6"
expect_fork_button on
key Up;     expect_at "3... Bc5"
key End;    expect_at "5. d4"
expect_fork_button on

# Jumping home from deep in the line leaves nothing behind to go back to again.
key Home;   expect_at "Start"
expect_marks ""
expect_fork_button off
shot first-05-home-again
expect_ignored click_fork_button
after key b
expect_at "Start"

stop_app
expect_moves "1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5 (3... Nf6) 4. c3 Nf6 5. d4 *"
[ "$(files_on_disk)" = "./fixtures/opening.pgn ./study.pgn " ] ||
    fail "expected the starter study and the saved study on disk, found: $(files_on_disk)"

finish "first-run test"
