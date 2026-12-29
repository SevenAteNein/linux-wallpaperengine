#include "ScriptableObjectAdapter.h"

#include <cstring>
#include <utility>

#include "WallpaperEngine/Data/Utils/ScopeGuard.h"
#include "WallpaperEngine/Render/Objects/CImage.h"
#include "WallpaperEngine/Render/Objects/CSound.h"
#include "WallpaperEngine/Render/Wallpapers/CScene.h"
#include "WallpaperEngine/Scripting/ScriptEngine.h"
#include "WallpaperEngine/Scripting/ScriptableObject.h"

using namespace WallpaperEngine::Data::Model;
using namespace WallpaperEngine::Data::Utils;
using namespace WallpaperEngine::Render::Objects;
using namespace WallpaperEngine::Scripting::Adapters;

#define SCRIPTABLE_OPAQUE_MAGIC 0xdeadbeef

// scripts can hold onto a layer that was destroyed already, so these only know the object's id
struct OpaqueScriptableObjectAdapter {
    unsigned int magic;
    ScriptableObjectAdapter& adapter;
    int id;
};

static OpaqueScriptableObjectAdapter* get_container (JSValueConst value) {
    JSClassID classId = 0;

    auto* container = static_cast<OpaqueScriptableObjectAdapter*> (JS_GetAnyOpaque (value, &classId));

    if (container == nullptr || classId == 0 || container->magic != SCRIPTABLE_OPAQUE_MAGIC) {
	return nullptr;
    }

    return container;
}

static WallpaperEngine::Render::CObject* get_object (const ScriptEngine& engine, int id) {
    // objects are owned by the scene as non-const
    return const_cast<WallpaperEngine::Render::CObject*> (engine.getScene ().getObject (id));
}

template <typename T> static T* get_object_as (const ScriptEngine& engine, int id) {
    return dynamic_cast<T*> (get_object (engine, id));
}

int ScriptableObjectAdapter::getObjectId (JSContext* ctx, JSValueConst value) const {
    if (!JS_IsObject (value) || JS_GetOpaque (value, this->m_classId) == nullptr) {
	return -1;
    }

    return static_cast<OpaqueScriptableObjectAdapter*> (JS_GetOpaque (value, this->m_classId))->id;
}

JSValue scriptableobject_property_get (JSContext* ctx, JSValueConst obj_val, JSAtom atom, JSValueConst receiver) {
    const auto* container = get_container (obj_val);

    if (container == nullptr) {
	return JS_UNDEFINED;
    }

    const char* name = JS_AtomToCString (ctx, atom);

    if (name == nullptr) {
	return JS_EXCEPTION;
    }

    ScopeGuard guard ([=] { JS_FreeCString (ctx, name); });

    const auto& engine = container->adapter.getEngine ();
    auto* object = get_object (engine, container->id);

    if (auto* scriptable = dynamic_cast<ScriptableObject*> (object); scriptable != nullptr) {
	if (const auto it = scriptable->getProperties ().find (name); it != scriptable->getProperties ().end ()) {
	    // layers can go away while the script holds onto the vector, so hand out a copy
	    return engine.dynamicToJs (it->second.value, true);
	}
	if (strcmp (name, "name") == 0) {
	    return JS_NewString (ctx, object->getObject ().name.c_str ());
	}
	if (const auto* image = dynamic_cast<CImage*> (object); image != nullptr && strcmp (name, "size") == 0) {
	    DynamicValue size (image->getSize ());

	    return engine.dynamicToJs (size, true);
	}
    }

    // anything the script stored in the layer by itself
    JSPropertyDescriptor descriptor;

    if (JS_GetOwnProperty (ctx, &descriptor, obj_val, atom) > 0) {
	JS_FreeValue (ctx, descriptor.getter);
	JS_FreeValue (ctx, descriptor.setter);

	return descriptor.value;
    }

    JSValue prototype = JS_GetPrototype (ctx, obj_val);
    JSValue result = JS_GetProperty (ctx, prototype, atom);

    JS_FreeValue (ctx, prototype);

    return result;
}

int scriptableobject_property_set (
    JSContext* ctx, JSValueConst obj_val, JSAtom atom, JSValueConst val, JSValueConst receiver, int flags
) {
    const auto* container = get_container (obj_val);

    if (container == nullptr) {
	return 0;
    }

    const char* name = JS_AtomToCString (ctx, atom);

    if (name == nullptr) {
	return -1;
    }

    ScopeGuard guard ([=] { JS_FreeCString (ctx, name); });

    const auto& engine = container->adapter.getEngine ();

    if (auto* object = get_object_as<ScriptableObject> (engine, container->id); object != nullptr) {
	if (const auto it = object->getProperties ().find (name); it != object->getProperties ().end ()) {
	    ScriptEngine::jsToDynamic (ctx, val, it->second.value);

	    return 1;
	}
    }

    return JS_DefinePropertyValue (ctx, obj_val, atom, JS_DupValue (ctx, val), JS_PROP_C_W_E);
}

enum AnimationMethod {
    Animation_Play = 0,
    Animation_Pause = 1,
    Animation_Stop = 2,
    Animation_IsPlaying = 3,
    Animation_GetFrame = 4,
    Animation_SetFrame = 5,
    Animation_GetRate = 6,
    Animation_SetRate = 7,
};

JSValue texture_animation_call (
    JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv, int magic, JSValueConst* func_data
) {
    int id = 0;

    JS_ToInt32 (ctx, &id, func_data[0]);

    const auto* engine = static_cast<ScriptEngine*> (JS_GetContextOpaque (ctx));
    auto* renderable = get_object_as<CRenderable> (*engine, id);

    if (renderable == nullptr) {
	return JS_UNDEFINED;
    }

    switch (magic) {
	case Animation_Play:
	    renderable->playAnimation ();
	    break;
	case Animation_Pause:
	    renderable->pauseAnimation ();
	    break;
	case Animation_Stop:
	    renderable->pauseAnimation ();
	    renderable->setAnimationFrame (0);
	    break;
	case Animation_IsPlaying:
	    return JS_NewBool (ctx, renderable->isAnimationPlaying ());
	case Animation_GetFrame:
	    return JS_NewInt32 (ctx, renderable->getAnimationFrame ());
	case Animation_SetFrame:
	    if (int frame = 0; argc > 0 && JS_ToInt32 (ctx, &frame, argv[0]) == 0) {
		renderable->setAnimationFrame (frame);
	    }
	    break;
	case Animation_GetRate:
	    return JS_NewFloat64 (ctx, renderable->getAnimationRate ());
	case Animation_SetRate:
	    if (double rate = 0.0; argc > 0 && JS_ToFloat64 (ctx, &rate, argv[0]) == 0) {
		renderable->setAnimationRate (rate);
	    }
	    break;
	default:
	    break;
    }

    return JS_UNDEFINED;
}

JSValue scriptableobject_get_texture_animation (JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv) {
    const auto* container = get_container (this_val);

    if (container == nullptr) {
	return JS_NULL;
    }

    const auto* renderable = get_object_as<CRenderable> (container->adapter.getEngine (), container->id);

    if (renderable == nullptr || renderable->getTexture () == nullptr || !renderable->getTexture ()->isAnimated ()) {
	return JS_NULL;
    }

    JSValue data[] = { JS_NewInt32 (ctx, container->id) };
    JSValue result = JS_NewObject (ctx);
    const auto method = [&] (int length, int magic) {
	return JS_NewCFunctionData (ctx, texture_animation_call, length, magic, 1, data);
    };

    JS_SetPropertyStr (ctx, result, "play", method (0, Animation_Play));
    JS_SetPropertyStr (ctx, result, "pause", method (0, Animation_Pause));
    JS_SetPropertyStr (ctx, result, "stop", method (0, Animation_Stop));
    JS_SetPropertyStr (ctx, result, "isPlaying", method (0, Animation_IsPlaying));
    JS_SetPropertyStr (ctx, result, "getFrame", method (0, Animation_GetFrame));
    JS_SetPropertyStr (ctx, result, "setFrame", method (1, Animation_SetFrame));
    JS_SetPropertyStr (
	ctx, result, "frameCount", JS_NewInt32 (ctx, static_cast<int> (renderable->getTexture ()->getFrames ().size ()))
    );
    JS_SetPropertyStr (ctx, result, "duration", JS_NewFloat64 (ctx, renderable->getAnimationTime ()));

    JSAtom rate = JS_NewAtom (ctx, "rate");
    JS_DefinePropertyGetSet (
	ctx, result, rate, method (0, Animation_GetRate), method (1, Animation_SetRate), JS_PROP_ENUMERABLE
    );
    JS_FreeAtom (ctx, rate);

    return result;
}

JSValue effect_set_material_property (
    JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv, int magic, JSValueConst* func_data
) {
    if (argc < 2) {
	return JS_UNDEFINED;
    }

    int id = 0;
    int index = 0;

    JS_ToInt32 (ctx, &id, func_data[0]);
    JS_ToInt32 (ctx, &index, func_data[1]);

    const auto* engine = static_cast<ScriptEngine*> (JS_GetContextOpaque (ctx));
    const auto* image = get_object_as<CImage> (*engine, id);
    const char* name = JS_ToCString (ctx, argv[0]);

    if (image == nullptr || name == nullptr) {
	JS_FreeCString (ctx, name);
	return JS_UNDEFINED;
    }

    ScopeGuard guard ([=] { JS_FreeCString (ctx, name); });

    // the passes point directly to these values, so there's no need to notify anything
    const auto update = [&] (const auto& constants) {
	const auto it = constants.find (name);

	if (it == constants.end ()) {
	    return false;
	}

	ScriptEngine::jsToDynamic (ctx, argv[1], *it->second->value);

	return true;
    };

    const auto& effect = image->getImage ().effects.at (index);
    bool found = false;

    for (const auto& override : effect->passOverrides) {
	found |= update (override->constants);
    }

    if (found) {
	return JS_UNDEFINED;
    }

    for (const auto& effectPass : effect->effect->passes) {
	if (effectPass->material.has_value ()) {
	    for (const auto& pass : effectPass->material.value ()->passes) {
		update (pass->constants);
	    }
	}
    }

    return JS_UNDEFINED;
}

JSValue scriptableobject_get_effect (JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv) {
    const auto* container = get_container (this_val);

    if (container == nullptr || argc < 1) {
	return JS_UNDEFINED;
    }

    const auto* image = get_object_as<CImage> (container->adapter.getEngine (), container->id);

    if (image == nullptr) {
	return JS_UNDEFINED;
    }

    const auto& effects = image->getImage ().effects;
    int index = -1;

    if (JS_IsNumber (argv[0])) {
	JS_ToInt32 (ctx, &index, argv[0]);
    } else if (const char* name = JS_ToCString (ctx, argv[0]); name != nullptr) {
	for (size_t i = 0; i < effects.size () && index == -1; i++) {
	    if (effects[i]->name == name) {
		index = static_cast<int> (i);
	    }
	}

	JS_FreeCString (ctx, name);
    }

    if (index < 0 || index >= static_cast<int> (effects.size ())) {
	return JS_UNDEFINED;
    }

    JSValue data[] = { JS_NewInt32 (ctx, container->id), JS_NewInt32 (ctx, index) };
    JSValue result = JS_NewObject (ctx);

    JS_SetPropertyStr (ctx, result, "name", JS_NewString (ctx, effects[index]->name.c_str ()));
    JS_SetPropertyStr (
	ctx, result, "setMaterialProperty", JS_NewCFunctionData (ctx, effect_set_material_property, 2, 0, 2, data)
    );

    return result;
}

JSValue scriptableobject_get_children (JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv) {
    const auto* container = get_container (this_val);
    JSValue result = JS_NewArray (ctx);

    if (container == nullptr) {
	return result;
    }

    uint32_t index = 0;

    for (auto* object : container->adapter.getEngine ().getScene ().getObjectsByRenderOrder ()) {
	if (object->getObject ().parent != container->id) {
	    continue;
	}

	if (auto* child = dynamic_cast<ScriptableObject*> (object); child != nullptr) {
	    JS_SetPropertyUint32 (ctx, result, index++, container->adapter.instantiate (*child));
	}
    }

    return result;
}

enum SoundMethod { Sound_Play = 0, Sound_Stop = 1, Sound_IsPlaying = 2, Sound_Pause = 3 };

JSValue scriptableobject_sound_call (JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv, int magic) {
    const auto* container = get_container (this_val);

    if (container == nullptr) {
	return JS_UNDEFINED;
    }

    auto* sound = get_object_as<CSound> (container->adapter.getEngine (), container->id);

    if (magic == Sound_IsPlaying) {
	return JS_NewBool (ctx, sound != nullptr && sound->isPlaying ());
    }

    if (sound == nullptr) {
	return JS_UNDEFINED;
    }

    try {
	switch (magic) {
	    case Sound_Play:
		sound->play ();
		break;
	    case Sound_Pause:
		sound->pause ();
		break;
	    default:
		sound->stop ();
		break;
	}
    } catch (const std::exception& e) {
	sLog.error ("Cannot play sound ", sound->getObject ().name, ": ", e.what ());
    }

    return JS_UNDEFINED;
}

void scriptableobject_finalizer (JSRuntime* rt, JSValueConst val) { delete get_container (val); }

ScriptableObjectAdapter::ScriptableObjectAdapter (ScriptEngine& engine, std::string name) :
    ObjectAdapter (engine),
    m_exoticMethods ({ .get_property = scriptableobject_property_get, .set_property = scriptableobject_property_set }),
    m_name (std::move (name)) {
    this->registerType (
	{
	    .class_name = m_name.c_str (),
	    .finalizer = scriptableobject_finalizer,
	    .exotic = &m_exoticMethods,
	}
    );

    JSContext* ctx = engine.getContext ();
    JSValue prototype = JS_NewObject (ctx);

    JS_SetPropertyStr (
	ctx, prototype, "getTextureAnimation",
	JS_NewCFunction (ctx, scriptableobject_get_texture_animation, "getTextureAnimation", 0)
    );
    JS_SetPropertyStr (
	ctx, prototype, "getChildren", JS_NewCFunction (ctx, scriptableobject_get_children, "getChildren", 0)
    );
    JS_SetPropertyStr (ctx, prototype, "getEffect", JS_NewCFunction (ctx, scriptableobject_get_effect, "getEffect", 1));
    JS_SetPropertyStr (
	ctx, prototype, "play",
	JS_NewCFunctionMagic (ctx, scriptableobject_sound_call, "play", 0, JS_CFUNC_generic_magic, Sound_Play)
    );
    JS_SetPropertyStr (
	ctx, prototype, "pause",
	JS_NewCFunctionMagic (ctx, scriptableobject_sound_call, "pause", 0, JS_CFUNC_generic_magic, Sound_Pause)
    );
    JS_SetPropertyStr (
	ctx, prototype, "stop",
	JS_NewCFunctionMagic (ctx, scriptableobject_sound_call, "stop", 0, JS_CFUNC_generic_magic, Sound_Stop)
    );
    JS_SetPropertyStr (
	ctx, prototype, "isPlaying",
	JS_NewCFunctionMagic (ctx, scriptableobject_sound_call, "isPlaying", 0, JS_CFUNC_generic_magic, Sound_IsPlaying)
    );
    // takes ownership of the prototype
    JS_SetClassProto (ctx, this->m_classId, prototype);
}

JSValue ScriptableObjectAdapter::instantiate (ScriptableObject& object) {
    JSValue result = this->ObjectAdapter::instantiate (object);
    JS_SetOpaque (
	result,
	new OpaqueScriptableObjectAdapter { .magic = SCRIPTABLE_OPAQUE_MAGIC, .adapter = *this, .id = object.getId () }
    );

    return result;
}

JSValue ScriptableObjectAdapter::instantiate (DynamicValue& value) {
    throw std::runtime_error ("Cannot create a ScriptableObject instance from a DynamicValue");
}
