import "framework" for GameObject, Transform

class Enemy is GameObject {
    construct new() { super() }

    start() {
        _trx = addComponent(Transform)
        _trx.name = "Enemy"
    }
}

GameObject.register(Enemy)