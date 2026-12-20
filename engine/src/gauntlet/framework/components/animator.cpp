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
static bool AdvanceTime(const Animation& anim, f32& time, f32 speed, bool looping)
{
    time += speed * anim.GetTicksPerSecond() * Time::GetDeltaTime();
    if (looping)
    {
        time = std::fmod(time, anim.GetDuration());
        return false;
    }

    time = Math::Min(time, anim.GetDuration());
    return time >= anim.GetDuration();
}

void Animator::Update()
{
    // Reset to identity
    for (auto& mat : m_boneMatrices)
        mat = Mat4::Identity();
    for (auto& mat : m_boneMatrices2)
        mat = Mat4::Identity();

    // Validate state
    if (!m_skeleton || m_current == -1)
        return;

    const auto& anim = GetAnimation(m_current);
    if (!anim) return;

    const auto& animData = anim.GetData();
    if (AdvanceTime(animData, m_time, m_speed, m_looping))
        m_hasEnded = true;

    // Crossfade: keep playing the previous clip until the blend completes.
    const Animation* prevData = nullptr;
    if (m_blend < 1.0f && m_previous != -1 && m_previous < m_animations.size() && m_animations[m_previous])
    {
        prevData = &m_animations[m_previous].GetData();
        AdvanceTime(*prevData, m_previousTime, m_speed, m_previousLooping);
        m_blend = Math::Min(m_blend + Time::GetDeltaTime() / m_blendTime, 1.0f);
    }
    else
    {
        m_blend = 1.0f;
        m_previous = -1;
    }

    // Smoothstep the weight so the fade eases in and out.
    const f32 weight = m_blend * m_blend * (3.0f - 2.0f * m_blend);

    const auto& skelData = m_skeleton.GetData();
    const auto& boneTree = skelData.GetBoneTree();
    const auto& boneMap = skelData.GetBoneMap();
    const auto& bones = skelData.GetBones();

    // Compute hierarchy and animation transforms
    boneTree.RecurseParam<Mat4>(Mat4::Identity(), boneTree.GetRoot(),
        [&](const Mat4& parentMatrix, TreeNodeId nodeId, const TreeNode<String>& node)
        {
            auto nodeBoneIdx = boneMap.find(node.data)->second;
            const auto& bone = bones[nodeBoneIdx];

            BonePose pose, prevPose;
            const bool hasPose = SamplePose(animData, node.data, m_time, pose);
            const bool hasPrev = prevData && SamplePose(*prevData, node.data, m_previousTime, prevPose);

            Mat4 boneMatrix = bone.local;
            if (hasPose && hasPrev)
            {
                BonePose blended;
                blended.position = Vec3::Lerp(prevPose.position, pose.position, weight);
                blended.rotation = Quat::Slerp(prevPose.rotation, pose.rotation, weight);
                blended.scale = Vec3::Lerp(prevPose.scale, pose.scale, weight);
                boneMatrix = ComposePose(blended);
            }
            else if (hasPose)
            {
                boneMatrix = ComposePose(pose);
            }
            else if (hasPrev)
            {
                boneMatrix = ComposePose(prevPose);
            }

            Mat4 worldMatrix = parentMatrix * boneMatrix;

            m_boneMatrices[nodeBoneIdx] = worldMatrix * bone.offset;
            m_boneMatrices2[nodeBoneIdx] = worldMatrix;

            return worldMatrix;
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