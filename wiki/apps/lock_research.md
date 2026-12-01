# Lock Research

Lock Research is a read-only diagnostic for the TD-H9 keypad. It shows the stock lock flag and the latest decoded keypad value as two-digit hexadecimal numbers. It is useful for comparing the keypad's behavior with the lock state when reporting an input problem. [App source](../../firmware-research/module-loader/modules/lock_research/lock_research.c)

## Inspect a key

1. Install **Lock Research** from the matching [App Manager](../guide/App-Manager.md) catalog.
2. Open **Menu → Diagnostics → Lock Research**.
3. Press one key at a time. Hold a key long enough to read **KEY SCAN CODE**, then release it.
4. Press **Back** to return to Toolbox. Back exits before its code is drawn.

**STOCK LOCK FLAG** reads `00` for unlocked and `01` for locked, as interpreted by [Diaglock](lock_status.md). The screen polls about every 25 ms and redraws when a value changes. [App source](../../firmware-research/module-loader/modules/lock_research/lock_research.c)

| Key | Expected scan code |
| --- | --- |
| None | `00` |
| Digit **0** through **9** | `02` through `0B` in order |
| **Menu** | `0C` |
| **Up** | `0D` |
| **Down** | `0E` |

When reporting a key problem, record the firmware version from [About](about.md), the displayed stock lock flag, the physical key pressed, and the scan value you saw. A very short tap can be harder to observe while the screen continuously tracks key releases. [Key scanner](../../firmware-research/module-loader/modules/common/h9lib.s)

[App library](../Apps.md) · [Upstream TDH9Apps project](https://github.com/dkxce/TDH9Apps)
