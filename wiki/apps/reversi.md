# Othello

Play an eight-by-eight game of Reversi against the radio. You play white and move first. The radio plays black. Aim to finish with more discs on the board.

## Open the game

In the App Manager catalog for H9 Toolbox Firmware v0.1.10-rc.11, add **Othello** from **Games** and select **Write to radio**. On the radio, press **Menu**, open **Games**, and select **Othello**. Older app bundles may use the name **Reversi**. [App Manager guide](../guide/App-Manager.md)

## Controls

| Key | Action |
| --- | --- |
| **2** | Move the yellow cursor up. |
| **4** | Move the cursor left. |
| **6** | Move the cursor right. |
| **8** or **5** | Move the cursor down. |
| **0** | Place a white disc. |
| `#` | Start a new game, including after a result. |
| **Back** | Return to Toolbox. |

## Legal moves and passes

Cyan dots mark your legal moves. A legal placement traps at least one unbroken line of black discs between your new disc and an existing white disc. The trapped discs turn white. One placement can flip discs in several directions, including diagonals. If the game shows **BAD!**, move the cursor to a cyan dot and try again.

The radio takes its turn automatically. **PASS** means the radio has no legal move. **SKIP** means you have no legal move, so the radio plays again. The game ends when neither side can move. The larger disc count wins, and equal counts draw. This app plays against the radio's built-in opponent.

[Back to Apps](../Apps.md) · [Game source](https://github.com/melidosian/h9toolbox/blob/c65557410233b227a31057808365328e227c3274/firmware-research/module-loader/modules/reversi/reversi.c)
