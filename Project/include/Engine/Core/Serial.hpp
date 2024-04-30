#pragma once

#include <cereal/cereal.hpp>
#include <cereal/access.hpp>

// TODO: This needs to completely wrap cereal, ideally we find a more flexible API that what cereal's templated stuff provides.

template <typename T>
class Serial;

#define DECLARE_SERIAL(Class)\
namespace cereal\
{\
	template <class Archive>\
	void save(Archive& ar, const Class& data)\
	{\
		Serial<Class>::Save(ar, data);\
	}\
	template<class Archive>\
	void load(Archive& ar, Class& data)\
	{\
		Serial<Class>::Load(ar, data);\
	}\
}