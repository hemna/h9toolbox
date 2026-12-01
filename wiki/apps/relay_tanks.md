# Battle City

Drive a rover through three arenas. Activate three relays in each arena, then reach the gate while dodging enemy drones.

## Open the game

In App Manager, add **Battle City** from **Games** and select **Write to radio**. On the radio, press **Menu** from the channel screen, open **Games → BATTLECITY**, and press **Menu** at the title screen. [App Manager guide](../guide/App-Manager.md)

## Controls

| Key | Action |
| --- | --- |
| **2**, **4**, **6**, **8** | Face and move up, left, right, or down. |
| **5** or **Menu** | Fire in the direction the rover faces. |
| **Back** | Leave the game. |

## How to play

1. Drive over the three yellow relays. Each one activates on contact and repairs one hull point if the rover is damaged. The rover starts each arena with three hull points.
2. Use the rover's gun to clear a path. You can have one shot in flight at a time. A drone that reaches the rover costs one hull point.
3. Drive into the green gate after the relay count reaches zero. Drones move faster in later arenas. **SIGNAL RESTORED** appears after the third gate.

If the hull reaches zero, press a key to leave **ROVER LOST**, then reopen **BATTLECITY** to try again.

[Back to Apps](../Apps.md) · [Game source](https://github.com/melidosian/h9toolbox/blob/c65557410233b227a31057808365328e227c3274/firmware-research/module-loader/modules/relay_tanks/relay_tanks.c)
