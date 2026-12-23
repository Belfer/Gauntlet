#pragma once

#include "gauntlet/framework/resources/animation.hpp"
#include "gauntlet/framework/resources/skeleton.hpp"

#include <gauntlet/engine/core/ecs.hpp>
#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/core/resource.hpp>
#include <gauntlet/engine/modules/graphics.hpp>

// Animation playback: a base track drives the whole skeleton, and an optional layer track
// overrides one bone and everything below it (e.g. "spine" for the upper body) at a weight.
// Each track crossfades when its clip changes.
class Animator : public Component<Animator>
{
public:
	struct Track
	{
		SizeType current = -1;
		f32 time = 0;
		f32 speed = 1.0f;
		bool looping = true;
		bool hasEnded = false;

		// Crossfade state: the clip being faded out and how far the fade has got (0..1).
		SizeType previous = -1;
		f32 previousTime = 0;
		bool previousLooping = true;
		f32 blend = 1.0f;

		void Play(SizeType clip, f32 blendTime)
		{
			if (current == clip)
				return;
			if (current != -1 && blendTime > 0.0f)
			{
				previous = current;
				previousTime = time;
				previousLooping = looping;
				blend = 0.0f;
			}
			current = clip;
			time = 0.f;
			hasEnded = false;
		}

		// Plays a clip from its start even if it is already playing, fading from where it was.
		void Restart(SizeType clip, f32 blendTime)
		{
			if (current == clip)
				current = -2;
			Play(clip, blendTime);
			if (previous == SizeType(-2))
				previous = clip;
		}
	};

	Animator();

	inline void OnPostCopy() override
	{
		m_resources = INVALID_GRAPHICS_HANDLE;
		m_buffer = INVALID_GRAPHICS_HANDLE;

		RefreshBones();
		RefreshCurrent();
	}

	void OnRemoved() override
	{
		if (m_resources != INVALID_GRAPHICS_HANDLE)
			Graphics::DestroyResourceBinding(m_resources);

		if (m_buffer != INVALID_GRAPHICS_HANDLE)
			Graphics::DestroyBuffer(m_buffer);
	}
	
	inline const Resource<Skeleton>& GetSkeleton() const { return m_skeleton; }
	inline void SetSkeleton(const Resource<Skeleton>& skeleton)
	{
		m_skeleton = skeleton;
		RefreshBones();
	}

	inline const List<Resource<Animation>>& GetAnimations() const { return m_animations; }
	inline SizeType GetAnimationCount() const { return m_animations.size(); }

	inline void AddAnimation(const Resource<Animation>& anim)
	{
		m_animations.emplace_back(anim);
		RefreshCurrent();
	}

	inline const Resource<Animation>& GetAnimation(SizeType index) const
	{
		GAUNTLET_ENSURE(index < m_animations.size());
		return m_animations[index];
	}

	inline void SetAnimation(SizeType index, const Resource<Animation>& anim)
	{
		GAUNTLET_ENSURE(index < m_animations.size());
		m_animations[index] = anim;
		RefreshCurrent();
	}

	inline void RemoveAnimation(SizeType index)
	{
		GAUNTLET_ENSURE(index < m_animations.size());
		m_animations.erase(m_animations.begin() + index);
		RefreshCurrent();
	}

	inline SizeType GetCurrent() const { return m_base.current; }
	// Switching clips crossfades from the pose of the old clip over GetBlendTime() seconds.
	inline void SetCurrent(SizeType current) { m_base.Play(current, m_blendTime); }

	inline f32 GetBlendTime() const { return m_blendTime; }
	inline void SetBlendTime(f32 seconds) { m_blendTime = seconds; }

	inline bool HasEnded() const { return m_base.hasEnded; }
	inline f32 GetDuration(SizeType index) const
	{
		const auto& anim = GetAnimation(index);
		if (!anim) return 0.f;
		const auto& animData = anim.GetData();
		return animData.GetDuration() / animData.GetTicksPerSecond();
	}

	inline f32 GetSpeed() const { return m_base.speed; }
	inline void SetSpeed(f32 speed) { m_base.speed = speed; }

	inline bool GetLooping() const { return m_base.looping; }
	inline void SetLooping(bool looping) { m_base.looping = looping; }

	// --- Layer ---

	// The bone the layer starts at; it drives that bone and its children.
	inline const String& GetLayerMask() const { return m_layerMask; }
	inline void SetLayerMask(const String& bone) { m_layerMask = bone; }

	inline SizeType GetLayerCurrent() const { return m_layer.current; }
	inline void SetLayerCurrent(SizeType current) { m_layer.Play(current, m_blendTime); }

	inline void PlayLayer(SizeType clip) { m_layer.Restart(clip, m_blendTime); }

	inline bool LayerHasEnded() const { return m_layer.hasEnded; }

	inline f32 GetLayerSpeed() const { return m_layer.speed; }
	inline void SetLayerSpeed(f32 speed) { m_layer.speed = speed; }

	inline bool GetLayerLooping() const { return m_layer.looping; }
	inline void SetLayerLooping(bool looping) { m_layer.looping = looping; }

	// How much the layer overrides the base pose (0..1). The weight eases to the target over
	// the blend time, so turning a layer on or off doesn't pop; below 1 the base shows through.
	inline f32 GetLayerWeight() const { return m_layerTarget; }
	inline void SetLayerWeight(f32 weight) { m_layerTarget = Math::Clamp(weight, 0.0f, 1.0f); }

	inline Mat4 GetBoneMatrix(const String& name)
	{
		const auto& skelData = m_skeleton.GetData();
		auto it = skelData.GetBoneMap().find(name);
		if (it == skelData.GetBoneMap().end())
		{
			return Mat4::Identity();
		}
		return m_boneMatrices2[it->second];
	}

	// A socket's matrix in the model's space (its bone's, then the socket's offset); a bone's
	// name works too. Identity if there's neither.
	Mat4 GetSocketMatrix(const String& name);

	// The playhead of the base track in seconds; setting it jumps there (the Asset Editor's scrubbing).
	f32 GetTime() const;
	void SetTime(f32 seconds);

	// The clips' events the playheads passed in the last Update, in order.
	inline const List<String>& GetFiredEvents() const { return m_firedEvents; }
	inline SizeType GetFiredEventCount() const { return m_firedEvents.size(); }
	inline String GetFiredEvent(SizeType index) const { return index < m_firedEvents.size() ? m_firedEvents[index] : String(); }

	// Skins in the bind pose when no clip is playing (the Asset Editor's skeleton preview);
	// otherwise an idle Animator leaves its bones alone.
	inline void SetBindPoseWhenIdle(bool bindPose) { m_bindPoseWhenIdle = bindPose; }

	inline GraphicsHandle GetResources() const { return m_resources; }
	// Each bone's skinning matrix (its pose times its offset), as the GPU gets them.
	inline const List<Mat4>& GetSkinMatrices() const { return m_boneMatrices; }

	void Update();
	void Update(f32 deltaSeconds);

private:
	inline void RefreshBones()
	{
		m_boneMatrices.clear();
		m_boneMatrices2.clear();
		if (!m_skeleton)
			return;

		m_boneMatrices.resize(m_skeleton->GetBones().size());
		m_boneMatrices2.resize(m_skeleton->GetBones().size());
	}

	inline void RefreshCurrent()
	{
		if (m_base.current == -1 && !m_animations.empty())
		{
			m_base.current = 0;
			return;
		}

		if (m_base.current >= m_animations.size())
			m_base.current = -1;
		if (m_layer.current != -1 && m_layer.current >= m_animations.size())
			m_layer.current = -1;
	}

private:
	template <typename T>
	friend class Serial;

	template <typename T>
	friend class Inspector;

	Resource<Skeleton> m_skeleton;
	List<Resource<Animation>> m_animations;

	Track m_base;
	Track m_layer;
	String m_layerMask = "spine";
	f32 m_layerTarget = 0.0f;
	f32 m_layerWeight = 0.0f;
	f32 m_blendTime = 0.15f;

	List<Mat4> m_boneMatrices;
	List<Mat4> m_boneMatrices2;
	List<String> m_firedEvents;
	bool m_bindPoseWhenIdle = false;

	GraphicsHandle m_resources = INVALID_GRAPHICS_HANDLE;
	GraphicsHandle m_buffer = INVALID_GRAPHICS_HANDLE;
};