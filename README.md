# Chess study board

First try: enter a short main line, go back a move and try a different reply; make both possibilities easy to revisit. Later variations, comments, training, portable games and analysis.

fixtures/opening.pgn has both approved Italian Game continuations from the same position.

## Run it

    make run

Needs GTK 3 and a C compiler. The first time, the board opens the starter study from
`fixtures/opening.pgn`, just after 1. e4 e5 2. Nf3 Nc6 3. Bc4, where the two replies part.

## Trying a different move

Play a move by clicking a piece and then a square, or by dragging. A move played where
another has already been tried is added beside it; nothing is replaced. Playing a move
that is already there just goes to it.

| To | Do |
| --- | --- |
| Step back or forward | `←` `→`, or the arrow buttons |
| Jump back to the nearest fork behind you (a position with more than one move tried) | The "Back to fork" button, or `B` |
| Flip between the moves tried from one position | `↑` `↓`, or click one under "Moves tried here" |
| Go to any move | Click it in the move list, or under "Next move" |
| Jump to the start or the end of the line | `Home` `End` |
| Delete the current move and what follows it | `Delete` (asks first if moves follow) |
| See the board from the other side | `F` |

Stepping forward follows the move you looked at last. Where a position has several
moves tried, arrows on the board show them all.

Two colours point things out and are never shared:

- **Gold** is the move that led to the position on the board. The square the piece
  arrived on is solid gold and the square it left is a gold outline. The same move is
  highlighted in the move list, beside the title, and under "Moves tried here".
- **Green** is the move about to be played: the arrow for the reply `→` will step into,
  its row under "Next move", and a piece you have picked up.

## Where the study is kept

Changes are saved as you make them to `study.pgn` in the folder you run from, and the
board reopens where you left it. `fixtures/opening.pgn` is only read. Remove `study.pgn`
to start again from the starter study.

`study.pgn` is ordinary PGN with the alternatives in parentheses, plus one extra header,
`StudyCursor`, for the place you left. To work on another file, run
`build/chess-study other.pgn`. A file holds one game. Comments and annotation marks in a
file are kept when it is saved but are not shown yet.

## Tests

    make test        # rules, notation and the move tree
    make test-gui    # drives the real window on a hidden display (needs Xvfb and xdotool)
    make check       # both
