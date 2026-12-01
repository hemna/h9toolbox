# Brick Breaker

Bounce the ball off a paddle and clear a wall of 30 bricks. Each brick adds one point. The round ends when you miss the ball or break the last brick.

## Open the game

In App Manager, add **Brick Breaker** from **Games** and select **Write to radio**. On the radio, press **Menu**, open **Games**, and select **Brick Breaker**. The ball starts moving as soon as the game opens. [App Manager guide](../guide/App-Manager.md)

## Controls

| Key | Action |
| --- | --- |
| **Menu** | Move the paddle left. Hold to keep moving. |
| **Back** | Move the paddle right. Hold to keep moving. |
| **Up** | Start a new round from **GAME OVER**. |

## Score and exit

Your score appears in the upper-right corner during play and again on the **GAME OVER** screen. A full clear shows that same screen with a score of 30. **Up** resets the score and replaces the brick wall.

To leave, turn the radio off and back on with the keypad released. **Back** is a paddle control throughout the round. Each new launch starts a fresh game.

[Back to Apps](../Apps.md) · [Game source](https://github.com/melidosian/h9toolbox/blob/c65557410233b227a31057808365328e227c3274/firmware-research/brick-breaker/src/game.s)
