import "ecs" for Entity
import "meta" for Meta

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
    foreign netId
    foreign netId=(v)
    foreign authority
    foreign authority=(v)
    foreign isAuthority
    foreign syncTransform
    foreign syncTransform=(v)
    foreign rpc_(obj, peer, name, args)
}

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

    // Networking (see the network module). netId: the same object on every machine (the scene
    // file's objects are numbered when it loads; for one made during play the host gets one from
    // Network.reserveId and tells the others). authority: the peer that owns it (1, the host, by
    // default); its #!rpc methods in the default mode may only be called from there, and a
    // syncTransform object sends its position and rotation from there to everyone else.
    netId { _base.netId }
    netId=(v) { _base.netId = v }
    authority { _base.authority }
    authority=(v) { _base.authority = v }
    isAuthority { _base.isAuthority }
    syncTransform { _base.syncTransform }
    syncTransform=(v) { _base.syncTransform = v }

    // Calls an #!rpc method on this object on every machine (here too with callLocal = true),
    // or on one peer with rpcId. args: a list of nulls, bools, numbers, strings, lists, maps,
    // vectors, quaternions and GameObjects with a netId.
    //   #!rpc(mode = "any", reliability = "unreliable", callLocal = true, channel = 1)
    //   hit(damage) { ... }
    //   ... rpc("hit", [10])
    rpc(name) { rpcId(0, name, []) }
    rpc(name, args) { rpcId(0, name, args) }
    rpcId(peer, name, args) {
        var here = _base.rpc_(this, peer, name, args)
        if (here != 0) Rpc.invoke_(this, name, args, here)
    }

    isValid { _base.entity.isValid }
    hasComponent(cmp) { _base.entity.hasComponent(cmp) }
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

// Runs RPC methods by name; Rpc.sender is the peer whose call is running (0 outside one).
class Rpc {
    static sender { __sender == null ? 0 : __sender }

    static invoke_(target, name, args, sender) {
        var previous = __sender
        __sender = sender
        caller_(name, args.count).call(target, args)
        __sender = previous
    }

    static caller_(name, count) {
        if (__callers == null) __callers = {}
        var key = "%(name)/%(count)"
        var fn = __callers[key]
        if (fn == null) {
            var list = (0...count).map {|i| "a[%(i)]" }.join(", ")
            fn = Meta.compileExpression("Fn.new {|o, a| o.%(name)(%(list)) }").call()
            __callers[key] = fn
        }
        return fn
    }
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