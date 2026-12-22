class Audio {
    // Clips are Ogg Vorbis (.ogg) paths such as "[assets]/Audio/Combat/hit_0.ogg"; they are decoded once and cached.
    foreign static preload(path)
    foreign static play(path, volume, pitch)
    foreign static playAt(path, position, volume, pitch)
    foreign static playMusic(path, volume, fadeSeconds)
    foreign static stopMusic(fadeSeconds)
    foreign static stopAll()
    foreign static masterVolume=(v)
}
