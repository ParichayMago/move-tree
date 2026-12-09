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

# With no fork behind there is only the one move to stand on, and the key does
# nothing at all: not at the fork itself, at the start, or on the way to it.
expect_ignored key s
key Home;   expect_at "Start"
expect_ignored key s
key Right;  expect_at "1. e4"
expect_ignored key s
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
expect_ignored key s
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

# The other reply keeps its place in the same way once it has a line of its own.
key s;      expect_at "3... Nf6"
drag e1 g1; expect_at "4. O-O"
key s;      expect_at "5. d4"
expect_marks "d2>d4"
key s;      expect_at "4. O-O"
expect_marks "e1>g1"
expect_list_mark "4. O-O"
key s;      expect_at "5. d4"
expect_moves "1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5 (3... Nf6 4. O-O) 4. c3 Nf6 5. d4 *"

# Places reached with the arrows count as well as those reached with the key:
# it goes back to wherever the board last stood in a different reply.
key b;      expect_at "3. Bc4"
key Right;  expect_at "3... Bc5"
key Down;   expect_at "3... Nf6"
key Up;     expect_at "3... Bc5"
key Down;   expect_at "3... Nf6"
key s;      expect_at "3... Bc5"
key s;      expect_at "3... Nf6"
# Stepping about inside one reply does not lose the place kept in the other.
key Up;     expect_at "3... Bc5"
key End;    expect_at "5. d4"
key Left;   expect_at "4... Nf6"
key Left;   expect_at "4. c3"
key s;      expect_at "3... Nf6"
key Left;   expect_at "3. Bc4"
key Right;  expect_at "3... Nf6"
key Right;  expect_at "4. O-O"
key s;      expect_at "4. c3"
key s;      expect_at "4. O-O"

# A reply played on the board is swapped like one that came from the file: one
# press goes back to the reply that was on the board before it. With three
# replies that is not simply the next one in the list, which here is 3... Bc5.
key Left;   expect_at "3... Nf6"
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

# Deleting the move the board is on forgets that place and no other.
key Up;     expect_at "3... Bc5"
key End;    expect_at "5. d4"
key s;      expect_at "3... Nf6"
key Right;  expect_at "4. O-O"
key s;      expect_at "5. d4"
key Delete; expect_at "4... Nf6"
expect_moves "1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5 (3... Nf6 4. O-O) (3... d6) 4. c3 Nf6 *"
key s;      expect_at "4. O-O"
key s;      expect_at "4... Nf6"

# A fork further down a reply is the nearest one behind the moves after it, so
# there the key swaps those moves and not the replies above.
key Left;   expect_at "4. c3"
key Left;   expect_at "3... Bc5"
play d2 d3; expect_at "4. d3"
key s;      expect_at "4. c3"
key Right;  expect_at "4... Nf6"
key s;      expect_at "4. d3"
key s;      expect_at "4... Nf6"
# Back on the reply itself, the key swaps replies again.
key Left;   expect_at "4. c3"
key Left;   expect_at "3... Bc5"
key s;      expect_at "4. O-O"
key s;      expect_at "3... Bc5"
expect_saved "3. Bc4 Bc5 (3... Nf6 4. O-O) (3... d6) 4. c3 (4. d3) 4..."

# Deleting a whole reply forgets every place in it, the fork inside it included,
# so the same moves played in again start afresh. The other reply keeps its place.
key Delete
confirm_delete
expect_at "3. Bc4"
expect_moves "1. e4 e5 2. Nf3 Nc6 3. Bc4 Nf6 (3... d6) 4. O-O *"
play f8 c5; expect_at "3... Bc5"
play c2 c3; expect_at "4. c3"
key Left;   expect_at "3... Bc5"
play d2 d3; expect_at "4. d3"
key s;      expect_at "4. c3"
key s;      expect_at "4. d3"
key Left;   expect_at "3... Bc5"
key s;      expect_at "4. O-O"
key s;      expect_at "3... Bc5"
expect_moves "1. e4 e5 2. Nf3 Nc6 3. Bc4 Nf6 (3... d6) (3... Bc5 4. c3 (4. d3)) 4. O-O *"

# The study reopens where the key left it, with no memory of earlier places:
# the key starts again with the next reply in the list, at its first move.
stop_app
expect_saved '[StudyCursor "e4 e5 Nf3 Nc6 Bc4 Bc5"]'
start_app
expect_at "3... Bc5"
key s;      expect_at "3... Nf6"
key s;      expect_at "3... Bc5"
stop_app

finish "swap test"
