# Mineswiper

Reveal the 143 safe squares on a 15-by-11 board with 22 hidden mines. The first square you open and its surrounding squares are mine-free.

## Open the game

In the App Manager catalog for H9 Toolbox Firmware v0.1.10-rc.11, add **Mineswiper** from **Games** and select **Write to radio**. On the radio, press **Menu**, open **Games**, and select **Mineswiper**. Older app bundles may use the name **Mines**. [App Manager guide](../guide/App-Manager.md)

## Controls

| Key | Action |
| --- | --- |
| **2** | Move the yellow cursor up. |
| **4** | Move the cursor left. |
| **6** | Move the cursor right. |
| **8** or **5** | Move the cursor down. |
| **0** | Open a covered, unflagged square. |
| `*` | Flag or unflag a covered square. |
| `#` | Start a new board. |
| **Back** | Return to Toolbox. |

## Read the board

A number shows how many mines are in the adjoining squares, including diagonal neighbors. A square with zero neighboring mines opens the surrounding safe area automatically. Flag squares you believe contain mines. To open a flagged square, remove its flag first.

The flag count starts at 22 and decreases each time you place a flag. It tracks the flags you have placed. You win when every safe square is open, with flags optional. If you hit a mine, **BOOM!** appears and the board reveals all mines. After either result, press `#` for a new board or **Back** to leave.

[Back to Apps](../Apps.md) · [Game source](https://github.com/melidosian/h9toolbox/blob/c65557410233b227a31057808365328e227c3274/firmware-research/module-loader/modules/mines/mines.c)
