import "core" for Time
import "math" for Vec3
import "physics" for Physics, CollisionFlags
import "graphics" for Graphics
import "character" for Character
import "gamestate" for GameState
import "fx" for Fx, Sfx
import "bounty" for Bounty
import "online" for Online

class EnemyState {
    static idle { 0 }
    static roaming { 1 }
    static seeking { 2 }
    static fleeing { 3 }
    static attack { 4 }
    static hit { 5 }
    static dead { 6 }
    static cheer { 7 }
}

class Enemy is Character {
    // A base for other game objects: not listed in the editor's Add menu.
    static isAbstract { true }

    construct new(data) {
        super(data)
    }

    target { _target }
    target=(v) { _target = v }

    targetDistance { _targetDistance }

    seekDistance { _seekDistance }
    seekDistance=(v) { _seekDistance = v }

    attackDistance { _attackDistance }
    attackDistance=(v) { _attackDistance = v }

    onStateChange(oldState, newState) {
        super.onStateChange(oldState, newState)
        // A body on the floor doesn't block the hero (the boss can rise again: solid once more).
        if (newState == EnemyState.dead) {
            controller.solid = false
        } else if (oldState == EnemyState.dead) {
            controller.solid = true
        }
    }

    netStateChanged(oldState, newState) {
        if (newState == EnemyState.dead) {
            controller.solid = false
        } else if (oldState == EnemyState.dead) {
            controller.solid = true
        }
    }

    // Health bar placement and style, read by the HUD.
    barHeight { 2.4 }
    isBoss { false }
    // Treasure to chase rather than a foe (the gilded skeleton): not counted as one left to kill.
    isTreasure { false }

    // Where it went over the edge of an open grate, while it dies there: what it carried
    // spills at the rim instead of down the shaft (Grate in deep.wren).
    fellAt { _fellAt }
    fellAt=(v) { _fellAt = v }

    getHit(dir, dmg) {
        if (puppet) return false
        // Hits still land while staggered, so player combos can chain.
        if (state != EnemyState.dead) {
            // Whetstones from the merchant sharpen every hit the hero lands.
            super.getHit(dir, (dmg * GameState.might).round)
            flash()
            // Every hit cracks bone, whatever dealt it (blade, arrow or spell).
            Sfx.at("bones", transform.position + Vec3.new(0, 1, 0), 0.55, 1.35)
            // Getting hit from afar still makes them notice you.
            if (target == null) target = GameState.player
            if (health <= 0) onKilled()
            return true
        }
        return false
    }

    onKilled() {
        GameState.kills = GameState.kills + 1
        if (type.name == "SkeletonMage") Bounty.bump("mage")
        Sfx.at("bones", transform.position)
        Fx.death(transform.position)
        Fx.shake(0.1)
    }

    // Called by subclasses right before the object is destroyed.
    onRemoved() {
        Online.despawned(this)
        GameState.removeEnemy(this)
    }

    start() {
        super.start()

        GameState.addEnemy(this)
        // Online, the host moves the level's own monsters too (spawned ones are set already).
        if (Online.active && netId != 0) syncTransform = true
        state = EnemyState.idle
        health = maxHealth
        seekDistance = 10
        attackDistance = 2

        _targetDistance = 0

        move = Vec3.new(0, 0, 0)
        moveSpeed = 1
    }

    update_idle() {}

    // Blinded by a smoke bomb: forgets the hero and can't find them again for a while. A hit
    // still gives the hero away.
    blinded { _blind != null && _blind > 0 }
    blind(seconds) {
        _blind = seconds
        target = null
        if (state == EnemyState.seeking || state == EnemyState.attack || state == EnemyState.fleeing) state = EnemyState.roaming
    }

    update_roaming() {
        if (blinded) return
        var origin = transform.position
        // The cast below only reaches seekDistance (plus its radius): skip it, and the garbage it
        // makes, while the hero is farther away than that.
        var hero = GameState.nearestHero(origin)
        if (hero == null || (hero.transform.position - origin).magnitude > seekDistance + 3) return
        var hits = Physics.sphereCastAll(origin, Vec3.new(0, 1, 0), 1, seekDistance, CollisionFlags.default, CollisionFlags.character)
        for (hit in hits) {
            if (hit.gameObject is Player && !hit.gameObject.isDown) {
                target = hit.gameObject
                state = EnemyState.seeking
            }
        }
    }

    update_seeking() {
        if (targetDistance > seekDistance) {
            target = null
            state = EnemyState.roaming

        } else if (targetDistance > attackDistance - 0.5 && targetDistance < attackDistance + 0.5) {
            state = EnemyState.attack

        } else if (targetDistance < attackDistance - 0.5) {
            state = EnemyState.fleeing
        }

        if (target != null && target.state == PlayerState.dead) {
            state = EnemyState.cheer
        }
    }

    update_fleeing() {
        if (targetDistance > attackDistance + 0.5) {
            state = EnemyState.seeking
        }
    }

    update_attack() {}

    update_hit() {}

    update_dead() {}

    update_cheer() {}

    update() {
        super.update()
        if (puppet) return
        // The death plane: one that falls off the world (a stair with no rail) dies at once
        // rather than tumbling forever where no blade can reach it.
        if (health > 0 && transform.position.y < Character.deathPlane) {
            getHit(Vec3.new(0, 0, 0), 99999)
            return
        }

        if (_blind != null && _blind > 0) _blind = _blind - Time.deltaTime
        // The hero can be swapped on the start screen: drop a target that is gone.
        if (target != null && !target.isValid) target = null
        // A downed hero is left for one still standing (with everyone down, they gloat).
        if (target != null && target is Player && target.isDown) {
            var next = GameState.nearestHero(transform.position)
            if (next != null) target = next
        }

        if (target != null) {
            _targetDistance = (transform.position - target.transform.position).magnitude
        }

        if (state == EnemyState.idle) {
            update_idle()

        } else if (state == EnemyState.roaming) {
            update_roaming()

        } else if (state == EnemyState.seeking) {
            update_seeking()

        } else if (state == EnemyState.fleeing) {
            update_fleeing()

        } else if (state == EnemyState.attack) {
            update_attack()

        } else if (state == EnemyState.hit) {
            update_hit()

        } else if (state == EnemyState.dead) {
            update_dead()

        } else if (state == EnemyState.cheer) {
            update_cheer()
        }
    }
}

import "player" for Player, PlayerState