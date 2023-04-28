static const char* audioSrc = R"=====(
class Audio {
    
    static groupSFX    { 1 }
    static groupMusic  { 2 }

    //foreign static load(name, groupId)
    //foreign static play(soundId)
    //foreign static getGroupVolume(groupId)
    //foreign static setGroupVolume(groupId, volume)
    //foreign static getChannelVolume(channelId)
    //foreign static setChannelVolume(channelId, volume)
}
)=====";