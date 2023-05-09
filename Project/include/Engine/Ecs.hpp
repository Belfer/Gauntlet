#pragma once

#pragma once

#include "Engine/Guard.hpp"
#include "Engine/Time.hpp"
#include "Engine/Meta.hpp"

#include <bitset>
#include <functional>
#include <vector>
#include <unordered_map>
#include <memory>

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

        virtual bool IsValid(std::size_t idx) const = 0;
        virtual std::size_t GetValidIndex() = 0;
        virtual std::size_t GetSize() const = 0;
        virtual void Remove(std::size_t idx) = 0;
        virtual void Clear() = 0;
    };

    // TODO: Add custom iterator to iterate over only valid slots
    template <typename TData>
    class Pool : public IPool
    {
    public:
        Pool(TData initializer, std::size_t size = 1)
            : m_initializer(initializer)
        {
            m_valid.resize(size);
            m_data.resize(size);
        }
        virtual ~Pool() {}

        virtual inline bool IsValid(std::size_t idx) const override
        {
            return m_valid[idx];
        }

        virtual inline std::size_t GetValidIndex() override
        {
            for (std::size_t idx = 0; idx < GetSize(); ++idx)
            {
                if (!m_valid[idx])
                    return idx;
            }

            Resize((GetSize() + 1) * 2);
            return GetValidIndex();
        }

        virtual inline std::size_t GetSize() const override
        {
            return m_data.size();
        }

        virtual inline void Remove(std::size_t idx) override
        {
            ASSERT(idx < GetSize(), "Index out of bounds!");
            ASSERT(IsValid(idx), "Index is invalid!");

            //m_valid[idx] = false;

            // Reset memory
            TData& data = m_data[idx];
            data.~TData();
            new(&data) TData(m_initializer);
        }

        virtual inline void Clear() override
        {
            for (std::size_t i = 0; i < GetSize(); ++i)
            {
                if (IsValid(i))
                    Remove(i);
            }
        }

        inline bool IsValid(const TData& data) const
        {
            auto it = std::find(m_data.begin(), m_data.end(), data);
            if (it != m_data.end())
            {
                std::size_t idx = it - m_data.begin();
                return IsValid(idx);
            }

            return false;
        }

        inline TData& GetValidData()
        {
            std::size_t idx = GetValidIndex();
            //m_valid[idx] = true;

            return Get(idx);
        }

        inline TData& Set(std::size_t idx)
        {
            ASSERT(idx < GetSize(), "Index out of bounds!");
            ASSERT(!IsValid(idx), "Setting data to valid index!");

            //m_valid[idx] = true;
            return m_data[idx];
        }

        inline void Set(const TData& data)
        {
            std::size_t idx = GetValidIndex();
            Set(idx, data);
        }

        inline void Set(std::size_t idx, const TData& data)
        {
            ASSERT(idx < GetSize(), "Index out of bounds!");
            ASSERT(!IsValid(idx), "Setting data to valid index!");

            //m_valid[idx] = true;
            m_data[idx] = data;
        }

        TData& Get(std::size_t idx)
        {
            ASSERT(idx < GetSize(), "Index out of bounds!");
            ASSERT(IsValid(idx), "Index is invalid!");

            return m_data[idx];
        }

        const TData& Get(std::size_t idx) const
        {
            ASSERT(idx < GetSize(), "Index out of bounds!");
            ASSERT(IsValid(idx), "Index is invalid!");

            return m_data[idx];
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

        inline TData& operator[](std::size_t idx)
        {
            return Get(idx);
        }

        inline const TData& operator[](std::size_t idx) const
        {
            return Get[idx];
        }

    private:
        inline void Resize(std::size_t size)
        {
            m_valid.resize((m_valid.size() + 1) * 2, false);
            m_data.resize((m_data.size() + 1) * 2, m_initializer);
        }

        TData m_initializer;
        std::vector<bool> m_valid;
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

    struct Receiver
    {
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

        EventBus() {}

        ~EventBus()
        {
            // TODO, clean memory
        }

        template <typename TEvent, typename TReceiver>
        void Subscribe(TReceiver& receiver)
        {
            if (receiver.m_sigHandles.size() == 0)
            {
                receiver.m_clearSigFn = std::bind(&EventBus::ClearSignals, this, std::placeholders::_1);
            }

            void (TReceiver:: * receive)(const TEvent&) = &TReceiver::Receive;
            auto signal = new Signal<TEvent>(std::bind(receive, &receiver, std::placeholders::_1));

            auto& sigSlots = GetSlotsFor(Signal<TEvent>::Id());
            sigSlots.second[sigSlots.first] = SigSPtr(signal);

            receiver.m_sigHandles.emplace_back(std::make_pair(Signal<TEvent>::Id(), sigSlots.first));

            sigSlots.first++;
        }

        template <typename TEvent, typename TReceiver>
        void Unsubscribe(TReceiver& receiver)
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
        void Broadcast(TArgs&&... args)
        {
            Broadcast(TEvent(std::forward<TArgs>(args)...));
        }

        template <typename TEvent>
        void Broadcast(const TEvent& event)
        {
            auto& sigSlots = GetSlotsFor(Signal<TEvent>::Id());
            for (auto sig : sigSlots.second)
            {
                (*sig.second)(static_cast<const void*>(&event));
            }
        }

    private:
        using SigSlots = std::unordered_map<SignalId, SigSPtr>;

        std::pair<SignalId, SigSlots>& GetSlotsFor(SignalId eId)
        {
            if (eId >= m_bus.size())
            {
                m_bus.resize(eId + 1);
            }
            return m_bus[eId];
        }

        void ClearSignals(std::vector<SigHandle>& sigHandles)
        {
            for (auto handle : sigHandles)
            {
                auto& sigSlots = GetSlotsFor(handle.first);
                sigSlots.second.erase(handle.second);
            }
        }

        std::vector<std::pair<SignalId, SigSlots>> m_bus;
    };

    using EntityId = std::size_t;
    constexpr EntityId INVALID_ENTITY_ID = -1;

    struct Entity;

    struct IComponentRef;

    template <typename TCmp>
    struct ComponentRef;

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
    struct Entity
    {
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

    private:
        friend class EntityManager;
        friend struct IComponentRef;

        template <typename TCmp>
        inline TCmp* GetComponentPtr() const;

        EntityId m_id = -1;
        class EntityManager* m_pEntityMgr = nullptr;
    };

    struct IComponentRef
    {
    protected:
        template <typename TCmp>
        inline TCmp* GetCmpPtr(const Entity& entity) const { return entity.GetComponentPtr<TCmp>(); }
    };

    template <typename TCmp>
    struct ComponentRef : IComponentRef
    {
        inline TCmp* Get() const
        {
            if (!m_entity.IsValid() || !m_entity.HasComponent<TCmp>())
                return nullptr;

            return GetCmpPtr<TCmp>(m_entity);
        }

        inline TCmp* operator->() const { return Get(); }

        inline void Remove() const { m_entity.RemoveComponent<TCmp>(); }

    private:
        friend struct Entity;
        friend class EntityManager;

        ComponentRef(const Entity& entity)
            : m_entity(entity)
        {}

        Entity m_entity;
    };

    struct IComponentId
    {
        static EntityId NextId()
        {
            static EntityId s_nextCmpId = 0;
            return s_nextCmpId++;
        }
    };

    template <typename TCmp>
    struct ComponentId : public IComponentId
    {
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
        cmpMask |= Ecs::ComponentId<TCmp>::Mask();
    }

    template <typename TCmpA, typename TCmpB, typename ... TCmps>
    static constexpr void SetComponentMask(ComponentMask& cmpMask)
    {
        cmpMask |= Ecs::ComponentId<TCmpA>::Mask();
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
        EntityManager(EventBus& eventBus)
            : m_eventBus(eventBus)
            , m_entities(Entity::Invalid(), ECS_POOL_SIZE)
        {
            // Reserve the default number of entities for each registries
            m_cmpMaskMap.reserve(ECS_POOL_SIZE);
            m_cmpHandles.reserve(ECS_POOL_SIZE);

            // Reserve the max number of components for each pool entry
            m_cmpPoolMap.reserve(ECS_MAX_COMPONENTS);
        }

        /// <summary>
        /// Creates a new entity with valid ID.
        /// </summary>
        /// <returns>New valid entity.</returns>
        Entity CreateEntity()
        {
            static EntityId s_nextEntityId = 0;

            // Setup entity
            Entity& entity = m_entities.GetValidData();
            entity.m_pEntityMgr = this;

            if (entity.m_id == -1)
                entity.m_id = s_nextEntityId++;

            // Update registries
            if (m_cmpMaskMap.find(entity.GetId()) == m_cmpMaskMap.end())
                m_cmpMaskMap.insert(std::make_pair(entity.GetId(), ComponentMask()));

            if (m_cmpHandles.find(entity.GetId()) == m_cmpHandles.end())
                m_cmpHandles.insert(std::make_pair(entity.GetId(), Pool<ComponentHandle>(ComponentHandle(), ECS_MAX_COMPONENTS)));

            // Broadcast event
            m_eventBus.Broadcast<EntityCreatedEv>(entity);
            return entity;
        }

        /// <summary>
        /// Destroys all entities.
        /// </summary>
        void DestroyAll()
        {
            for (std::size_t i = 0; i < m_entities.GetSize(); i++)
            {
                if (!m_entities.IsValid(i))
                    continue;

                Destroy(m_entities.Get(i));
            }
        }

        using ForAllCallback = std::function<void(const Entity& e)>;

        template <typename ... TCmps>
        using ForEachCallback = std::function<void(const Entity& e, TCmps& ...cmps)>;

        /// <summary>
        /// Iterates through all valid entities and invokes a callback for each one.
        /// </summary>
        /// <param name="callback">Callback to invoke.</param>
        inline void ForAll(const ForAllCallback& callback)
        {
            for (std::size_t i = 0; i < m_entities.GetSize(); i++)
            {
                if (!m_entities.IsValid(i))
                    continue;

                auto& entity = m_entities.Get(i);
                callback(entity);
            }
        }

        /// <summary>
        /// Iterates through all entities with given component and invokes a callback for each one.
        /// </summary>
        /// <typeparam name="...TCmps">Components to check for.</typeparam>
        /// <param name="callback">Callback to invoke.</param>
        template <typename ... TCmps>
        inline void ForEach(typename meta::identity_t<ForEachCallback<TCmps...>> callback)
        {
            const ComponentMask& cmpMask = GetComponentMask<TCmps...>();
            for (std::size_t i = 0; i < m_entities.GetSize(); i++)
            {
                if (!m_entities.IsValid(i))
                    continue;

                auto& entity = m_entities.Get(i);
                if (Ecs::HasMask(GetComponentMask(entity), cmpMask))
                    Unpack<TCmps...>(entity, callback);
            }
        }

    private:
        friend struct Entity;

        /// <summary>
        /// Check whether a given entity is valid.
        /// </summary>
        /// <param name="entity">Entity to check.</param>
        /// <returns>True if entity is valid.</returns>
        inline bool IsValid(const Entity& entity) const
        {
            return m_entities.IsValid(entity);
        }

        /// <summary>
        /// Checks whether an entity has a given component.
        /// </summary>
        /// <typeparam name="TCmp">Component type.</typeparam>
        /// <param name="entity">Entity to check for component.</param>
        /// <returns>True if entity has component.</returns>
        template <typename TCmp>
        bool HasComponent(const Entity& entity) const
        {
            ASSERT(IsValid(entity));

            // Get component masks
            const ComponentMask& cmpMask = Ecs::ComponentId<TCmp>::Mask();
            const ComponentMask& entityCmpMask = GetComponentMask(entity);

            // True if its subset
            return Ecs::HasMask(entityCmpMask, cmpMask);
        }

        /// <summary>
        /// Adds a component to a given entity.
        /// </summary>
        /// <typeparam name="TCmp">Component type.</typeparam>
        /// <param name="entity">Entity to add component to.</param>
        /// <returns>A reference of the added component.</returns>
        template <typename TCmp>
        void AddComponent(const Entity& entity)
        {
            ASSERT(IsValid(entity));
            ASSERT(!HasComponent<TCmp>(entity));

            // Update entity component mask
            const ComponentMask& cmpMask = Ecs::ComponentId<TCmp>::Mask();
            ComponentMask& entityCmpMask = GetComponentMask(entity);
            entityCmpMask |= cmpMask;

            // Get available component index
            Pool<TCmp>& cmpPool = GetPool<TCmp>();
            std::size_t cmpIdx = cmpPool.GetValidIndex();
            TCmp& cmp = cmpPool.Set(cmpIdx);

            // Update component handle
            bool found = false;
            auto& cmpHandles = GetComponentHandles(entity);
            for (std::size_t i = 0; i < cmpHandles.GetSize(); i++)
            {
                if (!cmpHandles.IsValid(i))
                    continue;

                auto& cmpHandle = cmpHandles.Get(i);
                if (Ecs::HasMask(cmpHandle.mask, cmpMask))
                {
                    cmpHandle.idx = cmpIdx;
                    found = true;
                    break;
                }
            }

            // If component handle is not present we need to add it.
            if (!found)
            {
                auto& cmpHandle = cmpHandles.GetValidData();
                cmpHandle.mask = cmpMask;
                cmpHandle.idx = cmpIdx;
            }

            // Broadcast events
            m_eventBus.Broadcast<ComponentAddedEv<TCmp>>(entity, ComponentRef<TCmp>(entity));
            m_eventBus.Broadcast<AnyComponentAddedEv>(entity, cmpMask);
        }

        /// <summary>
        /// Return the component reference from the entity.
        /// </summary>
        /// <typeparam name="TCmp">Type of component.</typeparam>
        /// <param name="entity">Entity to get component from.</param>
        /// <returns>Component reference.</returns>
        template <typename TCmp>
        TCmp& GetComponent(const Entity& entity)
        {
            ASSERT(IsValid(entity));
            ASSERT(HasComponent<TCmp>(entity));

            // Get component masks
            const ComponentMask& cmpMask = Ecs::ComponentId<TCmp>::Mask();

            // Get component pool
            Pool<TCmp>& cmpPool = GetPool<TCmp>();

            // Get component
            auto& cmpHandles = GetComponentHandles(entity);
            for (std::size_t i = 0; i < cmpHandles.GetSize(); i++)
            {
                if (!cmpHandles.IsValid(i))
                    continue;

                auto& cmpHandle = cmpHandles.Get(i);
                if (Ecs::HasMask(cmpHandle.mask, cmpMask))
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
        void RemoveComponent(const Entity& entity)
        {
            ASSERT(IsValid(entity));
            ASSERT(HasComponent<TCmp>(entity));

            const ComponentMask& cmpMask = Ecs::ComponentId<TCmp>::Mask();

            // Broadcast component removed event
            m_eventBus.Broadcast<ComponentRemovedEv<TCmp>>(entity, ComponentRef<TCmp>(entity));
            m_eventBus.Broadcast<AnyComponentRemovedEv>(entity, cmpMask);

            // Update entity component mask
            ComponentMask& entityCmpMask = GetComponentMask(entity);
            entityCmpMask ^= cmpMask;

            // Get component pool
            Pool<TCmp>& cmpPool = GetPool<TCmp>();

            // Update registries
            auto& cmpHandles = GetComponentHandles(entity);
            for (std::size_t i = 0; i < cmpHandles.GetSize(); i++)
            {
                if (!cmpHandles.IsValid(i))
                    continue;

                auto& cmpHandle = cmpHandles.Get(i);
                if (Ecs::HasMask(cmpHandle.mask, cmpMask))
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
        void Destroy(Entity& entity)
        {
            ASSERT(IsValid(entity));

            ComponentMask& entityMask = GetComponentMask(entity);

            // Broadcast entity destroyed event
            m_eventBus.Broadcast<EntityDestroyedEv>(entity);
            m_eventBus.Broadcast<AnyComponentRemovedEv>(entity, entityMask);

            // Remove components
            auto& cmpHandles = GetComponentHandles(entity);
            for (std::size_t i = 0; i < cmpHandles.GetSize(); i++)
            {
                if (!cmpHandles.IsValid(i))
                    continue;

                auto& cmpHandle = cmpHandles.Get(i);
                m_cmpPoolMap[cmpHandle.mask]->Remove(cmpHandle.idx);

                cmpHandle.idx = -1;
                cmpHandle.mask.reset();
            }
            cmpHandles.Clear();

            // Update registries
            entityMask.reset();
            m_entities.Remove(entity);

            entity.m_pEntityMgr = nullptr;
            entity.m_id = -1;
        }

        /// <summary>
        /// Calculates the component mask for a give set of component types.
        /// </summary>
        /// <typeparam name="...TCmps">Set of component types.</typeparam>
        /// <returns>Component mask from component set.</returns>
        template <typename ... TCmps>
        inline static constexpr ComponentMask GetComponentMask()
        {
            ComponentMask cmpMask;
            Ecs::SetComponentMask<TCmps...>(cmpMask);
            return cmpMask;
        }

        /// <summary>
        /// Return the non-const reference to the entity component mask.
        /// </summary>
        /// <param name="entity">The entity to get mask.</param>
        /// <returns>Entity mask reference.</returns>
        inline ComponentMask& GetComponentMask(const Entity& entity)
        {
            ASSERT(IsValid(entity));
            auto it = m_cmpMaskMap.find(entity.GetId());
            ASSERT(it != m_cmpMaskMap.end());

            return it->second;
        }

        /// <summary>
        /// Return the const reference to the entity component mask.
        /// </summary>
        /// <param name="entity">The entity to get mask.</param>
        /// <returns>Entity mask const reference.</returns>
        inline const ComponentMask& GetComponentMask(const Entity& entity) const
        {
            ASSERT(IsValid(entity));
            auto it = m_cmpMaskMap.find(entity.GetId());
            ASSERT(it != m_cmpMaskMap.end());

            return it->second;
        }

        inline Pool<ComponentHandle>& GetComponentHandles(const Entity& entity)
        {
            ASSERT(IsValid(entity));
            auto it = m_cmpHandles.find(entity.GetId());
            ASSERT(it != m_cmpHandles.end());

            return it->second;
        }

        inline const Pool<ComponentHandle>& GetComponentHandles(const Entity& entity) const
        {
            ASSERT(IsValid(entity));
            auto it = m_cmpHandles.find(entity.GetId());
            ASSERT(it != m_cmpHandles.end());

            return it->second;
        }

        /// <summary>
        /// End of recursion unpack impl.
        /// </summary>
        template<typename TCmp>
        TCmp& UnpackImpl(const Entity& entity)
        {
            return GetComponent<TCmp>(entity);
        }

        /// <summary>
        /// Recursion unpack impl.
        /// </summary>
        template<typename TCmpA, typename TCmpB, typename ... TCmps>
        TCmpA& UnpackImpl(const Entity& entity)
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
        void Unpack(const Entity& entity, typename meta::identity_t<ForEachCallback<TCmps...>> callback)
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
        inline Pool<TCmp>& GetPool()
        {
            const ComponentMask& cmpMask = Ecs::ComponentId<TCmp>::Mask();
            Pool<TCmp>* pPool;

            if (m_cmpPoolMap.find(cmpMask) != m_cmpPoolMap.end())
            {
                pPool = static_cast<Pool<TCmp>*>(m_cmpPoolMap[cmpMask]);
                return *pPool;
            }

            pPool = new Pool<TCmp>(TCmp(), ECS_POOL_SIZE);
            m_cmpPoolMap[cmpMask] = pPool;
            return *pPool;
        }

    private:
        EventBus& m_eventBus;

        Pool<Entity> m_entities;
        std::unordered_map<EntityId, ComponentMask> m_cmpMaskMap;
        std::unordered_map<EntityId, Pool<ComponentHandle>> m_cmpHandles;

        std::unordered_map<ComponentMask, IPool*> m_cmpPoolMap;
    };

    /// <summary>
    /// Implementation of Entity::IsValid
    /// </summary>
    inline bool Entity::IsValid() const
    {
        return m_pEntityMgr != nullptr && m_pEntityMgr->IsValid(*this);
    }

    /// <summary>
    /// Implementation of Entity::HasComponent
    /// </summary>
    template <typename TCmp>
    inline bool Entity::HasComponent() const
    {
        ASSERT(m_pEntityMgr != nullptr);
        return m_pEntityMgr->HasComponent<TCmp>(*this);
    }

    /// <summary>
    /// Implementation of Entity::AddComponent
    /// </summary>
    template <typename TCmp>
    inline ComponentRef<TCmp> Entity::AddComponent() const
    {
        ASSERT(m_pEntityMgr != nullptr);
        m_pEntityMgr->AddComponent<TCmp>(*this);
        return ComponentRef<TCmp>(*this);
    }

    /// <summary>
    /// Implementation of Entity::GetComponent
    /// </summary>
    template <typename TCmp>
    inline ComponentRef<TCmp> Entity::GetComponent() const
    {
        ASSERT(m_pEntityMgr != nullptr);
        return ComponentRef<TCmp>(*this);
    }

    /// <summary>
    /// Implementation of Entity::RemoveComponent
    /// </summary>
    template <typename TCmp>
    inline void Entity::RemoveComponent() const
    {
        ASSERT(m_pEntityMgr != nullptr);
        m_pEntityMgr->RemoveComponent<TCmp>(*this);
    }

    /// <summary>
    /// Implementation of Entity::Destroy
    /// </summary>
    inline void Entity::Destroy()
    {
        ASSERT(m_pEntityMgr != nullptr);
        m_pEntityMgr->Destroy(*this);
    }

    /// <summary>
    /// Implementation of Entity::GetComponentMask
    /// </summary>
    inline ComponentMask Entity::GetComponentMask()
    {
        ASSERT(m_pEntityMgr != nullptr);
        m_pEntityMgr->GetComponentMask(*this);
    }

    template<typename ... TCmps>
    inline bool Entity::HasComponents()
    {
        ASSERT(m_pEntityMgr != nullptr);
        auto mask = m_pEntityMgr->GetComponentMask<TCmps...>();
        return Ecs::HasMask(GetComponentMask(), mask);
    }

    /// <summary>
    /// Implementation of Entity::GetComponentPtr
    /// </summary>
    template <typename TCmp>
    inline TCmp* Entity::GetComponentPtr() const
    {
        ASSERT(m_pEntityMgr != nullptr);
        return &m_pEntityMgr->GetComponent<TCmp>(*this);
    }

    class System
    {
    protected:
        inline EventBus& GetEventMgr() { return *m_pEventBus; }
        inline EntityManager& GetEntityMgr() { return *m_pEntityMgr; }

    private:
        friend class SystemMgr;

        virtual void Initialize() = 0;
        virtual void Update(const Time& deltaTime) = 0;
        virtual void Render() = 0;
        virtual void Clean() = 0;

        EventBus* m_pEventBus;
        EntityManager* m_pEntityMgr;
    };

    class SystemMgr : NoCopy
    {
    public:
        SystemMgr(EventBus& eventBus, EntityManager& entityMgr)
            : m_eventBus(eventBus)
            , m_entityMgr(entityMgr)
        {}

        template <typename TSys, typename... TArgs>
        void AddSystem(TArgs&&... args)
        {
            auto sys = new TSys(std::forward<TArgs>(args)...);
            m_systems.emplace_back(sys);
            m_systemMap.insert(std::make_pair(TypeId<TSys>::Id(), sys));

            sys->m_pEventBus = &m_eventBus;
            sys->m_pEntityMgr = &m_entityMgr;
        }

        template <typename TSys>
        TSys& GetSystem()
        {
            std::size_t id = TypeId<TSys>::Id();
            ASSERT(m_systemMap.find(id) != m_systemMap.end());

            return *static_cast<TSys*>(m_systemMap[id]);
        }

        template <typename TSys>
        void RemoveSystem()
        {
            // TODO
        }

        inline void Initialize()
        {
            for (auto& sys : m_systems)
            {
                sys->Initialize();
            }
        }

        inline void Update(const Time& deltaTime)
        {
            for (auto& sys : m_systems)
            {
                sys->Update(deltaTime);
            }
        }

        inline void Render()
        {
            for (auto& sys : m_systems)
            {
                sys->Render();
            }
        }

        inline void Clean()
        {
            for (auto& sys : m_systems)
            {
                sys->Clean();
            }
        }

    private:
        EventBus& m_eventBus;
        EntityManager& m_entityMgr;

        std::vector<System*> m_systems;
        std::unordered_map<std::size_t, System*> m_systemMap;
    };
}