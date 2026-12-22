# SDL_GameControllerDB

`gamecontrollerdb.txt` is the community controller mapping database from
https://github.com/mdqinc/SDL_GameControllerDB (2.0.16 format, zlib licence, like SDL), the same copy
devl uses. It tells SDL how the buttons and sticks of pads it doesn't know itself are laid out.

The engine doesn't ship this file: at build time `engine/cmake/GamepadDb.cmake` keeps the mappings
for the platform being built and compiles them into the engine, and `Input` hands them to SDL
before any pad is opened. To support a pad it doesn't know, a `gamecontrollerdb.txt` next to the
game's executable, or SDL's `SDL_GAMECONTROLLERCONFIG` environment variable, adds mappings on top.

To update it, replace the file with a newer one from that repository.
