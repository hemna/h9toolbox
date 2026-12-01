# Tetris

Stack falling pieces in an eight-column pit and clear rows to reach 12 charge before the stack reaches the top.

## Open the game

In App Manager, add **Tetris** from **Games** and select **Write to radio**. On the radio, press **Menu** from the channel screen and open **Games → TETRIS**. The first piece starts falling immediately. [App Manager guide](../guide/App-Manager.md)

## Controls

| Key | Action |
| --- | --- |
| **4** and **6** | Shift left or right. |
| **2** | Rotate the current piece. |
| **8** | Drop and lock the piece in its marked landing position. |
| **\*** | Pause or resume. |
| **Back** | Leave the game. |

## How to play

1. Check **NEXT** for the upcoming piece. The dim markers in the pit show where the current piece will land if you drop it.
2. Fill a row across the full width to clear it. Clearing one row gives one charge. Clearing two or three with one piece gives three or six charge, respectively.
3. The pieces fall faster as the bar fills. **CHARGED** means you reached the goal. **PIT FULL** means the next piece could not enter. Press **Back** and reopen **TETRIS** to play again.

[Back to Apps](../Apps.md) · [Game source](https://github.com/melidosian/h9toolbox/blob/c65557410233b227a31057808365328e227c3274/firmware-research/module-loader/modules/stack_shift/stack_shift.c)
