import "core" for Time
import "device" for Input
import "math" for Math, Vec3, Quat
import "physics" for Physics, CollisionFlags
import "framework" for GameObject, Transform, Camera, AudioListener

class ThirdPersonCamera is GameObject {
    construct new(data) {
        super(data)

        _trx = addComponent(Transform)
        _cam = addComponent(Camera)
        _al = addComponent(AudioListener)
    }

    // Components
    transform { _trx }
    camera { _cam }
    audioListener { _al }

    // Variables
    target { _target }
    target=(x) { _target = x }
    angles { _angles }

    start() {
        _angles = Vec3.new(0, 0, 0)
        _mx = Input.getMouseX()
        _my = Input.getMouseY()

        _distance = 5
        _currentDistance = _distance
        _radius = 0.35 // camera collision radius, keeps the near plane out of walls
        _offset = Vec3.new(0, 2, 0)

        if (target) {
            _targetPos = target.transform.position.copy
        }
    }

    update() {
        if (target) {
            var dx = _mx - Input.getMouseX()
            var dy = _my - Input.getMouseY()
            _angles = _angles + Vec3.new(-dy * 0.1, dx * 0.1, 0)
            _mx = Input.getMouseX()
            _my = Input.getMouseY()
            
            if (_angles.x < -89) _angles.x = -89
            if (_angles.x > 89) _angles.x = 89
            transform.rotation = Quat.euler(_angles.x, _angles.y, _angles.z)

            var ypos = _targetPos.y
            _targetPos = target.transform.position.copy
            _targetPos.y = Math.lerp(ypos, _targetPos.y, 0.1)

            var targetPos = _targetPos + _offset
            var dir = -(transform.rotation * Vec3.new(0, 0, 1))

            // Sweep a sphere from the target towards the camera so walls never block the view.
            var wanted = _distance
            var hit = Physics.sphereCast(targetPos, dir, _distance, _radius, CollisionFlags.default, CollisionFlags.all ^ CollisionFlags.character)
            if (hit.hasHit) {
                wanted = Math.max(Vec3.dot(hit.point - targetPos, dir) - _radius * 0.5, 0.5)
            }

            // Pull in instantly, ease back out: avoids popping at door frames.
            if (wanted < _currentDistance) {
                _currentDistance = wanted
            } else {
                _currentDistance = Math.damp(_currentDistance, wanted, 4, Time.deltaTime)
            }
            transform.position = targetPos + dir * _currentDistance
        }
    }
}

GameObject.register(ThirdPersonCamera)