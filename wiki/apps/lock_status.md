# Diaglock

Diaglock gives you a one-screen reading of the TD-H9 stock keypad lock. The App Manager catalog calls it **Diaglock**. Older bundles may show **Lock Status**. [App catalog](../../firmware-research/module-loader/modules/catalog.json)

## Check the keypad status

1. Add **Diaglock** using [App Manager](../guide/App-Manager.md).
2. Open **Menu → Diagnostics → Diaglock** on the radio.
3. Read the value under **STOCK KEYPAD**. **LOCKED** represents flag `01`, **UNLOCKED** represents `00`, and **UNKNOWN** means the diagnostic read some other value.
4. Press **Back** to leave the app.

The displayed value is sampled when the app opens. To toggle the stock keypad lock, return to the normal channel screen and hold the asterisk key (`*`). Reopen Diaglock to read the updated state when Toolbox is accessible. [App source](../../firmware-research/module-loader/modules/lock_status/lock_status.c)

Use [Lock Research](lock_research.md) to see the raw flag and keypad scan codes. [Passlock](passlock.md) is a separate, temporary app-session PIN.

[App library](../Apps.md) · [Upstream TDH9Apps project](https://github.com/dkxce/TDH9Apps)
