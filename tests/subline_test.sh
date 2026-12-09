#!/usr/bin/env bash
# Both replies at 3. Bc4 with short lines of their own: 4. c3 and 4. d3 under
# 3... Bc5, only 4. d3 under 3... Nf6, in a study started from the initial
# position. S swaps the replies and not White's tries. It lands on the same
# move in the other reply where there is one and on the reply itself where
# there is not, and brings the move it was pressed on back from wherever the
# board has wandered to in the other reply. The same after the study is closed
# and opened again.
#
# usage: subline_test.sh bc5|nf6    (the reply played first, the main line)
#
# Drives the real window on a private, invisible X display. Set SHOTS=dir to
# keep screenshots.
set -euo pipefail
# shellcheck source=tests/gui_lib.sh
. "$(dirname "$0")/gui_lib.sh"

order=${1:-bc5}
to_fork="e4 e5 Nf3 Nc6 Bc4"
opening="1. e4 e5 2. Nf3 Nc6 3. Bc4"

# How the move list reads with each of the five moves highlighted, and how the
# study is saved. Two moves are written "4. d3"; the highlight tells them apart.
case "$order" in
bc5)
    main_reply="3... Bc5"
    list="$opening Bc5|(3... Nf6 4. d3)|4. c3|(4. d3)"
    at_bc5="$opening [Bc5]|(3... Nf6 4. d3)|4. c3|(4. d3)"
    at_nf6="$opening Bc5|([3... Nf6] 4. d3)|4. c3|(4. d3)"
    at_nf6_d3="$opening Bc5|(3... Nf6 [4. d3])|4. c3|(4. d3)"
    at_bc5_c3="$opening Bc5|(3... Nf6 4. d3)|[4. c3]|(4. d3)"
    at_bc5_d3="$opening Bc5|(3... Nf6 4. d3)|4. c3|([4. d3])"
    saved="$opening Bc5 (3... Nf6 4. d3) 4. c3 (4. d3) *"
    saved_longer="$opening Bc5 (3... Nf6 4. d3 Bc5) 4. c3 (4. d3) *"
    ;;
nf6)
    main_reply="3... Nf6"
    list="$opening Nf6|(3... Bc5 4. c3|(4. d3))|4. d3"
    at_bc5="$opening Nf6|([3... Bc5] 4. c3|(4. d3))|4. d3"
    at_nf6="$opening [Nf6]|(3... Bc5 4. c3|(4. d3))|4. d3"
    at_nf6_d3="$opening Nf6|(3... Bc5 4. c3|(4. d3))|[4. d3]"
    at_bc5_c3="$opening Nf6|(3... Bc5 [4. c3]|(4. d3))|4. d3"
    at_bc5_d3="$opening Nf6|(3... Bc5 4. c3|([4. d3]))|4. d3"
    saved="$opening Nf6 (3... Bc5 4. c3 (4. d3)) 4. d3 *"
    saved_longer="$opening Nf6 (3... Bc5 4. c3 (4. d3)) 4. d3 Bc5 *"
    ;;
*)
    echo "usage: $0 bc5|nf6" >&2
    exit 2
    ;;
esac

# What the window shows on each of the moves the key goes between: the move
# itself, the gold squares on the board, the highlight in the move list, and the
# moves tried beside it, with the gold row on this move and the grey main-line
# mark on the one of them that is saved first, which need not be this one.
on_bc5() {
    expect_at "3... Bc5"
    expect_path "$to_fork Bc5"
    expect_marks "f8>c5"
    expect_list_marked "$at_bc5"
    expect_reported tried-gold "3... Bc5"
    expect_main_line tried "$main_reply"
    expect_main_mark_grey
    expect_reported tried-keys "↑ ↓ or S to switch"
}

on_nf6() {
    expect_at "3... Nf6"
    expect_path "$to_fork Nf6"
    expect_marks "g8>f6"
    expect_list_marked "$at_nf6"
    expect_reported tried-gold "3... Nf6"
    expect_main_line tried "$main_reply"
    expect_main_mark_grey
    expect_reported tried-keys "↑ ↓ or S to switch"
}

on_nf6_d3() {
    expect_at "4. d3"
    expect_path "$to_fork Nf6 d3"
    expect_marks "d2>d3"
    expect_list_marked "$at_nf6_d3"
    expect_reported tried-gold "-"
    expect_main_line tried "-"
}

# 4. c3 and 4. d3 are White's tries inside the reply: the arrows flip them, S does not.
on_bc5_c3() {
    expect_at "4. c3"
    expect_path "$to_fork Bc5 c3"
    expect_marks "c2>c3"
    expect_list_marked "$at_bc5_c3"
    expect_reported tried-gold "4. c3"
    expect_main_line tried "4. c3"
    expect_main_mark_grey
    expect_reported tried-keys "↑ ↓ to switch"
}

on_bc5_d3() {
    expect_at "4. d3"
    expect_path "$to_fork Bc5 d3"
    expect_marks "d2>d3"
    expect_list_marked "$at_bc5_d3"
    expect_reported tried-gold "4. d3"
    expect_main_line tried "4. c3"
    expect_main_mark_grey
    expect_reported tried-keys "↑ ↓ to switch"
}

no_c3="3... Nf6 has no 4. c3, so you are on 3... Nf6 itself. Press S to go back to 4. c3."

on_nf6_path() {
    expect_at "3... Nf6"
    expect_path "$to_fork Nf6"
    expect_marks "g8>f6"
}

# Starts and ends on 4. d3 under 3... Bc5, with no place kept to swap back to.
# Each press of the key says at the bottom of the panel where it went.
full_pass() {
    # The same move in the other reply, and back to this one rather than to the fork.
    key s;      on_nf6_d3
    expect_feedback "Swapped to 4. d3 under 3... Nf6."
    shot "sub-$order-$1-nf6-d3"
    key s;      on_bc5_d3
    expect_feedback "Back on 4. d3 under 3... Bc5."
    shot "sub-$order-$1-bc5-d3"

    # 3... Nf6 has no 4. c3: the key lands on the reply itself, not on the 4. d3
    # it was on a moment ago, says why, and the next press brings 4. c3 back.
    key Up;     on_bc5_c3
    expect_feedback "-"
    key s;      on_nf6
    expect_feedback "$no_c3"
    shot "sub-$order-$1-nf6"
    key s;      on_bc5_c3
    expect_feedback "Back on 4. c3 under 3... Bc5."

    # Wandering in the other reply does not lose the move the key was pressed on:
    # stepping back to the fork and forward again, and on into the reply's line...
    key s;      on_nf6
    expect_feedback "$no_c3"
    key Left;   expect_at "3. Bc4"
    expect_feedback "-"
    key Right;  on_nf6
    key Right;  on_nf6_d3
    key s;      on_bc5_c3
    expect_feedback "Back on 4. c3 under 3... Bc5."
    shot "sub-$order-$1-back-after-wandering"
    # ...or jumping back to the fork with B.
    key s;      on_nf6
    key Right;  on_nf6_d3
    key b;      expect_at "3. Bc4"
    key Right;  on_nf6
    key s;      on_bc5_c3
    expect_feedback "Back on 4. c3 under 3... Bc5."

    # Standing on a different reply does: after that the key goes by the moves
    # again, here from one reply itself to the other and back.
    key s;      on_nf6
    key Up;     on_bc5
    key Down;   on_nf6
    key s;      on_bc5
    expect_feedback "Swapped to 3... Bc5."
    key s;      on_nf6
    expect_feedback "Back on 3... Nf6."

    key Up;     on_bc5
    key Right;  on_bc5_c3
    key Down;   on_bc5_d3
}

# Play in both replies and White's tries under them, the first reply first.
new_study "$order-first.pgn"
if [ "$order" = bc5 ]; then
    play f8 c5; expect_at "3... Bc5"
    play c2 c3; expect_at "4. c3"
    key Left;   expect_at "3... Bc5"
    play d2 d3; expect_at "4. d3"
    key Left;   expect_at "3... Bc5"
    key Left;   expect_at "3. Bc4"
    play g8 f6; expect_at "3... Nf6"
    play d2 d3; on_nf6_d3
    # Round to 4. d3 under 3... Bc5 with the arrows.
    key Left;   on_nf6
    key Up;     on_bc5
    key Right;  on_bc5_d3
else
    play g8 f6; expect_at "3... Nf6"
    play d2 d3; expect_at "4. d3"
    key Left;   expect_at "3... Nf6"
    key Left;   expect_at "3. Bc4"
    play f8 c5; expect_at "3... Bc5"
    play c2 c3; expect_at "4. c3"
    key Left;   expect_at "3... Bc5"
    play d2 d3; on_bc5_d3
fi
expect_list "$list"
expect_moves "$saved"

full_pass new

# Close with a place kept to swap back to, a move further on in the other
# reply: it is saved with the study and is still there when the file is opened.
key Up;     on_bc5_c3
key s;      on_nf6
key Right;  on_nf6_d3
stop_app
expect_moves "$saved"
expect_saved "[StudyCursor \"$to_fork Nf6 d3\"]"
expect_saved "[StudySwapBack \"$to_fork Bc5 c3\"]"
expect_saved "[StudySwapReply \"$to_fork Nf6\"]"
start_app "$order-first.pgn"
on_nf6_d3
expect_list "$list"
expect_feedback "-"
key Left;   on_nf6
key s;      on_bc5_c3
expect_feedback "Back on 4. c3 under 3... Bc5."
shot "sub-$order-back-after-reopening"

# The same swaps on the loaded file.
key Down;   on_bc5_d3
full_pass loaded

# Closed at the fork itself with a place kept, it is kept as well.
key Up;     on_bc5_c3
key s;      on_nf6
key Left;   expect_at "3. Bc4"
stop_app
expect_saved "[StudyCursor \"$to_fork\"]"
expect_saved "[StudySwapBack \"$to_fork Bc5 c3\"]"
start_app "$order-first.pgn"
expect_at "3. Bc4"
# A file opens with stepping forward set to its first reply.
[ "$order" = nf6 ] || after key Down
key Right;  on_nf6
key s;      on_bc5_c3

# Once it has been used the place is no longer in the file, and the study's
# moves are as they were throughout.
key Down;   on_bc5_d3
stop_app
expect_moves "$saved"
expect_saved "[StudyCursor \"$to_fork Bc5 d3\"]"
! grep -q StudySwap "$study" || fail "a place that was swapped back to is still in the file"
start_app "$order-first.pgn"
on_bc5_d3
key s;      on_nf6_d3
key s;      on_bc5_d3

# A move played in the other reply while wandering there keeps the place too.
key Up;     on_bc5_c3
key s;      on_nf6
key Right;  on_nf6_d3
play f8 c5; expect_at "4... Bc5"
expect_path "$to_fork Nf6 d3 Bc5"
expect_moves "$saved_longer"
expect_saved "[StudySwapBack \"$to_fork Bc5 c3\"]"
key s;      expect_at "4. c3"
expect_path "$to_fork Bc5 c3"
expect_marks "c2>c3"
expect_reported tried-gold "4. c3"
expect_feedback "Back on 4. c3 under 3... Bc5."

# A move the other reply only starts on is named with the move it would have
# followed, and once the other reply has it too, it is the same move and is named.
key Down;   expect_at "4. d3"
play d7 d6; expect_at "4... d6"
expect_path "$to_fork Bc5 d3 d6"
key s;      on_nf6_path
expect_feedback "3... Nf6 has no 4... d6 after 4. d3, so you are on 3... Nf6 itself. Press S to go back to 4... d6."
key Right;  expect_at "4. d3"
play d7 d6; expect_at "4... d6"
expect_path "$to_fork Nf6 d3 d6"
key s;      expect_at "4... d6"
expect_path "$to_fork Bc5 d3 d6"
expect_feedback "Back on 4... d6 under 3... Bc5."
key s;      expect_at "4... d6"
expect_path "$to_fork Nf6 d3 d6"
expect_marks "d7>d6"
expect_feedback "Swapped to 4... d6 under 3... Nf6."
key s;      expect_at "4... d6"
expect_path "$to_fork Bc5 d3 d6"
expect_feedback "Back on 4... d6 under 3... Bc5."
stop_app
! grep -q StudySwap "$study" || fail "a place that was swapped back to is still in the file"

finish "subline test, 3... ${order^} first"
