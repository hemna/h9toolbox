# Maze Chase

Clear the dots and power pellets from a 25-by-19 maze while four prowlers chase you. You start with three lives. The tunnel across the middle row wraps around the screen.

## Open the game

In App Manager, add **Maze Chase** from **Games** and select **Write to radio**. On the radio, press **Menu**, open **Games**, and select **Maze Chase**. At the title screen, press **5** to turn sound on or off, then press a direction key to start. [App Manager guide](../guide/App-Manager.md)

## Controls

| Key | Action |
| --- | --- |
| **2** or **Up** | Steer up. |
| **4** | Steer left. |
| **6** | Steer right. |
| **8** or **Down** | Steer down. |
| **Menu** | Pause or resume. After **GAME OVER**, play again. |
| **Back** | Return to Toolbox from the title screen, during play, or after the result. |

## Play a round

The player keeps moving through open corridors. You can press a direction before you reach a corner. The game takes that turn at the next opening in the chosen direction.

A dot is worth 10 points. A corner power pellet is worth 50 points and briefly turns active prowlers blue so you can catch them. Consecutive catches during one pellet are worth 200, 400, 800, and 1,600 points. Contact with a prowler in its regular color costs a life. After a lost life, you resume with the dots and pellets you already cleared still gone.

Clear the maze to advance. Prowlers get faster on early levels, and the blue period shortens. The best score stays available while the game is open. The speaker sound effects are experimental. To play silently, turn sound off on the title screen before starting.

[Back to Apps](../Apps.md) · [Game source](https://github.com/melidosian/h9toolbox/blob/c65557410233b227a31057808365328e227c3274/firmware-research/module-loader/modules/maze/maze.c)
