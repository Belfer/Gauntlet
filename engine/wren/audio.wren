class Audio {
    // Clips are Ogg Vorbis (.ogg) paths such as "[assets]/Audio/Combat/hit_0.ogg"; they are decoded once and cached.
    /// Decodes and caches a clip now, so its first play doesn't stall. Returns `false` if the file can't be read.
    foreign static preload(path)
    /// Plays a clip once, not positioned. `pitch` 1 is normal speed.
    foreign static play(path, volume, pitch)
    /// Plays a clip once at a world position (`Vec3`). It fades with distance from the listener and is panned left and right.
    foreign static playAt(path, position, volume, pitch)
    /// Plays a looping music track. Starting a new track crossfades from the old one over `fadeSeconds`.
    foreign static playMusic(path, volume, fadeSeconds)
    /// Fades the music out.
    foreign static stopMusic(fadeSeconds)
    /// Stops every sound. The editor does this when you stop playing.
    foreign static stopAll()
    /// Sets the overall volume.
    foreign static masterVolume=(v)
}
