import "core" for Time
import "device" for Input, Screen
import "math" for Math, Vec3, Quat
import "framework" for GameObject, Transform, Camera, AudioListener
import "fx" for Fx
import "gamestate" for GameState

// Fixed-angle top-down camera in the style of the Gauntlet remakes: high above the player,
// always facing the same way, easing after the target.
#!components(Transform, Camera)
class ThirdPersonCamera is GameObject {
    construct new(data) {
        super(data)

        _trx = component(Transform)
        _cam = component(Camera)
    }

    // Components
    transform { _trx }
    camera { _cam }
    audioListener { _ears != null ? _ears.audioListener : null }

    // Variables
    target { _target }
    target=(x) { _target = x }
    angles { _angles }

    // Pitch down and yaw of the view, in degrees.
    static pitch { 58 }
    static yaw { 0 }
    static distance { 17 }
    // Co-op: how much further out it may pull to keep every hero in view, and how far (in metres,
    // across and along the view) a hero may get from the others before the leash holds them:
    // an ellipse around the others' middle. From leashSoft of the way out it starts to pull
    // (Player.leash), harder towards the edge, and its edge shows on the floor (Director).
    static maxZoom { 1.45 }
    static leashX { 13.5 }
    static leashZ { 8.5 }
    static leashSoft { 0.7 }

    // Where hero stands against the leash: [r, centre], r its distance from the middle of the
    // other heroes standing as a share of the way to the edge (1 on it), or null with nobody else.
    static leashOf(hero) {
        var c = Vec3.new(0, 0, 0)
        var n = 0
        for (h in GameState.heroObjects) {
            if (h != hero && h.health > 0 && !h.isDown) {
                c = c + h.transform.position
                n = n + 1
            }
        }
        if (n == 0) return null
        c = c / n
        var d = hero.transform.position - c
        var r = ((d.x / leashX) * (d.x / leashX) + (d.z / leashZ) * (d.z / leashZ)).sqrt
        return [r, c]
    }

    // How hard the leash pulls at r: 0 inside leashSoft, rising to 1 at the edge and beyond.
    static leashPull(r) {
        var t = Math.clamp((r - leashSoft) / (1 - leashSoft), 0, 1)
        return t * t
    }

    start() {
        _angles = Vec3.new(ThirdPersonCamera.pitch, ThirdPersonCamera.yaw, 0)
        transform.rotation = Quat.euler(_angles.x, _angles.y, 0)
        camera.fov = 45
        _zoom = 1
        var c = partyCentre
        if (c != null) _focus = c
        if (_focus == null && target) _focus = target.transform.position.copy
        // The ears follow the player rather than sitting on the camera 17 m up, so combat
        // and footsteps are heard at full strength while panning still follows the view.
        _ears = GameObject.create(Ears)
        place()
    }

    place() {
        if (_focus == null) return
        var dir = -(transform.rotation * Vec3.new(0, 0, 1))
        transform.position = _focus + Vec3.new(0, 1, 0) + dir * ThirdPersonCamera.distance * _zoom + Fx.shakeOffset
        if (_ears != null) {
            _ears.transform.position = _focus + Vec3.new(0, 1.6, 0)
            _ears.transform.rotation = transform.rotation
        }
    }

    // The point on the ground plane at the target's height under a screen position (canvas pixels).
    // Used to aim at the mouse cursor.
    groundPoint(sx, sy, sw, sh, height) {
        var tanY = (camera.fov * 0.5 * Num.pi / 180).tan
        var aspect = sw / sh
        var nx = (sx / sw) * 2 - 1
        var ny = 1 - (sy / sh) * 2
        var rot = transform.rotation
        var ray = rot * Vec3.new(-nx * tanY * aspect, ny * tanY, 1)
        var origin = transform.position
        if (ray.y > -0.001) return null
        var t = (height - origin.y) / ray.y
        return origin + ray * t
    }

    // The middle of the heroes standing (all of them when everyone is down), or null if none.
    partyCentre {
        var heroes = GameState.heroObjects
        if (heroes.count == 0) return null
        var up = heroes.where {|h| h.health > 0 && !h.isDown }.toList
        if (up.count == 0) up = heroes
        var lo = up[0].transform.position.copy
        var hi = lo.copy
        for (h in up) {
            var p = h.transform.position
            lo = Vec3.new(Math.min(lo.x, p.x), Math.min(lo.y, p.y), Math.min(lo.z, p.z))
            hi = Vec3.new(Math.max(hi.x, p.x), Math.max(hi.y, p.y), Math.max(hi.z, p.z))
        }
        _spread = Math.max((hi.x - lo.x) / 16, (hi.z - lo.z) / 10)
        return (lo + hi) * 0.5
    }

    update() {
        var c = partyCentre
        if (c != null) {
            // Pull out as the heroes spread (from about a screen's worth apart), up to maxZoom.
            var want = Math.clamp(1 + (_spread - 0.6) * 0.8, 1, ThirdPersonCamera.maxZoom)
            _zoom = Math.damp(_zoom, want, 3, Time.deltaTime)
        }
        if (c == null && target && target.isValid) c = target.transform.position
        if (c != null) {
            if (_focus == null) _focus = c.copy
            var p = c
            _focus.x = Math.damp(_focus.x, p.x, 6, Time.deltaTime)
            _focus.y = Math.damp(_focus.y, p.y, 3, Time.deltaTime)
            _focus.z = Math.damp(_focus.z, p.z, 6, Time.deltaTime)
            place()
        }
    }
}

// Where the game hears from: the player's head, facing the way the camera does.
#!components(Transform, AudioListener)
class Ears is GameObject {
    construct new(data) {
        super(data)
        _trx = component(Transform)
        _al = component(AudioListener)
    }

    transform { _trx }
    audioListener { _al }
}
