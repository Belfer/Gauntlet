import "core" for Time
import "math" for Math, Vec3, Vec4
import "physics" for Physics, CollisionFlags
import "framework" for GameObject, Transform, MeshFilter, MeshRenderer
import "gamestate" for GameState
import "fx" for Fx, Sfx
import "interactables" for Barrel, Breakable
import "utils" for InvisibleCollider
import "bounty" for Bounty
import "online" for Online
import "network" for Network

#!components(Transform, MeshFilter, MeshRenderer)
class Projectile is GameObject {
    construct new(init) {
        super(init)

        _trx = component(Transform)
        _mf = component(MeshFilter)
        _mr = component(MeshRenderer)

        _target = null
        _owner = null
        _direction = Vec3.new(0, 0, 0)
        _speed = 0
        _lifetime = 3
        _damage = 12
        _reflected = false
        _reflectable = true
        _kind = "spell"
        _knockback = 0
        _burst = 0
        _onHit = null
    }

    // How it looks: "spell" (a skeleton's), "arcane" (the wizard's) or "bolt" (the archer's).
    kind { _kind }
    kind=(v) { _kind = v }

    // Push given to what it hits.
    knockback { _knockback }
    knockback=(v) { _knockback = v }

    // Radius of the blast on impact that also hits targets around it (0: none).
    burst { _burst }
    burst=(v) { _burst = v }

    // Called with (target, damage) for each target it hurts.
    onHit { _onHit }
    onHit=(v) { _onHit = v }

    transform { _trx }
    meshFilter { _mf }
    meshRenderer { _mr }

    // The class of object this projectile damages (Player, or Enemy once deflected).
    target { _target }
    target=(v) { _target = v }

    // Who cast it; a deflected spell flies back at them.
    owner { _owner }
    owner=(v) { _owner = v }

    direction { _direction }
    direction=(v) { _direction = v }

    speed { _speed }
    speed=(v) { _speed = v }

    lifetime { _lifetime }
    lifetime=(v) { _lifetime = v }

    damage { _damage }
    damage=(v) { _damage = v }
    reflected { _reflected }

    // False for a shot no blade or shield can turn back: it goes through a block (a skeleton
    // archer's bolt), and only a dodge escapes it.
    reflectable { _reflectable }
    reflectable=(v) { _reflectable = v }
    canDeflect { !_reflected && _reflectable }

    // A bolt that no blade turns back still breaks on one: a melee hero's swing that meets it
    // smashes it out of the air (Barbarian, Highlander). Spells fly back instead (deflect).
    canSmash { !_reflected && !_reflectable && _kind == "bolt" }

    smash() {
        Fx.sparks(transform.position, _direction * -1)
        Sfx.at("block", transform.position, 0.7, 1.5)
        Fx.number(transform.position, "smashed", Vec3.new(0.85, 0.85, 0.9))
        // Online, on a client: the host owns the bolt, so it breaks it there for everyone.
        if (Online.puppet && netId != 0) {
            rpc("netSmash_", [])
            netRemove()
            return
        }
        remove()
    }

    // On the host: a client's hero broke this bolt with a swing.
    #!rpc(mode = "any")
    netSmash_() {
        if (!Online.isHost || !isValid || !canSmash) return
        remove()
    }

    // Knocked back by the player's weapon: now it hurts enemies, harder and faster.
    deflect(dir, newTarget) {
        _direction = dir.normalized
        _target = newTarget
        _speed = _speed * 1.6
        _damage = 35
        _lifetime = 3
        _reflected = true
        Bounty.bump("reflect")
        _mr.highlight = Vec4.new(1, 0.7, 0.25, 0.55)
        Fx.sparks(transform.position, _direction)
        Fx.spellBurst(transform.position)
        Fx.hitStop(0.06)
        Fx.shake(0.1)
        Sfx.at("block", transform.position)
        Sfx.at("spell_cast", transform.position, 0.5)
        if (Online.isHost) rpc("netDeflect_", [transform.position, _direction, _speed])
    }

    // --- Online: a client's shots fly on their own; the host removes them ---
    //
    // A shot of a hero played on a client is judged by that client: it sees the monsters a moment
    // behind the host, and aims at what it sees. When its copy runs into one, it tells the host
    // (netClaim_), which lands the hit if that monster still stands close to where the client
    // saw it, and otherwise lets the shot fly on.

    // Online, on a client: the hero who fired it (their network id; heroes have the same one
    // everywhere).
    ownerId=(v) { _owner = Network.find(v) }

    // How far the monster may stand from where a client saw its shot hit (m): the client sees it
    // up to a ping and a bit behind.
    static claimReach { 3 }

    // On a client: whether this machine plays the hero who fired it.
    mine_ {
        if (_mine == null) {
            var m = _owner != null && _owner.isValid ? GameState.memberOf(_owner) : null
            _mine = m != null && Online.isLocal(m)
        }
        return _mine
    }

    // On a client: the monster this shot's copy runs into on the way from origin over step, before
    // any wall, or null.
    claimSweep_(origin, step) {
        var reach = step
        var walls = CollisionFlags.default | CollisionFlags.Static
        var wall = Physics.sphereCast(origin, direction, step, Projectile.radius, walls, walls)
        if (wall.hasHit) reach = (wall.point - origin).magnitude
        var best = null
        var bestAlong = 0
        for (e in GameState.enemies) {
            if (e.isValid && e.health > 0) {
                var to = e.transform.position - origin
                to.y = 0
                var along = Vec3.dot(to, direction)
                if (along >= -0.3 && along <= reach + 0.3) {
                    var side = to - direction * along
                    if (side.magnitude < Projectile.radius + 0.55 && (best == null || along < bestAlong)) {
                        best = e
                        bestAlong = along
                    }
                }
            }
        }
        return best
    }

    // On the host: the client that plays this shot's hero saw it hit enemy at pos.
    #!rpc(mode = "any")
    netClaim_(enemy, pos) {
        if (!Online.isHost) return
        var m = _owner != null && _owner.isValid ? GameState.memberOf(_owner) : null
        if (m == null || m.pad == null || m.pad.peer != Network.remoteSender) return
        if (enemy == null || !enemy.isValid || enemy.health <= 0 || !(enemy is target)) return
        var d = enemy.transform.position - pos
        d.y = 0
        if (d.magnitude > Projectile.claimReach) return
        strike_(enemy)
    }

    #!rpc
    netDeflect_(position, dir, speed) {
        transform.position = position
        _direction = dir
        _speed = speed
        _reflected = true
        _mr.highlight = Vec4.new(1, 0.7, 0.25, 0.55)
    }

    netRemove() {
        GameState.removeProjectile(this)
        destroy()
    }

    // The spell's colours (null: the .gameobject's).
    coreColor { _coreColor }
    coreColor=(c) {
        _coreColor = c
        _mr.setColor("CoreColor", c)
    }
    rimColor { _rimColor }
    rimColor=(c) {
        _rimColor = c
        _mr.setColor("RimColor", c)
    }

    start() {
        GameState.addProjectile(this)
    }

    remove() {
        Online.despawned(this)
        GameState.removeProjectile(this)
        destroy()
    }

    trail() {
        if (_reflected) {
            Fx.reflectTrail(transform.position)
        } else if (_kind == "arcane") {
            Fx.arcaneTrail(transform.position)
        } else if (_kind == "bolt") {
            Fx.boltTrail(transform.position)
        } else {
            Fx.spellTrail(transform.position)
        }
    }

    impact() {
        var pos = transform.position
        if (_kind == "bolt") {
            Fx.sparks(pos, -direction)
            Sfx.at("hit", pos, 0.7, 1.3)
        } else if (_kind == "arcane") {
            Fx.arcaneBurst(pos, Math.max(_burst, 0.6))
            Sfx.at("spell_hit", pos, _burst > 0 ? 1 : 0.6, _burst > 0 ? 0.8 : 1.3)
            if (_burst > 0) Fx.shake(0.1)
        } else {
            Fx.spellBurst(pos)
            Sfx.at("spell_hit", pos, 0.8)
        }
    }

    // Hurts one target; true if it took the hit.
    hurt(obj, dir) {
        // A hero's shot hits with that hero's might (their whetstones).
        var by = _owner != null && _owner.isValid ? GameState.memberOf(_owner) : null
        if (by != null) GameState.acting = by
        var took = obj is target && (_reflectable ? obj.getHit(dir, _damage) : obj.getHitThrough(dir, _damage))
        if (by != null) GameState.acting = null
        if (!took) return false
        if (_knockback > 0 && obj.controller != null) obj.controller.applyImpulse(Vec3.new(dir.x, 0, dir.z).normalized * _knockback)
        if (_onHit != null) {
            _onHit.call(obj, _damage)
        } else if (_reflected) {
            Fx.number(obj.transform.position, "%(_damage)", Vec3.new(1, 0.8, 0.35))
            Fx.shake(0.1)
        }
        return true
    }

    // How fat the shot is when it sweeps for hits (m).
    static radius { 0.2 }

    // What a shot can hit: the level, props and characters; not bodies on the floor (debris).
    static mask { CollisionFlags.all ^ CollisionFlags.debris ^ CollisionFlags.trigger }

    // The nearest thing on the way from origin over step metres, or null. Invisible colliders
    // (the blockers that keep characters out of lava) don't stop shots.
    // A hero's shot flies past the other heroes.
    sweep(origin, step) {
        var best = null
        var bestDist = 0
        var heroShot = _owner != null && _owner.isValid && GameState.memberOf(_owner) != null
        // A thrall's shot flies past the heroes too, and a hero's or a thrall's past the thralls.
        if (!heroShot && _owner != null && _owner.isValid && GameState.allies.contains(_owner)) heroShot = true
        for (hit in Physics.sphereCastAll(origin, direction, step, Projectile.radius, CollisionFlags.default, Projectile.mask)) {
            if (hit.gameObject is InvisibleCollider) continue
            if (heroShot && (GameState.heroObjects.contains(hit.gameObject) || GameState.allies.contains(hit.gameObject))) continue
            var d = (hit.point - origin).magnitude
            if (best == null || d < bestDist) {
                best = hit
                bestDist = d
            }
        }
        return best
    }

    // It runs into struck (or nothing): hurts or smashes it, bursts, and is gone.
    strike_(struck) {
        if (struck != null) {
            // Any shot breaks a barrel or crate it runs into, a skeleton's spell as much as a bolt.
            if (struck is Breakable) {
                struck.smash(direction)
            } else {
                hurt(struck, direction)
            }
        }
        if (_burst > 0) Barrel.smashAround(transform.position, _burst, direction)
        if (_burst > 0) {
            // The blast catches everything else around the impact.
            for (e in GameState.enemies.toList) {
                if (e != struck && e.health > 0 && e is target) {
                    var d = e.transform.position - transform.position
                    d.y = 0
                    if (d.magnitude < _burst) hurt(e, d.magnitude > 0.01 ? d.normalized : direction)
                }
            }
        }
        impact()
        remove()
    }

    update() {
        if (Online.puppet) {
            if (mine_) {
                var claimed = claimSweep_(transform.position, speed * Time.deltaTime)
                if (claimed != null) {
                    // The host's hit brings its sparks and sound back here.
                    rpc("netClaim_", [claimed, claimed.transform.position])
                    netRemove()
                    return
                }
            }
            transform.position = transform.position + direction * speed * Time.deltaTime
            trail()
            lifetime = lifetime - Time.deltaTime
            if (lifetime <= 0) netRemove()
            return
        }
        // Sweeps the whole way it moves this frame, so it neither skips past nor stops short.
        var origin = transform.position
        var step = speed * Time.deltaTime
        var hit = sweep(origin, step)
        transform.position = origin + direction * step
        trail()

        if (hit != null) {
            strike_(hit.gameObject)
            return
        }

        lifetime = lifetime - Time.deltaTime
        if (lifetime <= 0) {
            impact()
            remove()
        }
    }
}
