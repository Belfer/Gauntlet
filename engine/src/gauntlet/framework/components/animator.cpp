#include "gauntlet/framework/components/animator.hpp"
#include "gauntlet/framework/components/animator.serial.hpp"

#include <gauntlet/engine/core/time.hpp>

Animator::Animator()
{
	// Dummy so compiler doesn't optimize away this source file
}

static SizeType GetPositionIndex(const Animation::Keyframes& keys, f32 time)
{
    for (SizeType index = 0; index < keys.positionKeys.size() - 1; ++index)
    {
        if (time < keys.positionKeys[index + 1].timeStamp)
            return index;
    }
    return keys.positionKeys.size() - 2;
}

static SizeType GetRotationIndex(const Animation::Keyframes& keys, f32 time)
{
    for (SizeType index = 0; index < keys.rotationKeys.size() - 1; ++index)
    {
        if (time < keys.rotationKeys[index + 1].timeStamp)
            return index;
    }
    return keys.rotationKeys.size() - 2;
}

static SizeType GetScaleIndex(const Animation::Keyframes& keys, f32 time)
{
    for (SizeType index = 0; index < keys.scaleKeys.size() - 1; ++index)
    {
        if (time < keys.scaleKeys[index + 1].timeStamp)
            return index;
    }
    return keys.scaleKeys.size() - 2;
}

static f32 GetScaleFactor(f32 time, f32 lastTimeStamp, f32 nextTimeStamp)
{
    f32 scaleFactor = 0.0f;
    f32 midWayLength = time - lastTimeStamp;
    f32 framesDiff = nextTimeStamp - lastTimeStamp;
    scaleFactor = midWayLength / framesDiff;
    return scaleFactor;
}

// Local transform of one bone, kept as separate parts so two poses can be blended.
struct BonePose
{
    Vec3 position = Vec3(0, 0, 0);
    Quat rotation = Quat(0, 0, 0, 1);
    Vec3 scale = Vec3(1, 1, 1);
};

static Vec3 SamplePosition(const Animation::Keyframes& keys, f32 time)
{
    if (keys.positionKeys.size() == 1)
        return keys.positionKeys[0].position;

    const SizeType i0 = GetPositionIndex(keys, time);
    const f32 t = GetScaleFactor(time, keys.positionKeys[i0].timeStamp, keys.positionKeys[i0 + 1].timeStamp);
    return Vec3::Lerp(keys.positionKeys[i0].position, keys.positionKeys[i0 + 1].position, t);
}

static Quat SampleRotation(const Animation::Keyframes& keys, f32 time)
{
    if (keys.rotationKeys.size() == 1)
        return keys.rotationKeys[0].rotation;

    const SizeType i0 = GetRotationIndex(keys, time);
    const f32 t = GetScaleFactor(time, keys.rotationKeys[i0].timeStamp, keys.rotationKeys[i0 + 1].timeStamp);
    return Quat::Slerp(keys.rotationKeys[i0].rotation, keys.rotationKeys[i0 + 1].rotation, t);
}

static Vec3 SampleScale(const Animation::Keyframes& keys, f32 time)
{
    if (keys.scaleKeys.size() == 1)
        return keys.scaleKeys[0].scale;

    const SizeType i0 = GetScaleIndex(keys, time);
    const f32 t = GetScaleFactor(time, keys.scaleKeys[i0].timeStamp, keys.scaleKeys[i0 + 1].timeStamp);
    return Vec3::Lerp(keys.scaleKeys[i0].scale, keys.scaleKeys[i0 + 1].scale, t);
}

// Returns false when the clip doesn't animate this bone (it keeps its bind pose).
static bool SamplePose(const Animation& anim, const String& boneName, f32 time, BonePose& pose)
{
    auto it = anim.GetChannels().find(boneName);
    if (it == anim.GetChannels().end())
        return false;

    pose.position = SamplePosition(it->second, time);
    pose.rotation = SampleRotation(it->second, time);
    pose.scale = SampleScale(it->second, time);
    return true;
}

static Mat4 ComposePose(const BonePose& pose)
{
    Quat rotation = pose.rotation;
    return Mat4::Translate(pose.position) * Mat4::Rotate(rotation.Normalized()) * Mat4::Scale(pose.scale);
}

// Advances a clip's playhead in ticks; returns true when a non-looping clip has reached its end.
static bool AdvanceTime(const Animation& anim, f32& time, f32 speed, bool looping, f32 dt)
{
    time += speed * anim.GetTicksPerSecond() * dt;
    if (looping)
    {
        time = std::fmod(time, anim.GetDuration());
        return false;
    }

    time = Math::Min(time, anim.GetDuration());
    return time >= anim.GetDuration();
}

static BonePose BlendPose(const BonePose& a, const BonePose& b, f32 t)
{
    BonePose out;
    out.position = Vec3::Lerp(a.position, b.position, t);
    out.rotation = Quat::Slerp(a.rotation, b.rotation, t);
    out.scale = Vec3::Lerp(a.scale, b.scale, t);
    return out;
}

static f32 Smooth(f32 t) { return t * t * (3.0f - 2.0f * t); }

// A track's clips for this frame: advances the playheads and the crossfade.
struct TrackFrame
{
    const Animation* current = nullptr;
    const Animation* previous = nullptr;
    f32 weight = 1.0f; // of the current clip against the previous one
};

// The events a playhead passed going from one time to the next (in ticks), wrapping round a loop.
static void CollectEvents(const Animation& anim, f32 from, f32 to, bool wrapped, List<String>& out)
{
    const f32 tps = anim.GetTicksPerSecond() > 0.0f ? anim.GetTicksPerSecond() : 1.0f;
    for (const auto& ev : anim.GetEvents())
    {
        const f32 t = ev.time * tps;
        const bool passed = wrapped ? (t > from || t <= to) : (t > from && t <= to);
        if (passed)
            out.emplace_back(ev.name);
    }
}

static TrackFrame AdvanceTrack(Animator::Track& track, const List<Resource<Animation>>& clips, f32 blendTime, f32 dt, List<String>* events)
{
    TrackFrame frame;
    if (track.current == -1 || track.current >= clips.size() || !clips[track.current])
        return frame;

    frame.current = &clips[track.current].GetData();
    const f32 before = track.time;
    const bool wasEnded = track.hasEnded;
    if (AdvanceTime(*frame.current, track.time, track.speed, track.looping, dt))
        track.hasEnded = true;
    if (events && dt > 0.0f && track.speed > 0.0f && !wasEnded && !frame.current->GetEvents().empty())
    {
        // A clip that just started (time 0) fires the events at 0 too.
        const f32 from = before <= 0.0f ? -1.0f : before;
        CollectEvents(*frame.current, from, track.time, track.looping && track.time < before, *events);
    }

    // Crossfade: keep playing the previous clip until the blend completes.
    if (track.blend < 1.0f && track.previous != -1 && track.previous < clips.size() && clips[track.previous])
    {
        frame.previous = &clips[track.previous].GetData();
        AdvanceTime(*frame.previous, track.previousTime, track.speed, track.previousLooping, dt);
        track.blend = blendTime > 0.0f ? Math::Min(track.blend + dt / blendTime, 1.0f) : 1.0f;
    }
    else
    {
        track.blend = 1.0f;
        track.previous = -1;
    }

    // Smoothstep the weight so the fade eases in and out.
    frame.weight = Smooth(track.blend);
    return frame;
}

// One bone's pose from a track; false if neither of its clips animates the bone.
static bool SampleTrack(const TrackFrame& frame, const Animator::Track& track, const String& bone, BonePose& pose)
{
    if (!frame.current)
        return false;

    BonePose cur, prev;
    const bool hasCur = SamplePose(*frame.current, bone, track.time, cur);
    const bool hasPrev = frame.previous && SamplePose(*frame.previous, bone, track.previousTime, prev);

    if (hasCur && hasPrev)
        pose = BlendPose(prev, cur, frame.weight);
    else if (hasCur)
        pose = cur;
    else if (hasPrev)
        pose = prev;
    return hasCur || hasPrev;
}

void Animator::Update()
{
    Update(Time::GetDeltaTime());
}

f32 Animator::GetTime() const
{
    if (m_base.current == -1 || m_base.current >= m_animations.size() || !m_animations[m_base.current])
        return 0.0f;
    const f32 tps = m_animations[m_base.current]->GetTicksPerSecond();
    return tps > 0.0f ? m_base.time / tps : 0.0f;
}

void Animator::SetTime(f32 seconds)
{
    if (m_base.current == -1 || m_base.current >= m_animations.size() || !m_animations[m_base.current])
        return;
    const auto& anim = m_animations[m_base.current].GetData();
    m_base.time = Math::Clamp(seconds * anim.GetTicksPerSecond(), 0.0f, anim.GetDuration());
    m_base.hasEnded = false;
    m_base.blend = 1.0f;
    m_base.previous = -1;
}

Mat4 Animator::GetSocketMatrix(const String& name)
{
    if (!m_skeleton)
        return Mat4::Identity();
    const Skeleton::Socket* socket = m_skeleton->FindSocket(name);
    if (!socket)
        return GetBoneMatrix(name); // a bone's name works too
    return GetBoneMatrix(socket->bone) * socket->GetLocalMatrix();
}

void Animator::Update(f32 dt)
{
    m_firedEvents.clear();

    // Reset to identity
    for (auto& mat : m_boneMatrices)
        mat = Mat4::Identity();
    for (auto& mat : m_boneMatrices2)
        mat = Mat4::Identity();

    if (!m_skeleton)
        return;

    // With no clip playing the skeleton holds its bind pose.
    const TrackFrame base = m_base.current == -1 ? TrackFrame() : AdvanceTrack(m_base, m_animations, m_blendTime, dt, &m_firedEvents);
    if (!base.current && !m_bindPoseWhenIdle)
        return;

    // The layer eases towards its target weight over the blend time.
    const f32 step = m_blendTime > 0.0f ? dt / m_blendTime : 1.0f;
    m_layerWeight = m_layerWeight < m_layerTarget
        ? Math::Min(m_layerWeight + step, m_layerTarget)
        : Math::Max(m_layerWeight - step, m_layerTarget);

    TrackFrame layer;
    if (m_layerWeight > 0.0f)
        layer = AdvanceTrack(m_layer, m_animations, m_blendTime, dt, &m_firedEvents);
    const f32 layerWeight = Smooth(m_layerWeight);

    const auto& skelData = m_skeleton.GetData();
    const auto& boneTree = skelData.GetBoneTree();
    const auto& boneMap = skelData.GetBoneMap();
    const auto& bones = skelData.GetBones();

    // Walks the hierarchy with the parent's world matrix and whether the parent is under the mask.
    struct Walk
    {
        Mat4 matrix;
        bool masked;
    };

    // Compute hierarchy and animation transforms
    boneTree.RecurseParam<Walk>(Walk{ Mat4::Identity(), false }, boneTree.GetRoot(),
        [&](const Walk& parent, TreeNodeId nodeId, const TreeNode<String>& node)
        {
            auto nodeBoneIdx = boneMap.find(node.data)->second;
            const auto& bone = bones[nodeBoneIdx];
            const bool masked = parent.masked || node.data == m_layerMask;

            BonePose pose;
            bool hasPose = SampleTrack(base, m_base, node.data, pose);

            BonePose layerPose;
            if (masked && layer.current && SampleTrack(layer, m_layer, node.data, layerPose))
            {
                pose = hasPose ? BlendPose(pose, layerPose, layerWeight) : layerPose;
                hasPose = true;
            }

            const Mat4 boneMatrix = hasPose ? ComposePose(pose) : bone.local;
            const Mat4 worldMatrix = parent.matrix * boneMatrix;

            m_boneMatrices[nodeBoneIdx] = worldMatrix * bone.offset;
            m_boneMatrices2[nodeBoneIdx] = worldMatrix;

            return Walk{ worldMatrix, masked };
        });

    // Update graphics buffers
    if (m_resources == INVALID_GRAPHICS_HANDLE)
    {
        ResourceBindingElement resourceElems[] =
        {
            ResourceBindingElement { ShaderType::VERTEX, "Animation", 1, ResourceBindingType::UNIFORM_BUFFER, ResourceBindingAccess::STATIC }
        };

        ResourceBindingInfo resourceBindingInfo;
        resourceBindingInfo.resources = resourceElems;
        resourceBindingInfo.numResources = 1;
        
        m_resources = Graphics::CreateResourceBinding(resourceBindingInfo);
    }

    if (m_buffer == INVALID_GRAPHICS_HANDLE)
    {
        BufferInfo info;
        info.strideBytes = sizeof(Mat4);
        info.type = BufferType::UNIFORM_BUFFER;
        info.usage = BufferUsage::DYNAMIC;
        info.access = BufferAccess::WRITE;

        m_buffer = Graphics::CreateBuffer(info);

        Graphics::BindResource(m_resources, "Animation", m_buffer);
    }
    
    BufferData data;
    data.dataSize = static_cast<u32>(m_boneMatrices.size() * sizeof(Mat4));
    data.pData = m_boneMatrices.data();
    Graphics::UpdateBuffer(m_buffer, data);
}