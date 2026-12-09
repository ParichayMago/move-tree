#!/usr/bin/env bash
# The swap key, S: from a reply at a fork, or anywhere down its line, it changes
# places with another reply and comes back to the same place when pressed again.
# Drives the real window on a private, invisible X display. Set SHOTS=dir to
# keep screenshots.
set -euo pipefail
# shellcheck source=tests/gui_lib.sh
. "$(dirname "$0")/gui_lib.sh"

start_app
expect_at "3. Bc4"

# With no fork behind there is no other reply to go to. The key says so and
# stays put: at the fork itself, at the start, and on the way to the fork.
at_fork="S swaps the reply you are in. Step into one of these first."
expect_nothing_to_swap "3. Bc4" "$at_fork"
expect_marks "f1>c4"
key Home;   expect_at "Start"
expect_feedback "-"
expect_nothing_to_swap "Start"
key Right;  expect_at "1. e4"
expect_nothing_to_swap "1. e4"
expect_marks "e2>e4"
expect_list_mark "1. e4"

# Standing on one reply, the key goes to the other: board, mark and move list.
key End;    expect_at "3... Bc5"
expect_marks "f8>c5"
shot swap-01-bc5
key s;      expect_at "3... Nf6"
expect_marks "g8>f6"
expect_list_mark "3... Nf6"
shot swap-02-nf6
# Pressed again it comes back.
key s;      expect_at "3... Bc5"
expect_marks "f8>c5"
expect_list_mark "Bc5"
# Shift makes no difference.
key S;      expect_at "3... Nf6"
key S;      expect_at "3... Bc5"
[ ! -e "$run/study.pgn" ] || fail "swapping replies should not write anything"

# At the fork the arrows still choose which reply stepping forward takes, and
# the swap key leaves that choice alone.
key Left;   expect_at "3. Bc4"
after key Down
expect_at "3. Bc4"
expect_marks "f1>c4"
expect_nothing_to_swap "3. Bc4" "$at_fork"
key Right;  expect_at "3... Nf6"
key Left;   expect_at "3. Bc4"
after key Up
expect_at "3. Bc4"
key Right;  expect_at "3... Bc5"

# A few moves down the first reply, the key still reaches the other reply in
# one press, and the next press returns to the move it was pressed on.
play c2 c3; expect_at "4. c3"
play g8 f6; expect_at "4... Nf6"
play d2 d4; expect_at "5. d4"
key Left;   expect_at "4... Nf6"
key Left;   expect_at "4. c3"
shot swap-03-mid-line
key s;      expect_at "3... Nf6"
expect_marks "g8>f6"
expect_list_mark "3... Nf6"
shot swap-04-other-reply
key s;      expect_at "4. c3"
expect_marks "c2>c3"
expect_list_mark "4. c3"
# The line underneath is as it was, and nothing was added or lost.
key End;    expect_at "5. d4"
expect_moves "1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5 (3... Nf6) 4. c3 Nf6 5. d4 *"

# The move the key was pressed on is kept while the board moves on in the other
# reply, even by a move played there, and the next press brings it back.
key s;      expect_at "3... Nf6"
drag e1 g1; expect_at "4. O-O"
key s;      expect_at "5. d4"
expect_marks "d2>d4"
expect_list_mark "5. d4"
# Coming back uses that place up. The next press goes by the moves again: to
# the other reply itself, which has no 5. d4, and not to the 4. O-O just left.
key s;      expect_at "3... Nf6"
key s;      expect_at "5. d4"
expect_moves "1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5 (3... Nf6 4. O-O) 4. c3 Nf6 5. d4 *"

# Standing on a reply, the arrows flip between them as before, and the key
# follows on from wherever they left the board.
key b;      expect_at "3. Bc4"
key Right;  expect_at "3... Bc5"
key Down;   expect_at "3... Nf6"
key Up;     expect_at "3... Bc5"
key Down;   expect_at "3... Nf6"
key s;      expect_at "3... Bc5"
key s;      expect_at "3... Nf6"
# Stepping about in the other reply, back to the fork and down its line, does
# not lose the move the key was pressed on.
key Up;     expect_at "3... Bc5"
key End;    expect_at "5. d4"
key Left;   expect_at "4... Nf6"
key Left;   expect_at "4. c3"
key s;      expect_at "3... Nf6"
key Left;   expect_at "3. Bc4"
key Right;  expect_at "3... Nf6"
key Right;  expect_at "4. O-O"
key b;      expect_at "3. Bc4"
key Right;  expect_at "3... Nf6"
key s;      expect_at "4. c3"
# Standing on a different reply does: then the key goes by the moves again.
key s;      expect_at "3... Nf6"
key Up;     expect_at "3... Bc5"
key Down;   expect_at "3... Nf6"
key s;      expect_at "3... Bc5"
key s;      expect_at "3... Nf6"

# A reply played on the board is swapped like one that came from the file: one
# press goes back to the reply that was on the board before it. With three
# replies that is not simply the next one in the list, which here is 3... Bc5.
key Left;   expect_at "3. Bc4"
play d7 d6; expect_at "3... d6"
expect_moves "1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5 (3... Nf6 4. O-O) (3... d6) 4. c3 Nf6 5. d4 *"
key s;      expect_at "3... Nf6"
key s;      expect_at "3... d6"
# The arrows step through all three, and the key then swaps the last two.
key Down;   expect_at "3... Bc5"
key Down;   expect_at "3... Nf6"
key Down;   expect_at "3... d6"
key s;      expect_at "3... Nf6"
key s;      expect_at "3... d6"
# With a place kept in one reply, standing on a third gives it up as well.
key Up;     expect_at "3... Nf6"
key Up;     expect_at "3... Bc5"
key End;    expect_at "5. d4"
key s;      expect_at "3... Nf6"
key Down;   expect_at "3... d6"
key Up;     expect_at "3... Nf6"
key s;      expect_at "3... d6"
key s;      expect_at "3... Nf6"
key Down;   expect_at "3... d6"

# A reply that is deleted is forgotten as one to swap to; the others are not.
key Delete; expect_at "3. Bc4"
expect_moves "1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5 (3... Nf6 4. O-O) 4. c3 Nf6 5. d4 *"
key Right;  expect_at "3... Bc5"
key s;      expect_at "3... Nf6"
key s;      expect_at "3... Bc5"
# Deleting a move in the reply being stood in leaves the place kept in the other.
key End;    expect_at "5. d4"
key s;      expect_at "3... Nf6"
key s;      expect_at "5. d4"
key Delete; expect_at "4... Nf6"
expect_moves "1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5 (3... Nf6 4. O-O) 4. c3 Nf6 *"
key s;      expect_at "3... Nf6"
key Right;  expect_at "4. O-O"
key Delete; expect_at "3... Nf6"
expect_moves "1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5 (3... Nf6) 4. c3 Nf6 *"
key s;      expect_at "4... Nf6"
expect_marks "g8>f6"
expect_list_mark "Nf6"

# Deleting a whole reply and playing it in again starts it afresh.
key Left;   expect_at "4. c3"
key Left;   expect_at "3... Bc5"
key Delete
confirm_delete
expect_at "3. Bc4"
expect_moves "1. e4 e5 2. Nf3 Nc6 3. Bc4 Nf6 *"
expect_nothing_to_swap "3. Bc4"
play f8 c5; expect_at "3... Bc5"
play c2 c3; expect_at "4. c3"
key s;      expect_at "3... Nf6"
key s;      expect_at "4. c3"
expect_moves "1. e4 e5 2. Nf3 Nc6 3. Bc4 Nf6 (3... Bc5 4. c3) *"

# The study reopens where the key left it, and the key works from there.
stop_app
expect_saved '[StudyCursor "e4 e5 Nf3 Nc6 Bc4 Bc5 c3"]'
start_app
expect_at "4. c3"
key s;      expect_at "3... Nf6"
key s;      expect_at "4. c3"

# A kept place that is deleted, here along with everything after 3. Bc4, is
# given up and is not saved with what is left of the study.
key s;      expect_at "3... Nf6"
key Left;   expect_at "3. Bc4"
key Delete
confirm_delete
expect_at "2... Nc6"
expect_moves "1. e4 e5 2. Nf3 Nc6 *"
play f1 c4; expect_at "3. Bc4"
play f8 c5; expect_at "3... Bc5"
expect_nothing_to_swap "3... Bc5"
stop_app
expect_moves "1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5 *"
! grep -q StudySwap "$study" || fail "a place that was deleted is still in the file"

finish "swap test"
