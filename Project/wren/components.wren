foreign class Transform {
    construct new() { }

    foreign name
    foreign name=(v)

    foreign position
    foreign position=(v)

    foreign rotation
    foreign rotation=(v)

    foreign scale
    foreign scale=(v)

    toString { "%(name) [%(position), %(rotation), %(scale)]" }
}

foreign class MeshFilter {
    construct new() { }

    foreign mesh
    foreign mesh=(v)

    toString { "%(name)" }
}

foreign class MeshRenderer {
    construct new() { }
    
    //foreign getMaterials()
    foreign addMaterial(material)
    foreign removeMaterial(idx)
    foreign setMaterial(idx, material)

    toString {}// "%(name) [%(position), %(rotation), %(scale)]" }
}