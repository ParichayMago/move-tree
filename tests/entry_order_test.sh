#!/usr/bin/env bash
# Replies stay in the order they were played: the first is the main line and a
# later one never goes in front of it, in the window, in the saved file and when
# the file is opened again. S swaps between them both ways in either order, and
# the grey "main line" mark stays on the first reply whichever is on the board.
# Each study here is started from the initial position. Drives the real window
# on a private, invisible X display. Set SHOTS=dir to keep screenshots.
set -euo pipefail
# shellcheck source=tests/gui_lib.sh
. "$(dirname "$0")/gui_lib.sh"

# First 3... Bc5, then 3... Nf6: Bc5 is the main line.
new_study first.pgn
play f8 c5; expect_at "3... Bc5"
expect_nothing_to_swap "3... Bc5"
key Left;   expect_at "3. Bc4"
play g8 f6; expect_at "3... Nf6"
expect_marks "g8>f6"
expect_list "1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5|(3... Nf6)"
expect_list_mark "3... Nf6"
expect_moves "1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5 (3... Nf6) *"
# The reply saved outside the parentheses is the one marked, not the one on the board.
expect_main_line tried "3... Bc5"
expect_main_mark_grey
shot order-01-bc5-then-nf6
# One press goes back to the reply that was on the board before this one was
# played, and the next returns. The mark does not move, and is grey on the gold row too.
key s;      expect_at "3... Bc5"
expect_marks "f8>c5"
expect_list_mark "Bc5"
expect_main_line tried "3... Bc5"
expect_main_mark_grey
shot order-01-swapped-to-main
key s;      expect_at "3... Nf6"
expect_marks "g8>f6"
expect_main_line tried "3... Bc5"
expect_main_mark_grey
key s;      expect_at "3... Bc5"
expect_main_line tried "3... Bc5"
# At the fork it is on the same reply, whichever one stepping forward would take.
key Left;   expect_at "3. Bc4"
expect_main_line tried "-"
expect_main_line next "3... Bc5"
expect_main_mark_grey
shot order-01-fork-main-followed
after key Down
expect_main_line next "3... Bc5"
expect_main_mark_grey
shot order-01-fork-other-followed
key Right;  expect_at "3... Nf6"
expect_main_line tried "3... Bc5"
expect_main_line next "-"
key s;      expect_at "3... Bc5"
stop_app
expect_moves "1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5 (3... Nf6) *"

# First 3... Nf6, then 3... Bc5: Nf6 is the main line and stays it.
new_study second.pgn
play g8 f6; expect_at "3... Nf6"
expect_nothing_to_swap "3... Nf6"
expect_moves "1. e4 e5 2. Nf3 Nc6 3. Bc4 Nf6 *"
key Left;   expect_at "3. Bc4"
play f8 c5; expect_at "3... Bc5"
expect_marks "f8>c5"
expect_list "1. e4 e5 2. Nf3 Nc6 3. Bc4 Nf6|(3... Bc5)"
expect_list_mark "3... Bc5"
expect_moves "1. e4 e5 2. Nf3 Nc6 3. Bc4 Nf6 (3... Bc5) *"
expect_main_line tried "3... Nf6"
expect_main_mark_grey
shot order-02-nf6-then-bc5
key s;      expect_at "3... Nf6"
expect_marks "g8>f6"
expect_list_mark "Nf6"
expect_main_line tried "3... Nf6"
expect_main_mark_grey
shot order-02-swapped-to-main
key s;      expect_at "3... Bc5"
expect_marks "f8>c5"
expect_main_line tried "3... Nf6"
expect_main_mark_grey
key Left;   expect_at "3. Bc4"
expect_main_line next "3... Nf6"
expect_main_mark_grey
after key Up
expect_main_line next "3... Nf6"
expect_main_mark_grey
after key Down
key Right;  expect_at "3... Bc5"
expect_main_line tried "3... Nf6"
stop_app
expect_moves "1. e4 e5 2. Nf3 Nc6 3. Bc4 Nf6 (3... Bc5) *"

# Opened again, the study is in the order it was saved in, and the key swaps
# both ways there too.
start_app second.pgn
expect_at "3... Bc5"
expect_list "1. e4 e5 2. Nf3 Nc6 3. Bc4 Nf6|(3... Bc5)"
expect_main_line tried "3... Nf6"
expect_main_mark_grey
key s;      expect_at "3... Nf6"
expect_main_line tried "3... Nf6"
key s;      expect_at "3... Bc5"
expect_main_line tried "3... Nf6"
# Replies added now go after the two already there, in the order played, even
# one whose name would sort ahead of them.
key Left;   expect_at "3. Bc4"
play d7 d6; expect_at "3... d6"
expect_moves "1. e4 e5 2. Nf3 Nc6 3. Bc4 Nf6 (3... Bc5) (3... d6) *"
# With a third reply the mark is still on the first one, and on that one only.
expect_main_line tried "3... Nf6"
expect_main_mark_grey
shot order-02-third-reply
key s;      expect_at "3... Bc5"
expect_main_line tried "3... Nf6"
key s;      expect_at "3... d6"
expect_main_line tried "3... Nf6"
key Left;   expect_at "3. Bc4"
play f8 e7; expect_at "3... Be7"
expect_list "1. e4 e5 2. Nf3 Nc6 3. Bc4 Nf6|(3... Bc5)|(3... d6)|(3... Be7)"
expect_moves "1. e4 e5 2. Nf3 Nc6 3. Bc4 Nf6 (3... Bc5) (3... d6) (3... Be7) *"
expect_main_line tried "3... Nf6"
key s;      expect_at "3... d6"
key s;      expect_at "3... Be7"
key Left;   expect_at "3. Bc4"
expect_main_line next "3... Nf6"
expect_main_mark_grey
key Right;  expect_at "3... Be7"
stop_app
start_app second.pgn
expect_at "3... Be7"
expect_list "1. e4 e5 2. Nf3 Nc6 3. Bc4 Nf6|(3... Bc5)|(3... d6)|(3... Be7)"
expect_main_line tried "3... Nf6"
expect_main_mark_grey
key Up;     expect_at "3... d6"
key Up;     expect_at "3... Bc5"
key Up;     expect_at "3... Nf6"
expect_main_line tried "3... Nf6"
expect_main_mark_grey
key Up;     expect_at "3... Be7"
stop_app
expect_moves "1. e4 e5 2. Nf3 Nc6 3. Bc4 Nf6 (3... Bc5) (3... d6) (3... Be7) *"

# A one-move try far back does not go in front of the line already played.
new_study third.pgn
key Home;   expect_at "Start"
key Right;  expect_at "1. e4"
play c7 c5; expect_at "1... c5"
expect_list "1. e4 e5|(1... c5)|2. Nf3 Nc6 3. Bc4"
expect_moves "1. e4 e5 (1... c5) 2. Nf3 Nc6 3. Bc4 *"
expect_main_line tried "1... e5"
expect_main_mark_grey
shot order-03-late-try
key s;      expect_at "1... e5"
expect_main_line tried "1... e5"
key s;      expect_at "1... c5"
expect_main_line tried "1... e5"
stop_app

# With only one reply saved, pressing the key says there is nothing to swap and
# changes nothing: not the place, not the list, not a byte of the file.
new_study single.pgn
play f8 c5; expect_at "3... Bc5"
stop_app
expect_moves "1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5 *"
cp "$study" "$work/single-before.pgn"
start_app single.pgn
expect_at "3... Bc5"
expect_feedback "-"
expect_nothing_to_swap "3... Bc5"
expect_marks "f8>c5"
expect_list "1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5"
expect_list_mark "Bc5"
shot order-04-nothing-to-swap
cmp "$study" "$work/single-before.pgn" || fail "pressing S with one reply changed the file"
stop_app
cmp "$study" "$work/single-before.pgn" || fail "pressing S with one reply changed the file"

finish "entry-order test"
