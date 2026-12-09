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

The moves tried from a position stay in the order you played them. The first one is
the main line and stays the main line; each later one goes after those already there.
The study is saved in that order and reopens in it.

| To | Do |
| --- | --- |
| Step back or forward | `←` `→`, or the arrow buttons |
| Jump back to the nearest fork behind you (a position with more than one move tried) | The "Back to fork" button, or `B` |
| Flip between the moves tried from one position | `↑` `↓`, or click one under "Moves tried here" |
| Swap the reply you are in for the other one at the first fork behind you, and back | `S` |
| Go to any move | Click it in the move list, or under "Next move" |
| Jump to the start or the end of the line | `Home` `End` |
| Delete the current move and what follows it | `Delete` (asks first if moves follow) |
| See the board from the other side | `F` |

Stepping forward follows the move you looked at last. Where a position has several
moves tried, arrows on the board show them all.

`S` swaps between the replies at the first fork on the way from the start to where
you stand, whether they came from the file or were played on the board. It works from
a reply and from any move in its lines. Where the other reply has the same moves
after it, you land on the same move there; where it does not, you land on the reply
itself. The move you pressed `S` on is kept: wander in the other reply as you like,
step, jump back to the fork, play moves there, even close and reopen the study, and
the next `S` brings you back to it. The place is given up once you stand on a
different reply some other way, or when the move is deleted. A fork further down,
inside a reply, is part of that reply: `S` does not swap its moves, `↑` `↓` do. Where
more than two replies were tried, `S` goes to the one you were in last and `↑` `↓` step
through them all.

Each press says at the bottom of the panel where it took you: the move by name, or
that the other reply has no such move and you are on the reply itself, with the move
`S` will take you back to. With no other reply on the way to where you stand it says
there is nothing to swap, and changes nothing.

Two colours point things out and are never shared:

- **Gold** is the move that led to the position on the board. The square the piece
  arrived on is solid gold and the square it left is a gold outline. The same move is
  highlighted in the move list, beside the title, and under "Moves tried here".
- **Green** is the move about to be played: the arrow for the reply `→` will step into,
  its row under "Next move", and a piece you have picked up.

Where several moves were tried from one position, a grey **main line** tag marks the
one that is saved outside the parentheses: the one played first. It is on that move's
row under "Moves tried here" and "Next move", looks the same whether the row is gold,
green or neither, and does not move when you switch or swap between the moves.

## Where the study is kept

Changes are saved as you make them to `study.pgn` in the folder you run from, and the
board reopens where you left it. `fixtures/opening.pgn` is only read. Remove `study.pgn`
to start again from the starter study.

`study.pgn` is ordinary PGN with the alternatives in parentheses, plus a few extra
headers: `StudyCursor` for the place you left and, while `S` has a move to bring you
back to, `StudySwapBack` and `StudySwapReply` for that move and the reply you went to.
To work on another file, run `build/chess-study other.pgn`. A file holds one game.
Comments and annotation marks in a file are kept when it is saved but are not shown yet.

## Tests

    make test        # rules, notation and the move tree
    make test-gui    # drives the real window on a hidden display (needs Xvfb and xdotool)
    make check       # both
