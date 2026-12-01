# 8 Ball Pool

Clear the eight colored balls in as few shots as you can, then sink the black 8-ball. This is a single-player game on one radio.

## Open the game

In the App Manager catalog for H9 Toolbox Firmware v0.1.10-rc.11, add **8 Ball Pool** from **Games** and select **Write to radio**. On the radio, press **Menu**, open **Games**, and select **8 Ball Pool**. The balls are racked and ready for your first shot. [App Manager guide](../guide/App-Manager.md)

## Controls

| Key | Action |
| --- | --- |
| **4** or **6** | Turn the aim counterclockwise or clockwise by five degrees. |
| **1** or **3** | Turn the aim counterclockwise or clockwise by one degree. |
| **2** or **8** | Increase or decrease shot power one step. |
| **5** | Shoot. |
| `*` | Pause or resume. |
| **Back** | Return to Toolbox, including while paused or on a result screen. |

## Take a shot

Use the yellow dotted line to aim, then adjust the power bar above the table. On the RC11 catalog app, tap again for each aim or power adjustment. The power bar turns red at high settings. Press **5** and let the balls come to rest before lining up the next shot.

The **S** counter records your shots. If you pocket the white cue ball and play continues, the game puts it back on the table and adds a penalty shot. Sinking the 8-ball while colored balls remain shows **8-BALL FOUL**. Sink the 8-ball after clearing the colors to win. After a result, press **5** to rack again or **Back** to leave.

The separate local test build at `57baef1` adds held aim and power controls. Repeat starts after 500 ms and advances one step every 300 ms. A tap still takes one step. Host tests passed, with radio testing pending.

[Back to Apps](../Apps.md) · [Game source](https://github.com/melidosian/h9toolbox/blob/c65557410233b227a31057808365328e227c3274/firmware-research/module-loader/modules/pool/pool.c)
