foreign class Entity {
    /// An `Entity` value for an existing entity ID.
    construct new(id) { }

    /// Creates a new, empty entity and returns it. It isn't a GameObject and isn't saved with the scene.
    foreign static create()

    /// An entity that refers to nothing.
    foreign static invalid
    
    /// Whether the entity exists.
    foreign isValid
    //foreign getComponentMask()
    //foreign hasComponents()
    /// Whether the entity has one.
    foreign hasComponent(type)
    /// Adds a component of a `framework` component class and returns it. Add each component once.
    foreign addComponent(type)
    /// Returns the entity's component of that class.
    foreign getComponent(type)
    /// Removes it.
    foreign removeComponent(type)
    /// Destroys the entity and its components.
    foreign destroy()
}