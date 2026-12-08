# Build your first H9 Toolbox app with AI

Have an idea for a game, timer, or utility you want on your TD-H9? Describe how it should work. A coding tool such as ChatGPT or Claude can write the app, run tests, and build the file you load with App Manager. You decide what it does and try it on the radio.

This guide makes **Dice Roller**, a one-screen app that uses the display and keypad. Swap in your own idea once you see how the process works.

## 1. Open the project in your coding tool

Use a coding workspace that can open a project folder and run commands. Open the [H9 Toolbox repository](https://github.com/melidosian/h9toolbox) there. Use the tool's GitHub connection if offered, or download the [`dev` branch ZIP](https://github.com/melidosian/h9toolbox/archive/refs/heads/dev.zip), unzip it, and open that folder in the tool. The tool can work from the project's files and follow the patterns already used by apps.

If you have your radio handy, note the firmware version. Look under **Menu → Setup → About** if you have About installed, or use the version the installer showed when you installed it. Tell the tool the exact version, including any RC number. [About](../apps/about.md)

## 2. Describe what you want to see and do

Paste this into your coding tool:

> I’m new to coding. I want a small app that runs on the TIDRADIO TD-H9 with H9 Toolbox Firmware. My radio version is [enter version, or say unknown].
>
> Build a Dice Roller. Show “DICE ROLLER” at the top and a big result in the middle. Start on a six-sided die. Up and Down cycle through 4, 6, 8, 10, 12, and 20 sides. Menu rolls once. Back returns to the Toolbox menu. Put a short key guide at the bottom.
>
> Read the project’s instructions and app style guide. Start from the `dev` source, use an existing small app as a reference, and make this an on-radio module using the display and keypad. Before editing, tell me in a few lines what the screen will look like, how the keys work, and where I’ll find the app. Then implement it and keep the changes local.

For your own idea, change the Dice Roller paragraph. A good description says what appears first, what each key does, and how to exit. A lap timer or a simple reaction game can use the same approach. Begin with one screen and try it before adding more.

## 3. Ask for a testable file

When the first version is ready, give the coding tool this follow-up:

> Show me a preview of the 160 × 128 radio screen and check that the title, result, and key guide fit. Run the relevant tests and tell me what they checked in plain English. Use the repository’s build and packaging tools to produce a single-module `.h9mod` file for my firmware. Give me the file and tell me the exact menu path and keys to try. If the build tools, stock firmware input, or radio version are missing, tell me which one you need. Keep the files local for testing.

A screen mock-up helps you check the layout. A host test runs the app logic on a computer, and a `.h9mod` is the installable radio file. If your coding workspace needs help setting up the compiler, give it the [machine setup guide](../../firmware-research/setup/README.md) and the [build guide](Build-and-Test.md). You can review the mock-up and test results while preparing the radio build.

## 4. Try it on your H9

For a Dice Roller module that matches the Toolbox firmware already on your radio, use App Manager to add the app.

1. Download the `.h9mod` file from your coding workspace onto the computer you use to manage the radio.
2. Power on the radio normally. In desktop Chrome or Edge, open App Manager from the installer you used. Enable Bluetooth programming on the radio and choose **Connect Bluetooth**. [App Manager](https://h9toolbox.com/apps/) Wait for it to read your current apps.
3. Expand **Advanced: install list and files** and choose **Add from file…**. Select the `.h9mod`. Check that the new app appears in the install list alongside your existing apps. Choose **Write to radio** and wait for **Upload verified**.
4. Press **Menu** on the radio and open the app at the path your coding tool gave you. Check that the first roll is between 1 and 6. Change to eight sides, roll again, and press **Back** to check that you return to the menu. [Manage local app files](../guide/App-Manager.md#advanced-files)

Say what happened, what you expected, and which key you pressed. For example, “I switched to an eight-sided die, but the footer got cut off.” Include a photo if the problem is on-screen. Ask the tool to fix that behavior and build a new `.h9mod`. Adding a module with the same name stages it as an update.

## 5. Share your contribution

Once the app is ready, ask the coding tool to prepare a concise description of what it does, how to open it, and which firmware version it was tested with. Include a photo or preview and the source changes so maintainers can build it again. If you want to submit it, ask for help preparing a focused pull request against `dev`. [Build and test](Build-and-Test.md) · [App style guide](../../firmware-research/module-loader/APP-STYLE.md) · [Wiki home](../Home.md)
