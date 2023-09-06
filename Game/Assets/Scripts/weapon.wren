import "framework" for GameObject, Transform

class Weapon is GameObject {
    construct new() { super() }

    start() {
        _trx = addComponent(Transform)
        _trx.name = "Weapon"
    }
}

GameObject.register(Weapon)