import "ecs" for Entity

// Game object framework

foreign class GameObjectData {
    construct new() {}
    foreign type
    foreign static create(type)
    foreign static load(filepath)
}

foreign class GameObjectBase {
    construct new(data, obj) {}
    foreign initialize(data)
    foreign destroy()
    foreign entity
    foreign name
    foreign name=(v)
    foreign property(name)
}

// A game object class says which components it has before the class, so the engine and the
// editor know them without making one; they are there, holding the object's saved values, when
// the constructor runs:
//
//   #!components(Transform, MeshFilter, MeshRenderer, Collider)
//   #!optional(Light)          // not required: used if the object's asset adds one
//   class Barrel is GameObject {
//       construct new(data) {
//           super(data)
//           _trx = component(Transform)
//           _light = component(Light)   // null when the asset has none
//       }
//   }
//
// Subclasses get their base classes' components. An asset can add components the engine runs by
// itself (a light, a sound, a collider); objects placed in a scene keep their asset's components.
class GameObject {
    construct new(data) {
        _base = GameObjectBase.new(data, this)
    }
    initialize(data) { _base.initialize(data) }
    destroy() { _base.destroy() }

    // Bindings
    name { _base.name }
    name=(v) { _base.name = v }

    // The value of a property declared with #!property(...) on a getter: set on this
    // object, else on the .gameobject asset it came from, else the declared default.
    property(name) { _base.property(name) }

    isValid { _base.entity.isValid }
    hasComponent(cmp) { _base.entity.hasComponent(cmp) }
    // The object's component of that type, or null.
    component(cmp) { _base.entity.hasComponent(cmp) ? _base.entity.getComponent(cmp) : null }
    // Adds one at run time (or gives back the one it has).
    addComponent(cmp) { _base.entity.addComponent(cmp) }
    getComponent(cmp) { _base.entity.getComponent(cmp) }
    removeComponent(cmp) { _base.entity.removeComponent(cmp) }

    // Entry points for game logic
    start() {}
    update() {}

    // Public static functions
    foreign static register(type)

    static create(type) {
        var data = GameObjectData.create(type)
        var gameObj = type.new(data)
        gameObj.initialize(data)
        return gameObj
    }

    static load(filepath) {
        var data = GameObjectData.load(filepath)
        var gameObj = data.type.new(data)
        gameObj.initialize(data)
        return gameObj
    }
}

// Data-only assets (.data): a class declares its fields with #!property, as a GameObject does,
// and each .data file holds values for them; the rest are the declared defaults. No entity, no
// components, no update, no constructor to write.
//
//   class SwordData is DataAsset {
//       #!property(type = "float", default = 10)
//       damage { property("damage") }
//   }
//   var sword = DataAsset.load("[assets]/Data/sword.data")   // a SwordData, or null
foreign class DataAssetBase {
    foreign property(name)
    foreign path
    foreign className
    foreign static load_(path)
}

class DataAsset {
    // The value of a field declared with #!property(...): set in the asset, else the default.
    property(name) { _base.property(name) }
    path { _base.path }

    static load(path) { DataAssetBase.load_(path) }

    toString { "%(_base.className)(%(path))" }
}

foreign class Scene {
    construct new() {}

    foreign static load(path) // swaps scenes at the end of the frame
    foreign static path
}

// Components

foreign class Animator {
    construct new() {}

    foreign hasEnded
    foreign duration(v)

    foreign current
    foreign current=(v)

    foreign speed
    foreign speed=(v)

    foreign blendTime
    foreign blendTime=(v)

    foreign looping
    foreign looping=(v)

    foreign getBoneMatrix(v)
    // A socket's matrix in the model's space (made in the skeleton's Asset Editor tab); times
    // the object's Transform matrix it's where to attach things. A bone's name works too.
    foreign getSocketMatrix(v)

    // The base clip's playhead in seconds; setting it jumps there.
    foreign time
    foreign time=(v)

    // The names of the clip events (made in the animation's Asset Editor tab) that the
    // playheads passed this frame, in order: e.g. if (animator.events.contains("footstep")) ...
    events { (0...eventCount_).map {|i| event_(i) }.toList }
    foreign eventCount_
    foreign event_(i)

    // A layer plays a second clip on one bone and everything below it (layerMask, "spine" by
    // default: the upper body), over the base clip. layerWeight (0..1) is how much it overrides
    // the base; it eases there over blendTime, so 0 fades the layer out.
    foreign layerMask
    foreign layerMask=(v)
    foreign layerCurrent
    foreign layerCurrent=(v)
    foreign layerPlay(v)                                // restarts the clip even if already playing
    foreign layerHasEnded
    foreign layerSpeed
    foreign layerSpeed=(v)
    foreign layerLooping
    foreign layerLooping=(v)
    foreign layerWeight
    foreign layerWeight=(v)

    toString {}
}

foreign class Attributes {
    construct new() {}
    toString {}
}

foreign class AudioListener {
    construct new() {}
    toString {}
}

foreign class AudioSource {
    construct new() {}

    // The Ogg clip, as an [assets] path
    foreign clip
    foreign clip=(v)

    foreign volume
    foreign volume=(v)

    foreign pitch
    foreign pitch=(v)

    // From the start (again, if it's playing)
    foreign play()
    foreign stop()
    foreign isPlaying

    toString { "[%(clip), %(volume)]" }
}

foreign class Camera {
    construct new() {}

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

foreign class CharacterController {
    construct new() {}

    foreign offset
    foreign offset=(v)

    foreign width
    foreign width=(v)

    foreign height
    foreign height=(v)

    foreign moveVector=(v)

    foreign linearVelocity=(v)
    //foreign setAngularVelocity(v)

    foreign rotation=(v)
    foreign applyImpulse (v)

    // False: other characters walk through it (a body on the floor); it still stands on the level.
    foreign solid
    foreign solid=(v)

    toString {}
}

foreign class Collider {
    construct new() {}

    // Size the collider from the object's meshes (box: their bounds, mesh: their triangles).
    foreign fitToMesh
    foreign fitToMesh=(v)

    toString {}
}

foreign class Light {
    construct new() {}

    foreign intensity
    foreign intensity=(v)
    
    foreign constant
    foreign constant=(v)

    foreign linear
    foreign linear=(v)

    foreign quadratic
    foreign quadratic=(v)

    foreign color
    foreign color=(v)

    // MeshRenderer layers whose renderers cast no shadow from this light.
    foreign shadowIgnoreLayers
    foreign shadowIgnoreLayers=(v)

    toString {}
}

foreign class MeshFilter {
    construct new() {}

    //foreign mesh
    //foreign mesh=(v)

    toString {}//{ "%(name)" }
}

foreign class MeshRenderer {
    construct new() {}
    
    //foreign material
    //foreign material=(v)

    foreign highlight
    foreign highlight=(v)

    foreign layers                                      // bit mask a render pipeline can filter on (default 1)
    foreign layers=(v)

    // Material property values for this renderer only, by the shader's "#pragma property" name.
    foreign setFloat(name, value)
    foreign setColor(name, value)                       // Vec4 rgba
    foreign setVector(name, value)                      // Vec4
    foreign clearProperty(name)
    foreign clearProperties()

    toString {}
}

foreign class RigidBody {
    construct new() {}
    toString {}
}

foreign class Spline {
    construct new() {}
    toString {}
}

foreign class Transform {
    construct new() {}

    foreign position
    foreign position=(v)

    foreign rotation
    foreign rotation=(v)

    foreign scale
    foreign scale=(v)

    foreign matrix
    foreign matrix=(v)

    toString {}
}