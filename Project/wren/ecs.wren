foreign class Entity {
    construct new() { }

    // This is commented as it should never be allowed to be called
    // from wren, this functionality is wrapped around GameObjectBase.
    //foreign static create()

    foreign static invalid

    //foreign id
    foreign isValid
    //foreign getComponentMask()
    //foreign hasComponents()
    foreign hasComponent(cmp)
    foreign addComponent(cmp)
    foreign getComponent(cmp)
    foreign removeComponent(cmp)
    foreign destroy()
}