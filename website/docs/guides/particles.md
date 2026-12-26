---
title: Particles
sidebar_label: Particles
---

Fire, smoke, sparks, dust and bursts of coins are particle effects. An effect is a `.particles` asset made in the editor. A **ParticleSystem** component plays one on an object, and scripts fire one-off effects anywhere in the world. Particles are simulated on the CPU, so effects run on every platform the engine does.

## Making an effect

In the asset browser, choose **New Asset > Particle Effect**. The new effect starts with one emitter, a shower of sparks. Double-click it to open it in the [Asset Editor](scenes-and-gameobjects.md#the-asset-editor): the tab plays it on a loop, and the Inspector edits it. Save with Ctrl + S.

The tab's toolbar:

| Control | What it does |
|---|---|
| **Shapes** | Draws each emitter's shape: the sphere, cone or box its particles start from |
| Restart, Pause | Plays the effect again from the start, or freezes it |
| Speed | Plays it slower or faster, to watch a quick burst |
| **Move** | Carries the effect round a circle, to see trails and world-space particles |

The tab also shows the particle count and how long the effect has played. Effects that don't loop play again once their last particle is gone.

## Emitters

An effect is a list of emitters that play together, such as a flame, its embers and its smoke. In the Inspector, each emitter is a section with a checkbox that turns it off. Right-click its header to duplicate it, move it up or remove it. **Add Emitter** adds another.

Each emitter has these groups of settings.

**Timing**

- **Duration**: how long one cycle lasts. A looping emitter starts the next cycle straight away; one that doesn't loop stops emitting after one cycle.
- **Start delay**: seconds before it starts.
- **Prewarm** starts a looping emitter as if it had already run a whole cycle, so a torch is lit when the level appears and doesn't need a moment to catch.
- **Max particles**: how many can be alive at once. New ones aren't made while it's full.
- **Space**: *World* particles stay where they were born when the object moves, for trails and smoke. *Local* particles move with the object, for a flame or an aura.
- **Seed**: 0 makes the effect different every time it plays. Any other number makes it the same every time.

**Emission**

- **Rate**: particles per second.
- **Rate per metre**: particles per metre the object moves, for trails.
- **Bursts**: a number of particles at once, at a time in the cycle, repeated a number of times at an interval.

**Shape** is where particles start and which way they head. *Point*, *Sphere*, *Hemisphere*, *Cone*, *Box* and *Circle* are the shapes. Particles head away from the shape's centre; a cone sends them along its object's up axis, spread by its angle. **From the surface** starts them on the shape's surface instead of inside it. **Random direction** mixes in a random direction (0 to 1). The shape can be moved and turned from the object with **Offset** and **Rotation**.

**Start** is what each particle starts with: its lifetime, speed, size, rotation and spin. Each value is a single number, or a random one between a minimum and a maximum: click the button at the end of the row to switch. **Colour** picks a random mix of two colours. **Inherit velocity** gives particles some of their object's own velocity.

**Over its life** changes particles as they age:

- The **Colour** gradient multiplies the start colour. Fade the alpha to 0 at the end so particles don't vanish suddenly.
- The **Size** and **Speed** curves multiply the start values. Drag a key to move it, double-click the curve to add a key and right-click a key to remove it.
- **Gravity** is in m/s², negative pulls down. **Force** is a push in the emitter's space; **Drag** slows particles down; **Noise** pushes them about smoothly, at **Noise frequency**.

**Rendering** says what each particle is drawn as:

| Draw as | What |
|---|---|
| Billboard | A square facing the camera |
| Stretched | A quad along its velocity, longer the faster it goes: sparks, rain |
| Horizontal | A quad lying flat: ripples, rings on the ground |
| Vertical | A quad standing up, turned to the camera about the up axis |
| Mesh | A mesh, with its material: coins, rubble, leaves |

A **Flipbook** plays the material's texture as a grid of frames, columns by rows, over each particle's life or at a number of frames per second, optionally starting from a random frame.

## Materials: lit or not

A particle effect has no lighting setting of its own. Each emitter has a **material**, as a mesh does, and its shader decides how particles look: whether the dungeon's lights reach them, how they blend, and what texture they use. A billboard reaches the shader as a quad of ordinary mesh vertices:

- its colour (the start colour times the colour over its life) is the vertex colour;
- its flipbook frame is in the UVs;
- its normal faces the camera, so a lit shader lights it as a surface turned to the viewer.

The Gilded Sin sample has three particle shaders, in `Shaders/Particles`:

| Shader | Blend | Lit | For |
|---|---|---|---|
| `ParticleAdditive.shader` | Additive | No | Fire, sparks, magic: anything that glows |
| `ParticleUnlit.shader` | Alpha | No | Dust and dark smoke |
| `ParticleLit.shader` | Alpha | Yes, with shadows | Smoke and dust that a torch catches |

They share these properties: **Albedo** (the texture, white by default), **Tint**, **Intensity** (a brightness multiplier, for glow that blooms) and **Softness**, which fades the quad to a round dot towards its edges. Set Softness to 0 for a textured particle or a flipbook, so the texture's own alpha shapes it. Copy one of these shaders into your project to start your own.

**Textures.** A particle texture works best white, with its shape in the alpha: the particle's colour then tints it, and an additive one glows by its alpha. The sample's textures, in `Textures/Particles`, are from Kenney's free [Particle Pack](https://kenney.nl/assets/particle-pack) (CC0), made white this way and scaled to 256 × 256: a flame, smoke, a spark streak, a star glint and a soft flash.

Blended particles are drawn after the scene's opaque objects, sorted back to front. Fog fades them as it fades the scene.

Without a material, particles are drawn as the built-in soft round dots, glowing if **Glow (additive)** is ticked.

## Mesh particles

With **Draw as** set to *Mesh*, each particle is the emitter's mesh drawn with its material, lit and shadowed like any other mesh. They're drawn with instancing, so a burst of many costs little. **Random 3D rotation** starts each one turned a random way and spins it about a random axis. **Cast shadows** lets them shadow the floor (with an opaque material). **Colour tint** says how strongly the particle's colour tints the material (0 leaves the material as it is).

The sample's `CoinBurst.particles` throws coins this way when gold is spent in the shop. Loot uses `GoldSparkle.particles`, glints with no coins in it, since real coins fly out of a chest beside it.

## The ParticleSystem component

Add a **ParticleSystem** to an object to play an effect there. It moves with the object.

| Field | What |
|---|---|
| Effect | The `.particles` asset it plays |
| Play on start | Plays as soon as the game runs (on by default) |
| Destroy when done | Destroys the object once the effect has finished and its last particle is gone, for one-off effects |
| Speed | How fast it plays: 1 is as made, 0.5 is half speed |

The editor doesn't run the game while you're working on a scene, but it plays the selected object's effect, and draws its shapes, so you can see it where it is. **Restart** and **Pause** in its Inspector section play it again or freeze it.

A component added to a `.gameobject` asset reaches every object made from it: the sample's torches each burn with `TorchFlame.particles` because `Torch.gameobject` has a ParticleSystem.

## From scripts

A script can fire an effect once, somewhere in the world, without an object. It goes when it's done:

```wren
import "graphics" for Particles

Particles.play("[assets]/Effects/CoinBurst.particles", chest.transform.position)
Particles.playAlong("[assets]/Effects/Sparks.particles", hitPoint, hitNormal)   // the cone points along the normal
```

A looping effect fired this way plays one cycle. To control an object's own effect, get its component:

```wren
import "framework" for ParticleSystem

_fire = component(ParticleSystem)
_fire.stop()           // stops emitting; what's out burns out
_fire.play()           // starts it again
_fire.emit(30)         // a puff, on top of what it emits anyway
```

`Particles.emit(...)` is still there for quick effects without an asset. See the [graphics API](../scripting/api/graphics.md#particles) and the [ParticleSystem API](../scripting/api/framework.md#particlesystem).

A render pipeline draws billboards with `drawParticles()`, after the scene's translucent renderers. Mesh particles are drawn with the scene's meshes and need nothing more.

## Things to know

- Gravity pulls along world down for *World* particles, and along the object's own down axis for *Local* ones.
- Billboards don't cast shadows; mesh particles can.
- Mesh particles are only for show: they can't be picked up or collide. Spawn GameObjects for things the player can take.
- **Softness** shapes the whole quad, so it doesn't suit a flipbook: leave it at 0 there.
- A mesh particle's colour only tints its material, as strongly as **Colour tint** says; its colour over life can't change the material in other ways.
