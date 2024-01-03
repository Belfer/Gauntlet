import "ecs" for Entity

class GameObject {
    construct new() {
        _entity = Entity.create()

        //_initialized = false
        //__addQueue.add(this)
        
        GameObject.add(this, _entity)
    }

    isValid { _entity.isValid }
    // getComponentMask()
    // hasComponents()
    hasComponent(cmp) { _entity.hasComponent(cmp) }
    addComponent(cmp) { _entity.addComponent(cmp) }
    getComponent(cmp) { _entity.getComponent(cmp) }
    removeComponent(cmp) { _entity.removeComponent(cmp) }
    destroy() {
        GameObject.remove(this, _entity)
    }

    start() {}
    update() {}

    //initialized_ { _initialized }
    //initialized_=(i) { _initialized = i }

    foreign static register(type)
    foreign static add(obj, entity)
    foreign static remove(obj, entity)

    /*static init() {
        __gameObjs = []
        __addQueue = []
    }

    static update() {
        for(a in __addQueue) {
            __gameObjs.add(a)
        }
        __addQueue.clear()

        for (o in __gameObjs) {
            if(!o.initialized_) {
                o.start()
                o.initialized_ = true
            }
            o.update()
        }
        
        //var i = 0
        //while(i < __gameObjs.count) {
        //    var o = __gameObjs[i]
        //    if(o.deleted) {
        //        for(c in e.components) {
        //            c.finalize()
        //        }
        //        __gameObjs.removeAt(i)
        //    } else {
        //        i = i + 1
        //    }
        //}

        //for (o in __gameObjs) {
        //    o.removeDeletedComponents_()
        //}
    }*/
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