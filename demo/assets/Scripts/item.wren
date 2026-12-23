import "framework" for GameObject, Transform, MeshFilter, MeshRenderer, Collider, RigidBody

#!components(Transform, MeshFilter, MeshRenderer)
class Item is GameObject {
    construct new(init) {
        super(init)

        _trx = component(Transform)
        _mf = component(MeshFilter)
        _mr = component(MeshRenderer)
        //_coll = addComponent(Collider)
        //_rb = addComponent(RigidBody)
    }

    // Components
    transform { _trx }
    meshFilter { _mf }
    meshRenderer { _mr }
    //collider { _coll }
    //rigidBody { _rb }

    start() {}
    update() {}
}
