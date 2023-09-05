import "framework" for GameObject, Transform
import "math" for Vec3

class Npc is GameObject {
    construct new() { super() }

    start() {
        _trx = addComponent(Transform)
        _trx.name = "Npc"
    }

    update() {
        _trx.position = Vec3.new(10, 10, 10)
    }
}

GameObject.register(Npc)