#pragma once

#include "Engine/Guard.hpp"
#include "Engine/Time.hpp"
#include "Engine/Meta.hpp"
#include "Engine/TypeId.hpp"

#include <bitset>
#include <functional>
#include <vector>
#include <unordered_map>
#include <memory>
#include <algorithm>

#ifndef ECS_POOL_SIZE
#define ECS_POOL_SIZE 100
#endif

#ifndef ECS_MAX_COMPONENTS
#define ECS_MAX_COMPONENTS 64
#endif

namespace Engine
{
    class IPool
    {
    public:
        virtual ~IPool() {}

        virtual bool IsUsed(std::size_t idx) const = 0;
        virtual std::size_t GetFreeIndex() = 0;
        virtual std::size_t GetSize() const = 0;
        virtual void Remove(std::size_t idx) = 0;
        virtual void Clear() = 0;
    };

    // TODO: Add custom iterator to iterate over only valid slots
    template <typename TData>
    class Pool : public IPool
    {
    public:
        Pool(TData initializer, std::size_t size)
            : m_initializer(initializer)
        {
            m_used.resize(size);
            m_data.resize(size);

            //std::fill(std::begin(m_used), std::end(m_used), false);
        }
        virtual ~Pool() {}

        inline bool IsUsed(const TData& data) const
        {
            auto it = std::find(m_data.begin(), m_data.end(), data);
            if (it != m_data.end())
            {
                std::size_t idx = it - m_data.begin();
                return IsUsed(idx);
            }

            return false;
        }

        virtual inline bool IsUsed(std::size_t idx) const override
        {
            return m_used[idx];
        }

        inline TData& New()
        {
            std::size_t idx = GetFreeIndex();
            m_used[idx] = true;
            return Get(idx);
        }

        inline TData& New(std::size_t idx)
        {
            ASSERT(m_used[idx] == false, "New called on used index!");
            m_used[idx] = true;
            return Get(idx);
        }

        inline TData& Get(std::size_t idx)
        {
            ASSERT(idx < GetSize(), "Index out of bounds!");
            ASSERT(IsUsed(idx), "Index is not used!");

            return m_data[idx];
        }

        inline const TData& Get(std::size_t idx) const
        {
            ASSERT(idx < GetSize(), "Index out of bounds!");
            ASSERT(IsUsed(idx), "Index is not used!");

            return m_data[idx];
        }

        virtual inline std::size_t GetFreeIndex() override
        {
            for (std::size_t idx = 0; idx < GetSize(); ++idx)
            {
                if (!m_used[idx])
                    return idx;
            }

            Resize((GetSize() + 1) * 2);
            return GetFreeIndex();
        }

        inline TData& Set(std::size_t idx)
        {
            ASSERT(idx < GetSize(), "Index out of bounds!");
            ASSERT(IsUsed(idx), "Setting data to unused index!");

            return m_data[idx];
        }

        inline void Set(const TData& data)
        {
            std::size_t idx = GetFreeIndex();
            Set(idx, data);
        }

        inline void Set(std::size_t idx, const TData& data)
        {
            ASSERT(idx < GetSize(), "Index out of bounds!");
            ASSERT(IsUsed(idx), "Setting data to unused index!");

            m_data[idx] = data;
        }

        inline void Remove(const TData& data)
        {
            auto it = std::find(m_data.begin(), m_data.end(), data);
            if (it != m_data.end())
            {
                std::size_t idx = it - m_data.begin();
                Remove(idx);
            }
        }

        virtual inline void Remove(std::size_t idx) override
        {
            ASSERT(idx < GetSize(), "Index out of bounds!");
            ASSERT(IsUsed(idx), "Index is not used!");

            m_used[idx] = false;

            // Reset memory
            TData& data = m_data[idx];
            data.~TData();
            new(&data) TData(m_initializer);
        }

        inline TData& operator[](std::size_t idx)
        {
            return Get(idx);
        }

        inline const TData& operator[](std::size_t idx) const
        {
            return Get[idx];
        }

        virtual inline std::size_t GetSize() const override
        {
            return m_data.size();
        }

        virtual inline void Clear() override
        {
            for (std::size_t i = 0; i < GetSize(); ++i)
            {
                if (IsUsed(i))
                    Remove(i);
            }
        }

    private:
        inline void Resize(std::size_t size)
        {
            m_used.resize((m_used.size() + 1) * 2, false);
            m_data.resize((m_data.size() + 1) * 2, m_initializer);
        }

        TData m_initializer;
        std::vector<bool> m_used;
        std::vector<TData> m_data;
    };

    using SignalId = std::size_t;

    // TODO: Use TypeId
    struct ISignal
    {
        virtual ~ISignal() {}

        virtual void operator()(const void* p) = 0;

    protected:
        static SignalId RegisterId()
        {
            static SignalId s_counter = 0;
            return s_counter++;
        }
    };

    template <typename TEvent>
    struct Signal : public ISignal
    {
        explicit Signal(std::function<void(const TEvent&)> sigFn)
            : m_sigFn(sigFn)
        {}

        virtual void operator()(const void* ptr)
        {
            m_sigFn(*(static_cast<const TEvent*>(ptr)));
        }

        static SignalId Id()
        {
            static const SignalId s_id = RegisterId();
            return s_id;
        }

    private:
        std::function<void(const TEvent&)> m_sigFn;
    };

    using SigHandle = std::pair<SignalId, SignalId>;

    class Receiver
    {
    public:
        ~Receiver()
        {
            if (m_sigHandles.size() > 0)
            {
                m_clearSigFn(m_sigHandles);
            }
        }

    private:
        friend class EventBus;
        std::function<void(std::vector<SigHandle>&)> m_clearSigFn;
        std::vector<SigHandle> m_sigHandles;
    };

    class EventBus : NoCopy
    {
    public:
        using SigSPtr = std::shared_ptr<ISignal>;

        static void Initialize() {}
        static void Shutdown() {} // TODO, clean memory

        template <typename TEvent, typename TReceiver>
        static void Subscribe(TReceiver& receiver)
        {
            if (receiver.m_sigHandles.size() == 0)
            {
                receiver.m_clearSigFn = std::bind(&EventBus::ClearSignals, std::placeholders::_1);
            }

            void (TReceiver:: * receive)(const TEvent&) = &TReceiver::Receive;
            auto signal = new Signal<TEvent>(std::bind(receive, &receiver, std::placeholders::_1));

            auto& sigSlots = GetSlotsFor(Signal<TEvent>::Id());
            sigSlots.second[sigSlots.first] = SigSPtr(signal);

            receiver.m_sigHandles.emplace_back(std::make_pair(Signal<TEvent>::Id(), sigSlots.first));

            sigSlots.first++;
        }

        template <typename TEvent, typename TReceiver>
        static void Unsubscribe(TReceiver& receiver)
        {
            auto& sigSlots = GetSlotsFor(Signal<TEvent>::Id());
            for (auto handle : receiver.m_sigHandles)
            {
                if (handle.first == Signal<TEvent>::Id())
                {
                    sigSlots.second.erase(handle.second);
                }
            }
        }

        template <typename TEvent, typename... TArgs>
        static void Broadcast(TArgs&&... args)
        {
            Broadcast(TEvent(std::forward<TArgs>(args)...));
        }

        template <typename TEvent>
        static void Broadcast(const TEvent& event)
        {
            auto& sigSlots = GetSlotsFor(Signal<TEvent>::Id());
            for (auto sig : sigSlots.second)
            {
                (*sig.second)(static_cast<const void*>(&event));
            }
        }

    private:
        using SigSlots = std::unordered_map<SignalId, SigSPtr>;

        static std::pair<SignalId, SigSlots>& GetSlotsFor(SignalId eId)
        {
            if (eId >= GetBus().size())
            {
                GetBus().resize(eId + 1);
            }
            return GetBus()[eId];
        }

        static void ClearSignals(std::vector<SigHandle>& sigHandles)
        {
            for (auto handle : sigHandles)
            {
                auto& sigSlots = GetSlotsFor(handle.first);
                sigSlots.second.erase(handle.second);
            }
        }

        static std::vector<std::pair<SignalId, SigSlots>>& GetBus()
        {
            static std::vector<std::pair<SignalId, SigSlots>> s_bus;
            return s_bus;
        }
    };

    using EntityId = std::size_t;
    constexpr EntityId INVALID_ENTITY_ID = -1;

    class Entity;

    class IComponentRef;

    template <typename TCmp>
    class ComponentRef;

    using ComponentMask = std::bitset<ECS_MAX_COMPONENTS>;

    /// <summary>
    /// Event struct for when an entity is created.
    /// </summary>
    struct EntityCreatedEv
    {
        EntityCreatedEv(const Entity& e)
            : entity(e)
        {}

        const Entity& entity;
    };

    /// <summary>
    /// Event struct for when an entity is destroyed.
    /// </summary>
    struct EntityDestroyedEv
    {
        EntityDestroyedEv(const Entity& e)
            : entity(e)
        {}

        const Entity& entity;
    };

    /// <summary>
    /// Event struct for when any component is added to an entity.
    /// </summary>
    struct AnyComponentAddedEv
    {
        AnyComponentAddedEv(const Entity& e, const ComponentMask& cmpMask)
            : entity(e)
            , cmpMask(cmpMask)
        {}

        const Entity& entity;
        const ComponentMask& cmpMask;
    };

    /// <summary>
    /// Event struct for when any component is removed from an entity.
    /// </summary>
    struct AnyComponentRemovedEv
    {
        AnyComponentRemovedEv(const Entity& e, const ComponentMask& cmpMask)
            : entity(e)
            , cmpMask(cmpMask)
        {}

        const Entity& entity;
        const ComponentMask& cmpMask;
    };

    /// <summary>
    /// Event struct for when an component is added to an entity.
    /// </summary>
    /// <typeparam name="TCmp">Component type.</typeparam>
    template <typename TCmp>
    struct ComponentAddedEv
    {
        ComponentAddedEv(const Entity& e, const ComponentRef<TCmp>& c)
            : entity(e)
            , cmp(c)
        {}

        const Entity& entity;
        const ComponentRef<TCmp>& cmp;
    };

    /// <summary>
    /// Event struct for when an component is removed from an entity.
    /// </summary>
    /// <typeparam name="TCmp">Component type.</typeparam>
    template <typename TCmp>
    struct ComponentRemovedEv
    {
        ComponentRemovedEv(const Entity& e, const ComponentRef<TCmp>& c)
            : entity(e)
            , cmp(c)
        {}

        const Entity& entity;
        const ComponentRef<TCmp>& cmp;
    };

    /// <summary>
    /// The entity struct is a fancy wrapper for an ID.
    /// </summary>
    class Entity
    {
    public:
        Entity() : m_id(-1) {}
        Entity(std::size_t id)
            : m_id(id)
        {}

        inline bool operator <(const Entity& rhs) const { return GetId() < rhs.GetId(); }
        inline bool operator >(const Entity& rhs) const { return GetId() > rhs.GetId(); }
        inline bool operator ==(const Entity& rhs) const { return GetId() == rhs.GetId(); }
        inline bool operator !=(const Entity& rhs) const { return GetId() != rhs.GetId(); }

        /// <summary>
        /// Returns an invalid entity with no proper ID.
        /// </summary>
        /// <returns>Invalid Entity.</returns>
        static Entity Invalid() { return Entity(); }

        /// <summary>
        /// Returns the ID of this entity.
        /// </summary>
        /// <returns>Entity ID.</returns>
        inline EntityId GetId() const { return m_id; }

        /// <summary>
        /// Check whether this entity is valid.
        /// </summary>
        /// <returns>True if valid.</returns>
        inline bool IsValid() const;

        /// <summary>
        /// Gets the component mask associated with this entity.
        /// </summary>
        /// <returns>Entity component mask.</returns>
        inline ComponentMask GetComponentMask();

        /// <summary>
        /// Checks whether this entity's mask contains desired mask.
        /// </summary>
        /// <returns>True if entity contains mask.</returns>
        template<typename ... TCmps>
        inline bool HasComponents();

        /// <summary>
        /// Checks whether an entity has a given component.
        /// </summary>
        /// <typeparam name="TCmp">Component type.</typeparam>
        /// <returns>True if entity has component.</returns>
        template <typename TCmp>
        inline bool HasComponent() const;

        /// <summary>
        /// Adds a component to a given entity.
        /// </summary>
        /// <typeparam name="TCmp">Component type.</typeparam>
        /// <returns>A reference of the added component.</returns>
        template <typename TCmp>
        inline ComponentRef<TCmp> AddComponent() const;

        /// <summary>
        /// Return the component reference from the entity.
        /// </summary>
        /// <typeparam name="TCmp">Type of component.</typeparam>
        /// <returns>Component reference.</returns>
        template <typename TCmp>
        inline ComponentRef<TCmp> GetComponent() const;

        /// <summary>
        /// Removes a component from an entity.
        /// </summary>
        /// <typeparam name="TCmp">Component type.</typeparam>
        template <typename TCmp>
        inline void RemoveComponent() const;

        /// <summary>
        /// Destroys and invalidates an entity.
        /// </summary>
        inline void Destroy();

    private:
        friend class EntityManager;
        friend class IComponentRef;

        template <typename TCmp>
        inline TCmp* GetComponentPtr() const;

        EntityId m_id = -1;
    };

    class IComponentRef
    {
    public:
        virtual ~IComponentRef() {}

    protected:
        template <typename TCmp>
        inline TCmp* GetCmpPtr(const Entity& entity) const { return entity.GetComponentPtr<TCmp>(); }
    };

    template <typename TCmp>
    class ComponentRef : public IComponentRef
    {
    public:
        ComponentRef(const Entity& entity)
            : m_entity(entity)
        {}
        ~ComponentRef() {}

        inline TCmp* Get() const
        {
            if (!m_entity.IsValid() || !m_entity.HasComponent<TCmp>())
                return nullptr;

            return GetCmpPtr<TCmp>(m_entity);
        }

        inline TCmp* operator->() const { return Get(); }

        inline void Remove() const { m_entity.RemoveComponent<TCmp>(); }

    private:
        friend class Entity;
        friend class EntityManager;

        Entity m_entity;
    };

    class IComponentId
    {
    public:
        static EntityId NextId()
        {
            static EntityId s_nextCmpId = 0;
            return s_nextCmpId++;
        }
    };

    template <typename TCmp>
    class ComponentId : public IComponentId
    {
    public:
        static const ComponentMask& Mask()
        {
            static const EntityId s_id = NextId();
            ASSERT(s_id < ECS_MAX_COMPONENTS);

            static const ComponentMask s_mask((EntityId)1 << s_id);
            return s_mask;
        }
    };

    struct ComponentHandle
    {
        bool operator ==(const ComponentHandle& rhs) const { return mask == rhs.mask && idx == rhs.idx; }
        bool operator !=(const ComponentHandle& rhs) const { return mask != rhs.mask && idx != rhs.idx; }

        ComponentMask mask;
        std::size_t idx = 0;
    };

    template <typename TCmp>
    static constexpr void SetComponentMask(ComponentMask& cmpMask)
    {
        cmpMask |= ComponentId<TCmp>::Mask();
    }

    template <typename TCmpA, typename TCmpB, typename ... TCmps>
    static constexpr void SetComponentMask(ComponentMask& cmpMask)
    {
        cmpMask |= ComponentId<TCmpA>::Mask();
        SetComponentMask<TCmpB, TCmps...>(cmpMask);
    }

    static bool HasMask(const ComponentMask& a, const ComponentMask& b)
    {
        return (a & b) == b;
    }

    /// <summary>
    /// Entity manager handles all entity registries and memory allocations of components.
    /// </summary>
    class EntityManager : NoCopy
    {
    public:
        static void Initialize()
        {
            // Reserve the default number of entities for each registries
            GetCmpMaskMap().reserve(ECS_POOL_SIZE);
            GetCmpHandles().reserve(ECS_POOL_SIZE);

            // Reserve the max number of components for each pool entry
            GetCmpPoolMap().reserve(ECS_MAX_COMPONENTS);
        }

        static void Shutdown()
        {
        }

        /// <summary>
        /// Creates a new entity with valid ID.
        /// </summary>
        /// <returns>New valid entity.</returns>
        static Entity CreateEntity()
        {
            static EntityId s_nextEntityId = 0;

            // Setup entity
            Entity& entity = GetEntities().New();

            if (entity.m_id == -1)
                entity.m_id = s_nextEntityId++;

            // Update registries
            if (GetCmpMaskMap().find(entity.GetId()) == GetCmpMaskMap().end())
                GetCmpMaskMap().insert(std::make_pair(entity.GetId(), ComponentMask()));

            if (GetCmpHandles().find(entity.GetId()) == GetCmpHandles().end())
                GetCmpHandles().insert(std::make_pair(entity.GetId(), Pool<ComponentHandle>(ComponentHandle(), ECS_MAX_COMPONENTS)));

            // Broadcast event
            EventBus::Broadcast<EntityCreatedEv>(entity);
            return entity;
        }

        /// <summary>
        /// Destroys all entities.
        /// </summary>
        static void DestroyAll()
        {
            for (std::size_t i = 0; i < GetEntities().GetSize(); i++)
            {
                if (!GetEntities().IsUsed(i))
                    continue;

                Destroy(GetEntities().Get(i));
            }
        }

        using ForAllCallback = std::function<void(const Entity& e)>;

        template <typename ... TCmps>
        using ForEachCallback = std::function<void(const Entity& e, TCmps& ...cmps)>;

        /// <summary>
        /// Iterates through all valid entities and invokes a callback for each one.
        /// </summary>
        /// <param name="callback">Callback to invoke.</param>
        static void ForAll(const ForAllCallback& callback)
        {
            for (std::size_t i = 0; i < GetEntities().GetSize(); i++)
            {
                if (!GetEntities().IsUsed(i))
                    continue;

                auto& entity = GetEntities().Get(i);
                callback(entity);
            }
        }

        /// <summary>
        /// Iterates through all entities with given component and invokes a callback for each one.
        /// </summary>
        /// <typeparam name="...TCmps">Components to check for.</typeparam>
        /// <param name="callback">Callback to invoke.</param>
        template <typename ... TCmps>
        static void ForEach(typename meta::identity<ForEachCallback<TCmps...>>::type callback)
        {
            const ComponentMask& cmpMask = GetComponentMask<TCmps...>();
            for (std::size_t i = 0; i < GetEntities().GetSize(); i++)
            {
                if (!GetEntities().IsUsed(i))
                    continue;

                auto& entity = GetEntities().Get(i);
                if (HasMask(GetComponentMask(entity), cmpMask))
                    Unpack<TCmps...>(entity, callback);
            }
        }

    private:
        friend class Entity;

        /// <summary>
        /// Check whether a given entity is valid.
        /// </summary>
        /// <param name="entity">Entity to check.</param>
        /// <returns>True if entity is valid.</returns>
        static bool IsValid(const Entity& entity)
        {
            return GetEntities().IsUsed(entity);
        }

        /// <summary>
        /// Checks whether an entity has a given component.
        /// </summary>
        /// <typeparam name="TCmp">Component type.</typeparam>
        /// <param name="entity">Entity to check for component.</param>
        /// <returns>True if entity has component.</returns>
        template <typename TCmp>
        static bool HasComponent(const Entity& entity)
        {
            ASSERT(IsValid(entity));

            // Get component masks
            const ComponentMask& cmpMask = ComponentId<TCmp>::Mask();
            const ComponentMask& entityCmpMask = GetComponentMask(entity);

            // True if its subset
            return HasMask(entityCmpMask, cmpMask);
        }

        /// <summary>
        /// Adds a component to a given entity.
        /// </summary>
        /// <typeparam name="TCmp">Component type.</typeparam>
        /// <param name="entity">Entity to add component to.</param>
        /// <returns>A reference of the added component.</returns>
        template <typename TCmp>
        static void AddComponent(const Entity& entity)
        {
            ASSERT(IsValid(entity));
            ASSERT(!HasComponent<TCmp>(entity));

            // Update entity component mask
            const ComponentMask& cmpMask = ComponentId<TCmp>::Mask();
            ComponentMask& entityCmpMask = GetComponentMask(entity);
            entityCmpMask |= cmpMask;

            // Get available component index
            Pool<TCmp>& cmpPool = GetPool<TCmp>();
            std::size_t cmpIdx = cmpPool.GetFreeIndex();
            TCmp& cmp = cmpPool.New(cmpIdx);
            new (&cmp) TCmp();

            // Update component handle
            bool found = false;
            auto& cmpHandles = GetComponentHandles(entity);
            for (std::size_t i = 0; i < cmpHandles.GetSize(); i++)
            {
                if (!cmpHandles.IsUsed(i))
                    continue;

                auto& cmpHandle = cmpHandles.Get(i);
                if (HasMask(cmpHandle.mask, cmpMask))
                {
                    cmpHandle.idx = cmpIdx;
                    found = true;
                    break;
                }
            }

            // If component handle is not present we need to add it.
            if (!found)
            {
                auto& cmpHandle = cmpHandles.New();
                cmpHandle.mask = cmpMask;
                cmpHandle.idx = cmpIdx;
            }

            // Broadcast events
            EventBus::Broadcast<ComponentAddedEv<TCmp>>(entity, ComponentRef<TCmp>(entity));
            EventBus::Broadcast<AnyComponentAddedEv>(entity, cmpMask);
        }

        /// <summary>
        /// Return the component reference from the entity.
        /// </summary>
        /// <typeparam name="TCmp">Type of component.</typeparam>
        /// <param name="entity">Entity to get component from.</param>
        /// <returns>Component reference.</returns>
        template <typename TCmp>
        static TCmp& GetComponent(const Entity& entity)
        {
            ASSERT(IsValid(entity));
            ASSERT(HasComponent<TCmp>(entity));

            // Get component masks
            const ComponentMask& cmpMask = ComponentId<TCmp>::Mask();

            // Get component pool
            Pool<TCmp>& cmpPool = GetPool<TCmp>();

            // Get component
            auto& cmpHandles = GetComponentHandles(entity);
            for (std::size_t i = 0; i < cmpHandles.GetSize(); i++)
            {
                if (!cmpHandles.IsUsed(i))
                    continue;

                auto& cmpHandle = cmpHandles.Get(i);
                if (HasMask(cmpHandle.mask, cmpMask))
                {
                    return cmpPool.Get(cmpHandle.idx);
                }
            }

            ASSERT(false && "Critical error!");
            throw;
        }

        /// <summary>
        /// Removes a component from an entity.
        /// </summary>
        /// <typeparam name="TCmp">Component type.</typeparam>
        /// <param name="entity">Entity to remove component from.</param>
        template <typename TCmp>
        static void RemoveComponent(const Entity& entity)
        {
            ASSERT(IsValid(entity));
            ASSERT(HasComponent<TCmp>(entity));

            const ComponentMask& cmpMask = ComponentId<TCmp>::Mask();

            // Broadcast component removed event
            EventBus::Broadcast<ComponentRemovedEv<TCmp>>(entity, ComponentRef<TCmp>(entity));
            EventBus::Broadcast<AnyComponentRemovedEv>(entity, cmpMask);

            // Update entity component mask
            ComponentMask& entityCmpMask = GetComponentMask(entity);
            entityCmpMask ^= cmpMask;

            // Get component pool
            Pool<TCmp>& cmpPool = GetPool<TCmp>();

            // Update registries
            auto& cmpHandles = GetComponentHandles(entity);
            for (std::size_t i = 0; i < cmpHandles.GetSize(); i++)
            {
                if (!cmpHandles.IsUsed(i))
                    continue;

                auto& cmpHandle = cmpHandles.Get(i);
                if (HasMask(cmpHandle.mask, cmpMask))
                {
                    cmpPool.Remove(cmpHandle.idx);
                    cmpHandles.Remove(cmpHandle);
                    return;
                }
            }

            ASSERT(false && "Critical error!");
        }

        /// <summary>
        /// Destroys and invalidates an entity.
        /// </summary>
        /// <param name="entity">Entity to destroy.</param>
        static void Destroy(Entity& entity)
        {
            ASSERT(IsValid(entity));

            ComponentMask& entityMask = GetComponentMask(entity);

            // Broadcast entity destroyed event
            EventBus::Broadcast<EntityDestroyedEv>(entity);
            EventBus::Broadcast<AnyComponentRemovedEv>(entity, entityMask);

            // Remove components
            auto& cmpHandles = GetComponentHandles(entity);
            for (std::size_t i = 0; i < cmpHandles.GetSize(); i++)
            {
                if (!cmpHandles.IsUsed(i))
                    continue;

                auto& cmpHandle = cmpHandles.Get(i);
                GetCmpPoolMap()[cmpHandle.mask]->Remove(cmpHandle.idx);

                cmpHandle.idx = -1;
                cmpHandle.mask.reset();
            }
            cmpHandles.Clear();

            // Update registries
            entityMask.reset();
            GetEntities().Remove(entity);

            entity.m_id = -1;
        }

        /// <summary>
        /// Calculates the component mask for a give set of component types.
        /// </summary>
        /// <typeparam name="...TCmps">Set of component types.</typeparam>
        /// <returns>Component mask from component set.</returns>
        template <typename ... TCmps>
        static ComponentMask GetComponentMask()
        {
            ComponentMask cmpMask;
            SetComponentMask<TCmps...>(cmpMask);
            return cmpMask;
        }

        /// <summary>
        /// Return the non-const reference to the entity component mask.
        /// </summary>
        /// <param name="entity">The entity to get mask.</param>
        /// <returns>Entity mask reference.</returns>
        static ComponentMask& GetComponentMask(const Entity& entity)
        {
            ASSERT(IsValid(entity));
            auto it = GetCmpMaskMap().find(entity.GetId());
            ASSERT(it != GetCmpMaskMap().end());

            return it->second;
        }

        static Pool<ComponentHandle>& GetComponentHandles(const Entity& entity)
        {
            ASSERT(IsValid(entity));
            auto it = GetCmpHandles().find(entity.GetId());
            ASSERT(it != GetCmpHandles().end());

            return it->second;
        }

        /// <summary>
        /// End of recursion unpack impl.
        /// </summary>
        template<typename TCmp>
        static TCmp& UnpackImpl(const Entity& entity)
        {
            return GetComponent<TCmp>(entity);
        }

        /// <summary>
        /// Recursion unpack impl.
        /// </summary>
        template<typename TCmpA, typename TCmpB, typename ... TCmps>
        static TCmpA& UnpackImpl(const Entity& entity)
        {
            return GetComponent<TCmpA>(entity);
        }

        /// <summary>
        /// Unpacks (gets reference of) each component in the entity, and forwards it to a callback.
        /// </summary>
        /// <typeparam name="...TCmps">The set of components to get.</typeparam>
        /// <param name="entity">The entity to get components from.</param>
        /// <param name="callback">The callback to forward components.</param>
        template <typename ... TCmps>
        static void Unpack(const Entity& entity, typename meta::identity<ForEachCallback<TCmps...>>::type callback)
        {
            return callback(entity, UnpackImpl<TCmps>(entity)...);
        }

        /// <summary>
        /// Returns the component pool for a given type.
        /// If there is no pool available for that type then a new one is created.
        /// </summary>
        /// <typeparam name="TCmp">The component type.</typeparam>
        /// <returns>A pool reference casted to TCmp.</returns>
        template <typename TCmp>
        static Pool<TCmp>& GetPool()
        {
            const ComponentMask& cmpMask = ComponentId<TCmp>::Mask();
            Pool<TCmp>* pPool;

            if (GetCmpPoolMap().find(cmpMask) != GetCmpPoolMap().end())
            {
                pPool = static_cast<Pool<TCmp>*>(GetCmpPoolMap()[cmpMask]);
                return *pPool;
            }

            pPool = new Pool<TCmp>(TCmp(), ECS_POOL_SIZE);
            GetCmpPoolMap()[cmpMask] = pPool;
            return *pPool;
        }

    private:
        static Pool<Entity>& GetEntities()
        {
            static Pool<Entity> s_entities(Entity::Invalid(), ECS_POOL_SIZE);
            return s_entities;
        }

        static std::unordered_map<EntityId, ComponentMask>& GetCmpMaskMap()
        {
            static std::unordered_map<EntityId, ComponentMask> s_cmpMaskMap;
            return s_cmpMaskMap;
        }

        static std::unordered_map<EntityId, Pool<ComponentHandle>>& GetCmpHandles()
        {
            static std::unordered_map<EntityId, Pool<ComponentHandle>> s_cmpHandles;
            return s_cmpHandles;
        }

        static std::unordered_map<ComponentMask, IPool*>& GetCmpPoolMap()
        {
            static std::unordered_map<ComponentMask, IPool*> s_cmpPoolMap;
            return s_cmpPoolMap;
        }
    };

    /// <summary>
    /// Implementation of Entity::IsValid
    /// </summary>
    inline bool Entity::IsValid() const
    {
        return EntityManager::IsValid(*this);
    }

    /// <summary>
    /// Implementation of Entity::HasComponent
    /// </summary>
    template <typename TCmp>
    inline bool Entity::HasComponent() const
    {
        return EntityManager::HasComponent<TCmp>(*this);
    }

    /// <summary>
    /// Implementation of Entity::AddComponent
    /// </summary>
    template <typename TCmp>
    inline ComponentRef<TCmp> Entity::AddComponent() const
    {
        EntityManager::AddComponent<TCmp>(*this);
        return ComponentRef<TCmp>(*this);
    }

    /// <summary>
    /// Implementation of Entity::GetComponent
    /// </summary>
    template <typename TCmp>
    inline ComponentRef<TCmp> Entity::GetComponent() const
    {
        return ComponentRef<TCmp>(*this);
    }

    /// <summary>
    /// Implementation of Entity::RemoveComponent
    /// </summary>
    template <typename TCmp>
    inline void Entity::RemoveComponent() const
    {
        EntityManager::RemoveComponent<TCmp>(*this);
    }

    /// <summary>
    /// Implementation of Entity::Destroy
    /// </summary>
    inline void Entity::Destroy()
    {
        EntityManager::Destroy(*this);
    }

    /// <summary>
    /// Implementation of Entity::GetComponentMask
    /// </summary>
    inline ComponentMask Entity::GetComponentMask()
    {
        return EntityManager::GetComponentMask(*this);
    }

    template<typename ... TCmps>
    inline bool Entity::HasComponents()
    {
        auto mask = EntityManager::GetComponentMask<TCmps...>();
        return HasMask(GetComponentMask(), mask);
    }

    /// <summary>
    /// Implementation of Entity::GetComponentPtr
    /// </summary>
    template <typename TCmp>
    inline TCmp* Entity::GetComponentPtr() const
    {
        return &EntityManager::GetComponent<TCmp>(*this);
    }

    class System
    {
    private:
        friend class SystemManager;

        virtual void Initialize() = 0;
        virtual void Update() = 0;
        virtual void Render() = 0;
        virtual void Clean() = 0;
    };

    class SystemManager : NoCopy
    {
    public:
        static void Initialize()
        {
            for (auto& sys : GetSystems())
            {
                sys->Initialize();
            }
        }

        static void Update()
        {
            for (auto& sys : GetSystems())
            {
                sys->Update();
            }
        }

        static void Render()
        {
            for (auto& sys : GetSystems())
            {
                sys->Render();
            }
        }

        static void Shutdown()
        {
            for (auto& sys : GetSystems())
            {
                sys->Clean();
            }
        }

        template <typename TSys, typename... TArgs>
        static void AddSystem(TArgs&&... args)
        {
            auto sys = new TSys(std::forward<TArgs>(args)...);
            GetSystems().emplace_back(sys);
            GetSystemsMap().insert(std::make_pair(Type<TSys>::Id(), sys));
        }

        template <typename TSys>
        static TSys& GetSystem()
        {
            std::size_t id = Type<TSys>::Id();
            ASSERT(GetSystemsMap().find(id) != GetSystemsMap().end());

            return *static_cast<TSys*>(GetSystemsMap()[id]);
        }

        template <typename TSys>
        static void RemoveSystem()
        {
            // TODO
        }

    private:
        static std::vector<System*>& GetSystems()
        {
            static std::vector<System*> s_systems;
            return s_systems;
        }

        static std::unordered_map<std::size_t, System*>& GetSystemsMap()
        {
            static std::unordered_map<std::size_t, System*> s_systemsMap;
            return s_systemsMap;
        }
    };
}