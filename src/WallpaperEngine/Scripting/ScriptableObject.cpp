#include "ScriptableObject.h"

#include "ScriptEngine.h"
#include "WallpaperEngine/Data/Model/DynamicValue.h"
#include "WallpaperEngine/Data/Model/Object.h"
#include "WallpaperEngine/Data/Model/UserSetting.h"
#include "WallpaperEngine/Data/Utils/ScopeGuard.h"

#include <ranges>

using namespace WallpaperEngine::Render;
using namespace WallpaperEngine::Scripting;

ScriptableObject::ScriptableObject (Wallpapers::CScene& scene, const Object& object) : CObject (scene, object) {
    // some objects read their own copy of the common values, make them follow what scripts change
    if (object.is<Image> ()) {
	const auto* image = object.as<Image> ();
	image->scale->value->connect (object.groupScale->value.get ());
	image->angles->value->connect (object.groupAngles->value.get ());
	image->visible->value->connect (object.groupVisible->value.get ());
    } else if (object.is<Text> ()) {
	const auto* text = object.as<Text> ();
	text->scale->value->connect (object.groupScale->value.get ());
	text->visible->value->connect (object.groupVisible->value.get ());
    } else if (object.is<Particle> ()) {
	const auto* particle = object.as<Particle> ();
	particle->scale->value->connect (object.groupScale->value.get ());
	particle->angles->value->connect (object.groupAngles->value.get ());
	particle->visible->value->connect (object.groupVisible->value.get ());
    }

    // register common dynamic values
    this->registerProperty ("origin", *object.origin->value);
    this->registerProperty ("scale", *object.groupScale->value);
    this->registerProperty ("angles", *object.groupAngles->value);
    this->registerProperty ("visible", *object.groupVisible->value);
}

DynamicValue& ScriptableObject::getProperty (const std::string& name) {
    const auto it = this->m_properties.find (name);

    if (it == this->m_properties.end ()) {
	sLog.exception ("Property '" + name + "' not found on object '" + this->getObject ().name + "'");
    }

    return it->second.value;
}

const std::map<std::string, ScriptableObject::PropertyEntry>& ScriptableObject::getProperties () const {
    return this->m_properties;
}

void ScriptableObject::registerProperty (const std::string& name, DynamicValue& value) {
    auto inserted = this->m_properties.emplace (
	name, PropertyEntry { .key = name + "_" + std::to_string (this->getId ()), .value = value }
    );

    if (!inserted.second) {
	return;
    }

    this->getScene ().getScriptEngine ().queueScript (inserted.first->second.key, inserted.first->second.value, *this);
}
