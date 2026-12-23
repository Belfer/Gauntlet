import "core" for Time
import "device" for Input, Screen
import "math" for Math, Vec3, Quat
import "framework" for GameObject, Transform, Camera, AudioListener
import "fx" for Fx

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

    start() {
        _angles = Vec3.new(ThirdPersonCamera.pitch, ThirdPersonCamera.yaw, 0)
        transform.rotation = Quat.euler(_angles.x, _angles.y, 0)
        camera.fov = 45
        if (target) _focus = target.transform.position.copy
        // The ears follow the player rather than sitting on the camera 17 m up, so combat
        // and footsteps are heard at full strength while panning still follows the view.
        _ears = GameObject.create(Ears)
        place()
    }

    place() {
        if (_focus == null) return
        var dir = -(transform.rotation * Vec3.new(0, 0, 1))
        transform.position = _focus + Vec3.new(0, 1, 0) + dir * ThirdPersonCamera.distance + Fx.shakeOffset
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

    update() {
        if (target) {
            var p = target.transform.position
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
