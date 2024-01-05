import "ecs" for Entity

foreign class GameObjectBase {
    construct new(go) {}
    foreign entity
}

class GameObject {
    construct new() {
        _base = GameObjectBase.new(this)
    }

    base { _base }

    isValid { _base.entity.isValid }
    //getComponentMask()
    //hasComponents()
    hasComponent(cmp) { _base.entity.hasComponent(cmp) }
    addComponent(cmp) { _base.entity.addComponent(cmp) }
    getComponent(cmp) { _base.entity.getComponent(cmp) }
    removeComponent(cmp) { _base.entity.removeComponent(cmp) }
    //destroy() { _base.entity.isValid }
    
    start() {}
    update() {}

    foreign static register(type)
}

foreign class Transform {
    construct new() { super() }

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

foreign class Camera {
    construct new() { }

    foreign fov
    foreign fov=(v)

    foreign aspect
    foreign aspect=(v)

    foreign near
    foreign near=(v)

    foreign far
    foreign far=(v)

    toString { "[%(fov), %(aspect), %(near), %(far)]" }
}

foreign class MeshFilter {
    construct new() { }

    foreign mesh
    foreign mesh=(v)

    toString {}//{ "%(name)" }
}

foreign class MeshRenderer {
    construct new() { }
    
    foreign material
    foreign material=(v)

    toString {}// "%(name) [%(position), %(rotation), %(scale)]" }
}