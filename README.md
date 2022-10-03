# Gauntlet
A remake of the arcade game Gauntlet with 3D graphics and support for the Raspberry Pi 4.



## How to build

This project supports building and cross-compiling with the latest Visual Studio versions (2019+) with [CMake installed](https://learn.microsoft.com/en-us/cpp/build/cmake-projects-in-visual-studio?view=msvc-170). Launch Visual Studio and open a new CMake project by navigating to *"File->Open->CMake"* and opening the main CMakeLists.txt

After opening Visual Studio will start generating the cache, once it completes without errors there should be a target called *"Gauntlet (Project\Gauntlet)"* which is the game runtime.

When switching to the ARM based platform rsync will need to copy all the assets and source files over, this might take a while so if the connection times out try generating the cache again by saving the CMakeLists.txt file (no changes required).

If you want audio you will need to [get the ALSA dev packages](http://www.portaudio.com/docs/v19-doxydocs/compile_linux.html) on the pi with:

`sudo apt-get install libasound-dev`
