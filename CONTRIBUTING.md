# Contributing

Build on Windows x64 using Visual Studio 2022 and CMake. Run build.cmd before opening a pull request. Keep gameplay calls on script ticks and draw calls on the HUD callback. Keep all version-sensitive native signatures explicit.

Add regression coverage for input transitions, cleanup and changes to the spawn queue. Record which game build and controller path you tested. Distinguish simulated results from gameplay. Do not commit binaries, game assets, logs, player data or absolute local paths.
