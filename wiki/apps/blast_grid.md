# Bomberman 2

Clear six gems from a generated board with three pulse anchors. The board waits while you plan.

## Open the game

In App Manager, add **Bomberman 2** from **Games** and select **Write to radio**. On the radio, press **Menu** from the channel screen and open **Games → BOMBERMAN2**. [App Manager guide](../guide/App-Manager.md)

## Controls

| Key | Action |
| --- | --- |
| **2**, **4**, **6**, **8** | Move the cursor up, left, right, or down. **Up** also moves up, and **Down** or **5** also moves down. |
| **0** | Place an anchor on an empty square or remove an unfired anchor. |
| **#** | Fire all placed anchors together. After **CLEAR**, open the next puzzle. |
| **\*** | Reset the same puzzle and recover the full anchor budget. |
| **Back** | Leave the game. |

## How to play

1. Look for gem pairs you can reach from the same empty square. Each anchor sends a pulse up to two squares in each of the four directions.
2. Gray stone blocks the pulse. A striped shield takes the pulse and breaks, stopping that pulse at the shield. If you need to reach behind a shield, fire in separate batches. All pulses in one batch see the board as it was before firing.
3. Clear all six gems. Firing spends the anchors you placed. If **OUT** appears, press **\*** to retry that board.

[Back to Apps](../Apps.md) · [Game source](https://github.com/melidosian/h9toolbox/blob/c65557410233b227a31057808365328e227c3274/firmware-research/module-loader/modules/blast_grid/blast_grid.c)
