# Snake

Guide the snake to the red food without hitting the walls or its own body. Each piece of food adds one segment and 10 points. The snake moves faster as your score rises.

## Open the game

In the App Manager catalog for H9 Toolbox Firmware v0.1.10-rc.11, add **Snake** from **Games** and select **Write to radio**. On the radio, press **Menu**, open **Games**, and select **Snake**. The snake starts moving to the right as soon as you open it. [App Manager guide](../guide/App-Manager.md)

## Controls

| Key | Action |
| --- | --- |
| **2** | Turn up. |
| **4** | Turn left. |
| **6** | Turn right. |
| **8** or **5** | Turn down. |
| `*` | Pause or resume. |
| **Back** | Return to Toolbox, including while paused. |

## Play a round

Turn at right angles to avoid collisions. A direct reversal is ignored. Plan the path before you pick up food so that you leave room for the longer snake to turn.

Hitting a wall or the body shows **GAME OVER**. Filling the entire 26-by-19 board shows **YOU WIN!**. Press any key on either result screen to return to Toolbox. Open **Snake** again for a fresh round.

[Back to Apps](../Apps.md) · [Game source](https://github.com/melidosian/h9toolbox/blob/c65557410233b227a31057808365328e227c3274/firmware-research/module-loader/modules/snake/snake.c)
