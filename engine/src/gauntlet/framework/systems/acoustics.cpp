#include "gauntlet/framework/systems/acoustics.hpp"
#include <gauntlet/engine/core/profiler.hpp>

#include "gauntlet/framework/components/audio_listener.hpp"
#include "gauntlet/framework/components/transform.hpp"

#include <gauntlet/engine/modules/audio.hpp>

void Acoustics::Initialize()
{
}

void Acoustics::Shutdown()
{
}

void Acoustics::Update()
{
    PROFILE_SCOPE("Acoustics", ProfileCategory::AUDIO);
    // The (first) entity with an AudioListener is the ears of the scene.
    bool found = false;
    EntityManager::ForEach<AudioListener, Transform>(
        [&](const Entity& entity, const AudioListener& listener, const Transform& trx)
        {
            if (found)
                return;
            found = true;

            const Mat4& m = trx.GetMatrix();
            const Vec3 position(m.data[12], m.data[13], m.data[14]);
            // Views look down local +Z with a right-handed LookAt, so screen-right is local -X.
            Vec3 right(-m.data[0], -m.data[1], -m.data[2]);
            Audio::SetListener(position, right.Normalized());
        });
}

void Acoustics::Render()
{
}
