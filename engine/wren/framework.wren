import "ecs" for Entity
import "meta" for Meta

// Game object framework

/// @internal
foreign class GameObjectData {
    construct new() {}
    foreign type
    foreign static create(type)
    foreign static load(path)
}

/// @internal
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
    //! Creating objects
    /// Your class's constructor, `construct new(data)`. Call `super(data)` first. The components the class declares with `#!components` are already there, holding the object's saved values.
    construct new(data) {
        _base = GameObjectBase.new(data, this)
    }

    /// Creates an object of class `type` with no asset behind it, and returns it.
    static create(type) {
        var data = GameObjectData.create(type)
        var gameObj = type.new(data)
        gameObj.initialize(data)
        return gameObj
    }

    /// Creates an object from a `.gameobject` asset and returns it. Its components start as copies of the asset's, and its properties stay linked to the asset.
    static load(path) {
        var data = GameObjectData.load(path)
        var gameObj = data.type.new(data)
        gameObj.initialize(data)
        return gameObj
    }

    /// Not needed: subclasses register themselves. Kept so old scripts still run.
    foreign static register(type)

    //! Lifecycle
    /// Called once, before the object's first `update()`.
    start() {}
    /// Called every frame while the game plays.
    update() {}

    //! Members
    /// Called by `create` and `load` after the constructor, to copy saved component values in. You don't call it yourself.
    initialize(data) { _base.initialize(data) }
    /// Removes the object at the end of this frame's GameObject updates.
    destroy() { _base.destroy() }

    /// The object's name.
    name { _base.name }
    /// Renames the object.
    name=(v) { _base.name = v }

    /// The value of a property declared with `#!property`: the object's own value, else its `.gameobject` asset's (and that asset's asset), else the script's default. `null` if no property has that name.
    property(name) { _base.property(name) }

    //! Networking
    /// The object's network id, the same on every machine: a scene file's objects are numbered when it loads; for one made during play the host gets one from `Network.reserveId` and tells the others. 0: not networked.
    netId { _base.netId }
    netId=(v) { _base.netId = v }
    /// The peer that owns the object (1, the host, by default). Its `#!rpc` methods in the default mode may only be called from there, and a `syncTransform` object sends its position and rotation from there to everyone else.
    authority { _base.authority }
    authority=(v) { _base.authority = v }
    /// Whether this machine is the object's authority.
    isAuthority { _base.isAuthority }
    /// Whether the authority streams the object's position and rotation to the other machines.
    syncTransform { _base.syncTransform }
    syncTransform=(v) { _base.syncTransform = v }

    /// Calls the `#!rpc` method `name` of this object on every other machine (here too with `callLocal = true`). `args` is a list of nulls, bools, numbers, strings, lists, maps, vectors, quaternions and GameObjects that have a network id. See the [network module](network.md#rpcs) for `#!rpc`'s options.
    rpc(name) { rpcId(0, name, []) }
    rpc(name, args) { rpcId(0, name, args) }
    /// Calls an `#!rpc` method on this object on one peer (0: every machine).
    rpcId(peer, name, args) {
        var here = _base.rpc_(this, peer, name, args)
        if (here != 0) Rpc.invoke_(this, name, args, here)
    }

    //! Members
    /// Whether the object's entity still exists.
    isValid { _base.entity.isValid }
    /// Whether the object has a component of that class.
    hasComponent(type) { _base.entity.hasComponent(type) }
    /// The object's component of that class, or `null`. Use it in the constructor for the components the class declares.
    component(type) { _base.entity.hasComponent(type) ? _base.entity.getComponent(type) : null }
    /// Adds a component while the game runs and returns it, or returns the one the object has.
    addComponent(type) { _base.entity.addComponent(type) }
    /// Returns the object's component of that class.
    getComponent(type) { _base.entity.getComponent(type) }
    /// Removes the component.
    removeComponent(type) { _base.entity.removeComponent(type) }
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
/// @internal
foreign class DataAssetBase {
    foreign property(name)
    foreign path
    foreign className
    foreign static load_(path)
}

class DataAsset {
    /// Loads the `.data` file at `path` and returns it as its class (a `SwordData`, say), or `null`.
    static load(path) { DataAssetBase.load_(path) }

    /// The value of a field declared with `#!property`: the asset's own value, else the declared default.
    property(name) { _base.property(name) }

    /// The asset's path.
    path { _base.path }

    toString { "%(_base.className)(%(path))" }
}

// Runs RPC methods by name.
class Rpc {
    /// The peer whose RPC is running (0 outside one).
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
    /// @internal
    construct new() {}

    /// Switches to the scene at `path`, such as `"[assets]/Scenes/crypt.scene"`, at the end of the frame. Static fields in your scripts survive the switch.
    foreign static load(path)
    /// The path of the scene that's loaded.
    foreign static path
    /// Counts scene loads: it changes with every load, even of the same scene again.
    foreign static serial
}

// Components

foreign class Animator {
    /// @internal
    construct new() {}

    /// Whether the clip has reached its end.
    foreign hasEnded
    /// The length of clip `index`, in seconds.
    foreign duration(index)

    /// The clip playing. Setting it crossfades to the new clip over `blendTime`.
    foreign current
    foreign current=(v)

    /// Playback speed, 1 is normal.
    foreign speed
    foreign speed=(v)

    /// Crossfade time in seconds.
    foreign blendTime
    foreign blendTime=(v)

    /// Whether the clip loops.
    foreign looping
    foreign looping=(v)

    /// The matrix of the bone called `name`, a `Mat4`. The identity if there's no such bone. It's relative to the object, so Gilded Sin multiplies it onto `transform.matrix` to put weapons in hands: `transform.matrix * animator.getBoneMatrix("handslot.r")`.
    foreign getBoneMatrix(name)

    /// The matrix of the socket called `name`, made in the skeleton's Asset Editor tab (a bone's name works too). Like `getBoneMatrix`, it's relative to the object: multiply it onto `transform.matrix` to attach something there.
    foreign getSocketMatrix(name)

    /// The base clip's playhead in seconds. Setting it jumps there.
    foreign time
    foreign time=(v)

    /// The names of the clip events (made in the animation's Asset Editor tab) the playheads passed this frame, in order: `if (animator.events.contains("footstep")) ...`
    events { (0...eventCount_).map {|i| event_(i) }.toList }
    /// @internal
    foreign eventCount_
    foreign event_(i)

    //! Layer
    // A layer plays a second clip on one bone and everything below it (layerMask, "spine" by
    // default: the upper body), over the base clip. layerWeight (0..1) is how much it overrides
    // the base; it eases there over blendTime, so 0 fades the layer out.
    /// The name of the bone the layer starts at.
    foreign layerMask
    foreign layerMask=(v)
    /// The layer's clip.
    foreign layerCurrent
    foreign layerCurrent=(v)
    /// Plays a clip on the layer from the start, even if it's already playing.
    foreign layerPlay(index)
    /// Whether the layer's clip has finished.
    foreign layerHasEnded
    /// The layer's playback speed.
    foreign layerSpeed
    foreign layerSpeed=(v)
    /// Whether the layer's clip loops.
    foreign layerLooping
    foreign layerLooping=(v)
    /// How much the layer overrides the base, 0 to 1. It eases there over `blendTime`, so 0 fades the layer out.
    foreign layerWeight
    foreign layerWeight=(v)

    toString {}
}

foreign class Attributes {
    /// @internal
    construct new() {}
    toString {}
}

foreign class AudioListener {
    /// @internal
    construct new() {}
    toString {}
}

foreign class AudioSource {
    /// @internal
    construct new() {}

    /// The Ogg clip, as a path such as `"[assets]/Audio/Music/dungeon_ambience.ogg"`.
    foreign clip
    foreign clip=(v)

    /// The volume, 1 by default.
    foreign volume
    foreign volume=(v)

    /// The playback speed, 1 by default; 2 is an octave higher.
    foreign pitch
    foreign pitch=(v)

    /// Plays the clip from the start (again, if it's playing) or stops it. The change is heard on the next update.
    foreign play()
    foreign stop()
    /// Whether the clip is playing, or about to start.
    foreign isPlaying

    toString { "[%(clip), %(volume)]" }
}

foreign class ParticleSystem {
    /// @internal
    construct new() {}

    /// The particle effect it plays, as a path such as `"[assets]/Effects/Embers.particles"` (empty: none). Setting it while playing starts the new one.
    foreign effect
    foreign effect=(v)

    /// Whether it starts playing as soon as the game runs (true by default).
    foreign playOnStart
    foreign playOnStart=(v)

    /// How fast it plays: 1 by default, 0.5 half speed.
    foreign speed
    foreign speed=(v)

    /// Destroys the object once the effect has finished and its last particle is gone.
    foreign destroyWhenDone
    foreign destroyWhenDone=(v)

    /// Plays the effect from the start (again, if it's playing).
    foreign play()
    /// Stops emitting; the particles already out live out their lives. `stop(true)` removes them too.
    foreign stop()
    foreign stop(clear)
    /// Freezes it, particles and all, while true.
    foreign paused
    foreign paused=(v)
    /// Removes its particles (it keeps emitting if playing).
    foreign clear()
    /// `count` particles at once from every emitter, or only emitter number `emitter` (from 0), playing or not.
    foreign emit(count)
    foreign emit(count, emitter)
    /// Whether it's emitting.
    foreign isPlaying
    /// Whether it's emitting or still has particles out.
    foreign isAlive
    /// Its particles alive now.
    foreign particleCount

    toString { "[%(effect)]" }
}

foreign class Camera {
    /// @internal
    construct new() {}

    /// Field of view. Gilded Sin's camera uses 45.
    foreign fov
    foreign fov=(v)

    /// Aspect ratio.
    foreign aspect
    foreign aspect=(v)

    /// Near clip distance.
    foreign near
    foreign near=(v)

    /// Far clip distance.
    foreign far
    foreign far=(v)

    toString { "[%(fov), %(aspect), %(near), %(far)]" }
}

foreign class CharacterController {
    /// @internal
    construct new() {}

    /// The capsule's offset from the object, a `Vec3`.
    foreign offset
    foreign offset=(v)

    /// The capsule's width.
    foreign width
    foreign width=(v)

    /// The capsule's height.
    foreign height
    foreign height=(v)

    /// Moves the character by `v` (a `Vec3`) this step. Multiply by `Time.deltaTime`.
    foreign moveVector=(v)

    /// Sets the character's velocity, a `Vec3`.
    foreign linearVelocity=(v)
    //foreign setAngularVelocity(v)

    /// Sets the character's rotation, a `Quat`.
    foreign rotation=(v)
    /// Pushes the character, a `Vec3`. Gilded Sin uses it for knockback.
    foreign applyImpulse (v)

    /// Whether other characters bump into it, true by default. A fallen enemy sets it to false, so others walk through the body; it still stands on the level.
    foreign solid
    foreign solid=(v)

    toString {}
}

foreign class Collider {
    /// @internal
    construct new() {}

    // Size the collider from the object's meshes (box: their bounds, mesh: their triangles).
    /// Whether the collider sizes itself from the object's meshes: a box takes their bounds, a mesh collider their triangles.
    foreign fitToMesh
    foreign fitToMesh=(v)

    toString {}
}

foreign class Light {
    /// @internal
    construct new() {}

    /// Brightness.
    foreign intensity
    foreign intensity=(v)
    
    /// The constant term of the falloff.
    foreign constant
    foreign constant=(v)

    /// The linear term of the falloff.
    foreign linear
    foreign linear=(v)

    /// The quadratic term of the falloff.
    foreign quadratic
    foreign quadratic=(v)

    /// The colour, a `Vec3` (r, g, b).
    foreign color
    foreign color=(v)

    /// A bit mask of `MeshRenderer` layers whose renderers cast no shadow from this light, 0 by default. Gilded Sin uses it so the hero casts no shadow from the lantern they carry.
    foreign shadowIgnoreLayers
    foreign shadowIgnoreLayers=(v)

    toString {}
}

foreign class MeshFilter {
    /// @internal
    construct new() {}

    //foreign mesh
    //foreign mesh=(v)

    toString {}//{ "%(name)" }
}

foreign class MeshRenderer {
    /// @internal
    construct new() {}
    
    //foreign material
    //foreign material=(v)

    /// A colour mixed over the object, a `Vec4`: rgb is the colour and a is how much (0 for none). Gilded Sin uses it for hit flashes and the glow on things you can use.
    foreign highlight
    foreign highlight=(v)

    /// A bit mask a render pipeline can filter on. 1 by default.
    foreign layers
    foreign layers=(v)

    // Material property values for this renderer only, by the shader's "#pragma property" name.
    /// Sets a float material property, by the shader's `#pragma property` name, for this renderer only.
    foreign setFloat(name, value)
    /// Sets a colour property, a `Vec4` (r, g, b, a), for this renderer only.
    foreign setColor(name, value)                       // Vec4 rgba
    /// Sets a vector property, a `Vec4`, for this renderer only.
    foreign setVector(name, value)                      // Vec4
    /// Goes back to the material's value for one property.
    foreign clearProperty(name)
    /// Goes back to the material's values for every property.
    foreign clearProperties()

    toString {}
}

foreign class RigidBody {
    /// @internal
    construct new() {}
    toString {}
}

foreign class Spline {
    /// @internal
    construct new() {}
    toString {}
}

foreign class Transform {
    /// @internal
    construct new() {}

    /// The position, a `Vec3`.
    foreign position
    foreign position=(v)

    /// The rotation, a `Quat`.
    foreign rotation
    foreign rotation=(v)

    /// The scale, a `Vec3`.
    foreign scale
    foreign scale=(v)

    /// The whole transform as a `Mat4`.
    foreign matrix
    foreign matrix=(v)

    toString {}
}