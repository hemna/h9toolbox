# Bomberman

Recover two energy cores from a maze, then reach the exit before a patrol or a charge blast catches you.

## Open the game

In App Manager, add **Bomberman** from **Games** and select **Write to radio**. On the radio, press **Menu** from the channel screen and open **Games → BOMBERMAN**. The first maze starts immediately. [App Manager guide](../guide/App-Manager.md)

## Controls

| Key | Action |
| --- | --- |
| **2**, **4**, **6**, **8** | Move up, left, right, or down. **Up** also moves up, and **Down** or **5** also moves down. |
| **0** | Set a timed charge on your square. |
| **\*** | Pause or resume. |
| **#** | Retry the same maze after **OUT**, or open the next maze after **CLEAR**. |
| **Back** | Leave the game. |

## How to play

1. Look for cyan cores inside the orange foam. Set a charge beside a blocked route and move clear. The fuse lasts about 1.4 seconds.
2. A blast travels up to two squares in each of the four directions. Walls stop it, and foam stops it after breaking. You can place another charge after the blast clears.
3. Walk over both revealed cores. The exit turns green when both have been collected. Avoid the two moving patrols and step onto the exit.

[Back to Apps](../Apps.md) · [Game source](https://github.com/melidosian/h9toolbox/blob/c65557410233b227a31057808365328e227c3274/firmware-research/module-loader/modules/fuse_maze/fuse_maze.c)
