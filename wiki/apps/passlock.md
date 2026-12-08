# Passlock

Passlock holds the Toolbox screen in a foreground app session until you enter a four-digit PIN. The PIN is stored in RAM for the current session. Power-cycling the radio clears it. Use the stock keypad lock for ordinary accidental key presses on the channel screen. [App catalog](../../firmware-research/module-loader/modules/catalog.json)

## Lock and unlock

1. Install **Passlock** with [App Manager](../guide/App-Manager.md).
2. On the radio, open **Menu → Radio Tools → Passlock**.
3. Press **Menu**. Enter four digits, then press **Menu** to submit. Repeat those digits on **CONFIRM PIN** and press **Menu** again.
4. At **SESSION LOCKED**, enter the four digits followed by **Menu**. The correct PIN returns you to Toolbox.

The screen masks each digit as an asterisk. Leading zeros are accepted. **Back** cancels when setting or confirming a PIN and clears all entered digits while locked. [App source](../../firmware-research/module-loader/modules/passlock/passlock.c)

## If a PIN entry fails

| Message or behavior | What to do |
| --- | --- |
| **PINS DIFFER** | Press any key to return to Toolbox, then reopen Passlock and enter the same PIN twice. |
| **INCORRECT PIN** | Wait for the next prompt and try again. |
| **Menu** appears to do nothing | Submit after all four positions show an asterisk. |
| PIN forgotten | Power-cycle the radio to clear the session. |

[App library](../Apps.md) · [Diaglock](lock_status.md) · [Upstream TDH9Apps project](https://github.com/dkxce/TDH9Apps) · [PIN flow tests](../../firmware-research/module-loader/modules/passlock/test_passlock.c)
