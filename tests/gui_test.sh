#!/usr/bin/env bash
# Drives the real window on a private, invisible X display: opens the starter
# study, flips between the two replies, adds a third on the board, and checks
# what ends up in the saved study. Set SHOTS=dir to keep screenshots.
set -euo pipefail
# shellcheck source=tests/gui_lib.sh
. "$(dirname "$0")/gui_lib.sh"

start_app

# Opens just after 1.e4 e5 2.Nf3 Nc6 3.Bc4, with both replies on offer.
expect_at "3. Bc4"
shot 01-fork
# The board marks the move that led here, not the replies on offer.
expect_marks "f1>c4"

# Step into the main reply, then flip between the two and back out. The mark
# follows: it is always on the move that produced the position shown.
key Right;  expect_at "3... Bc5"
expect_marks "f8>c5"
shot 02-bc5
key Down;   expect_at "3... Nf6"
expect_marks "g8>f6"
shot 03-nf6
key f;      expect_marks "g8>f6" flipped
key f;      expect_marks "g8>f6"
key Up;     expect_at "3... Bc5"
key Up;     expect_at "3... Nf6"
key Left;   expect_at "3. Bc4"
# Stepping forward returns to the reply last looked at...
key Right;  expect_at "3... Nf6"
key Left;   expect_at "3. Bc4"
# ...and at the fork itself the arrows choose which reply that is.
key Down;   expect_at "3. Bc4"
expect_marks "f1>c4"
key Right;  expect_at "3... Bc5"
key Left;   expect_at "3. Bc4"

# Playing the main line in again from the starting position walks through the
# moves already in the study, with the mark on each move as it is played...
key Home;   expect_at "Start"
expect_marks ""
click_square e2; click_square e4; expect_at "1. e4";    expect_marks "e2>e4"
click_square e7; click_square e5; expect_at "1... e5";  expect_marks "e7>e5"
shot 03-replaying
click_square g1; click_square f3; expect_at "2. Nf3";   expect_marks "g1>f3"
click_square b8; click_square c6; expect_at "2... Nc6"; expect_marks "b8>c6"
click_square f1; click_square c4; expect_at "3. Bc4";   expect_marks "f1>c4"
shot 03-replayed
# ...and arrives at the same 3. Bc4, with both replies still under it.
key Right;  expect_at "3... Bc5"
key Down;   expect_at "3... Nf6"
key Left;   expect_at "3. Bc4"
[ ! -e "$run/study.pgn" ] || fail "nothing new was played, so no study file should be written"

# A third reply played on the board joins the other two.
click_square d7
shot 04-selected
expect_marks "f1>c4"
click_square d6
expect_at "3... d6"
expect_marks "d7>d6"
expect_moves "1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5 (3... Nf6) (3... d6) *"
shot 05-added
key Up;     expect_at "3... Nf6"
key Up;     expect_at "3... Bc5"
key Up;     expect_at "3... d6"
key Down;   expect_at "3... Bc5"

# Replaying a known reply goes to it instead of adding it twice.
key Left;   expect_at "3. Bc4"
click_square g8
click_square f6
expect_at "3... Nf6"
expect_saved "3. Bc4 Bc5 (3... Nf6) (3... d6) *"

# Dragging works too, and continues whichever line is on the board.
drag e1 g1
expect_at "4. O-O"
expect_marks "e1>g1"
expect_saved "3. Bc4 Bc5 (3... Nf6 4. O-O) (3... d6) *"
shot 06-continued

# Deleting a move leaves the rest alone.
key Delete; expect_at "3... Nf6"
expect_saved "3. Bc4 Bc5 (3... Nf6) (3... d6) *"
key Home;   expect_at "Start"
expect_marks ""
key End;    expect_at "3... Nf6"

# A few moves into one reply, a single key returns to where the replies part,
# ready to pick the other one.
key Up;     expect_at "3... Bc5"
drag c2 c3
expect_at "4. c3"
click_square g8
click_square f6
expect_at "4... Nf6"
drag d2 d4
expect_at "5. d4"
expect_marks "d2>d4"
shot 07-deep
# After the jump the mark is on the move that led to the fork, and choosing a
# reply there does not move it.
key b;      expect_at "3. Bc4"
expect_marks "f1>c4"
shot 08-jumped-back
key Down
expect_marks "f1>c4"
shot 08-chosen
key Right;  expect_at "3... Nf6"
# The line that was left is still there, and one move back is still one move.
key Up;     expect_at "3... Bc5"
key End;    expect_at "5. d4"
key Left;   expect_at "4... Nf6"
key b;      expect_at "3. Bc4"
# With no fork further back the key stays put.
key b
shot 09-no-fork-behind
# The labelled button beside the arrows makes the same jump as the key, and
# does nothing once there is no fork left behind.
key Right;  expect_at "3... Bc5"
key End;    expect_at "5. d4"
shot 09-button-ready
click_fork_button
expect_at "3. Bc4"
expect_marks "f1>c4"
click_fork_button
sleep 0.3
expect_at "3. Bc4"
key Right;  expect_at "3... Bc5"
key End;    expect_at "5. d4"
key b;      expect_at "3. Bc4"
key Right;  expect_at "3... Bc5"
key Down;   expect_at "3... Nf6"
expect_saved "3. Bc4 Bc5 (3... Nf6) (3... d6) 4. c3 Nf6 5. d4 *"

# Closing remembers the place; reopening returns to it with everything intact.
stop_app
expect_saved '[StudyCursor "e4 e5 Nf3 Nc6 Bc4 Nf6"]'
start_app
expect_at "3... Nf6"
key Down;   expect_at "3... d6"
key Down;   expect_at "3... Bc5"
shot 10-reopened

# Deleting a move that has moves after it asks first; being told to quit while
# the question is open exits without deleting anything.
key Delete
sleep 0.5
stop_app
expect_saved "3. Bc4 Bc5 (3... Nf6) (3... d6) 4. c3 Nf6 5. d4 *"

finish "gui test"
