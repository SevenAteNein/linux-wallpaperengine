#include "EngineObject.h"
#include "ScriptEngine.h"
#include "WallpaperEngine/Audio/AudioContext.h"
#include "WallpaperEngine/Data/Model/Project.h"
#include "WallpaperEngine/Data/Model/Property.h"
#include "WallpaperEngine/Logging/Log.h"
#include "WallpaperEngine/Render/Wallpapers/CScene.h"

#include <ranges>

using namespace WallpaperEngine::Scripting;

extern float g_Time;
extern float g_TimeLast;
extern float g_Daytime;

static uint32_t EngineInstanceId = 0;
std::map<uint32_t, EngineObject&> engineInstances;

JSValue engine_set_value (JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv) { return JS_EXCEPTION; }

JSValue engine_open_user_shortcut (JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv) {
    return JS_UNDEFINED;
}

JSValue engine_get_frametime (JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv) {
    return JS_NewFloat64 (ctx, g_Time - g_TimeLast);
}

JSValue engine_get_runtime (JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv) {
    return JS_NewFloat64 (ctx, g_Time);
}

JSValue engine_get_daytime (JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv) {
    return JS_NewFloat64 (ctx, g_Daytime);
}

JSValue engine_stop_interval (
    JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv, int magic, JSValueConst* func_data
) {
    const auto it = engineInstances.find (magic);

    if (it == engineInstances.end ()) {
	return JS_UNDEFINED;
    }

    int id = 0;

    JS_ToInt32 (ctx, &id, func_data[0]);

    it->second.clearInterval (id);

    return JS_UNDEFINED;
}

JSValue engine_stop_timeout (
    JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv, int magic, JSValueConst* func_data
) {
    const auto it = engineInstances.find (magic);

    if (it == engineInstances.end ()) {
	return JS_UNDEFINED;
    }

    int id = 0;

    JS_ToInt32 (ctx, &id, func_data[0]);

    it->second.clearTimeout (id);

    return JS_UNDEFINED;
}

JSValue engine_set_interval (JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv, int magic) {
    if (argc < 1) {
	return JS_EXCEPTION;
    }

    int delay = 0;

    if (argc > 1) {
	JS_ToInt32 (ctx, &delay, argv[1]);
    }

    JSValue function = argv[0];

    if (!JS_IsFunction (ctx, function)) {
	return JS_EXCEPTION;
    }

    const auto it = engineInstances.find (magic);

    if (it == engineInstances.end ()) {
	return JS_EXCEPTION;
    }

    int id = it->second.reserveNextIntervalId (function, delay);

    JSValue args[] = { JS_NewInt32 (ctx, id) };

    return JS_NewCFunctionData (ctx, engine_stop_interval, 0, magic, 1, args);
}

JSValue engine_set_timeout (JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv, int magic) {
    if (argc < 1) {
	return JS_EXCEPTION;
    }

    int delay = 0;

    if (argc > 1) {
	JS_ToInt32 (ctx, &delay, argv[1]);
    }

    JSValue function = argv[0];

    if (!JS_IsFunction (ctx, function)) {
	return JS_EXCEPTION;
    }

    const auto it = engineInstances.find (magic);

    if (it == engineInstances.end ()) {
	return JS_EXCEPTION;
    }

    int id = it->second.reserveNextTimeoutId (function, delay);

    JSValue args[] = { JS_NewInt32 (ctx, id) };

    return JS_NewCFunctionData (ctx, engine_stop_timeout, 0, magic, 1, args);
}

JSValue engine_register_asset (JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv) {
    // assets are loaded when a layer uses them, the path is all that's needed to identify them
    return argc < 1 ? JS_UNDEFINED : JS_DupValue (ctx, argv[0]);
}

JSValue engine_register_audio_buffers (JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv, int magic) {
    const auto it = engineInstances.find (magic);

    if (it == engineInstances.end ()) {
	return JS_UNDEFINED;
    }

    int resolution = 64;

    if (argc > 0) {
	JS_ToInt32 (ctx, &resolution, argv[0]);
    }

    return it->second.registerAudioBuffers (resolution);
}

JSValue engine_get_user_property (
    JSContext* ctx, JSValueConst this_val, int argc, JSValueConst* argv, int magic, JSValueConst* func_data
) {
    const auto it = engineInstances.find (magic);
    const char* name = JS_ToCString (ctx, func_data[0]);

    if (it == engineInstances.end () || name == nullptr) {
	JS_FreeCString (ctx, name);
	return JS_UNDEFINED;
    }

    const auto& properties = it->second.getScene ().getScene ().project.properties;
    const auto property = properties.find (name);

    JS_FreeCString (ctx, name);

    return property == properties.end () ? JS_UNDEFINED : it->second.getEngine ().dynamicToJs (*property->second, true);
}

EngineObject::EngineObject (ScriptEngine& engine, Render::Wallpapers::CScene& scene) :
    m_scene (scene), m_engine (engine), m_instanceId (++EngineInstanceId), m_classId (0) {
    this->m_definition = { .class_name = "IEngine" };
    JS_NewClassID (this->m_engine.getRuntime (), &this->m_classId);
    JS_NewClass (this->m_engine.getRuntime (), this->m_classId, &this->m_definition);
    this->m_instance = JS_NewObjectClass (this->m_engine.getContext (), this->m_classId);

    JS_DupValue (this->m_engine.getContext (), this->m_instance);

    // set properties
    JS_SetOpaque (this->m_instance, this);
    JS_DefinePropertyGetSet (
	this->m_engine.getContext (), this->m_instance, JS_NewAtom (this->m_engine.getContext (), "frametime"),
	JS_NewCFunction (this->m_engine.getContext (), engine_get_frametime, "get", 0),
	JS_NewCFunction (this->m_engine.getContext (), engine_set_value, "set", 1), JS_PROP_ENUMERABLE
    );
    JS_DefinePropertyGetSet (
	this->m_engine.getContext (), this->m_instance, JS_NewAtom (this->m_engine.getContext (), "runtime"),
	JS_NewCFunction (this->m_engine.getContext (), engine_get_runtime, "get", 0),
	JS_NewCFunction (this->m_engine.getContext (), engine_set_value, "set", 1), JS_PROP_ENUMERABLE
    );
    JS_DefinePropertyGetSet (
	this->m_engine.getContext (), this->m_instance, JS_NewAtom (this->m_engine.getContext (), "timeOfDay"),
	JS_NewCFunction (this->m_engine.getContext (), engine_get_daytime, "get", 0),
	JS_NewCFunction (this->m_engine.getContext (), engine_set_value, "set", 1), JS_PROP_ENUMERABLE
    );
    JS_DefinePropertyValueStr (
	this->m_engine.getContext (), this->m_instance, "AUDIO_RESOLUTION_16",
	JS_NewInt32 (this->m_engine.getContext (), 16), JS_PROP_ENUMERABLE
    );
    JS_DefinePropertyValueStr (
	this->m_engine.getContext (), this->m_instance, "AUDIO_RESOLUTION_32",
	JS_NewInt32 (this->m_engine.getContext (), 32), JS_PROP_ENUMERABLE
    );
    JS_DefinePropertyValueStr (
	this->m_engine.getContext (), this->m_instance, "AUDIO_RESOLUTION_64",
	JS_NewInt32 (this->m_engine.getContext (), 64), JS_PROP_ENUMERABLE
    );
    JS_DefinePropertyValueStr (
	this->m_engine.getContext (), this->m_instance, "setInterval",
	JS_NewCFunctionMagic (
	    this->m_engine.getContext (), engine_set_interval, "setInterval", 2, JS_CFUNC_generic_magic,
	    this->m_instanceId
	),
	JS_PROP_ENUMERABLE
    );
    JS_DefinePropertyValueStr (
	this->m_engine.getContext (), this->m_instance, "setTimeout",
	JS_NewCFunctionMagic (
	    this->m_engine.getContext (), engine_set_timeout, "setTimeout", 2, JS_CFUNC_generic_magic,
	    this->m_instanceId
	),
	JS_PROP_ENUMERABLE
    );
    JS_DefinePropertyValueStr (
	this->m_engine.getContext (), this->m_instance, "openUserShortcut",
	JS_NewCFunction (this->m_engine.getContext (), engine_open_user_shortcut, "openUserShortcut", 0),
	JS_PROP_ENUMERABLE
    );
    JS_DefinePropertyValueStr (
	this->m_engine.getContext (), this->m_instance, "registerAsset",
	JS_NewCFunction (this->m_engine.getContext (), engine_register_asset, "registerAsset", 1), JS_PROP_ENUMERABLE
    );
    JS_DefinePropertyValueStr (
	this->m_engine.getContext (), this->m_instance, "registerAudioBuffers",
	JS_NewCFunctionMagic (
	    this->m_engine.getContext (), engine_register_audio_buffers, "registerAudioBuffers", 1,
	    JS_CFUNC_generic_magic, this->m_instanceId
	),
	JS_PROP_ENUMERABLE
    );
    JS_DefinePropertyValueStr (
	this->m_engine.getContext (), this->m_instance, "userProperties", this->createUserProperties (),
	JS_PROP_ENUMERABLE
    );
    // TODO: ADD THE REST OF THE DEFINITION!

    engineInstances.emplace (this->m_instanceId, *this);
}

EngineObject::~EngineObject () {
    // clear all the timeouts and intervals
    for (const auto& [id, timeout] : this->m_timeouts) {
	JS_FreeValue (this->m_engine.getContext (), timeout.callback);
    }
    for (const auto& [id, interval] : this->m_intervals) {
	JS_FreeValue (this->m_engine.getContext (), interval.callback);
    }

    for (const auto& buffers : this->m_audioBuffers) {
	JS_FreeValue (this->m_engine.getContext (), buffers.left);
	JS_FreeValue (this->m_engine.getContext (), buffers.right);
	JS_FreeValue (this->m_engine.getContext (), buffers.average);
    }

    engineInstances.erase (this->m_instanceId);
    this->m_intervals.clear ();
    this->m_timeouts.clear ();

    JS_FreeValue (this->m_engine.getContext (), this->m_instance);
}

uint32_t EngineObject::reserveNextTimeoutId (JSValue function, uint64_t duration) {
    const auto id = ++this->m_nextTimeoutId;

    this->m_timeouts[id] = Timeout { .callback = JS_DupValue (this->m_engine.getContext (), function),
				     .duration = std::chrono::milliseconds (duration),
				     .next = std::chrono::steady_clock::now () + std::chrono::milliseconds (duration) };

    return id;
}

uint32_t EngineObject::reserveNextIntervalId (JSValue function, uint64_t duration) {
    const auto id = ++this->m_nextIntervalId;

    this->m_intervals[id]
	= Timeout { .callback = JS_DupValue (this->m_engine.getContext (), function),
		    .duration = std::chrono::milliseconds (duration),
		    .next = std::chrono::steady_clock::now () + std::chrono::milliseconds (duration) };

    return id;
}

void EngineObject::clearInterval (uint32_t id) {
    const auto it = this->m_intervals.find (id);

    if (it == this->m_intervals.end ()) {
	return;
    }

    JS_FreeValue (this->getEngine ().getContext (), it->second.callback);

    this->m_intervals.erase (id);
}

void EngineObject::clearTimeout (uint32_t id) {
    const auto it = this->m_timeouts.find (id);

    if (it == this->m_timeouts.end ()) {
	return;
    }

    JS_FreeValue (this->getEngine ().getContext (), it->second.callback);

    this->m_timeouts.erase (id);
}

void EngineObject::tick () {
    const auto now = std::chrono::steady_clock::now ();
    JSContext* ctx = this->m_engine.getContext ();

    this->updateAudioBuffers ();

    const auto run = [&] (std::map<uint32_t, Timeout>& timers, bool once) {
	std::vector<uint32_t> pending;

	for (const auto& [id, timer] : timers) {
	    if (timer.next <= now) {
		pending.push_back (id);
	    }
	}

	for (const auto id : pending) {
	    // callbacks can add and remove timers
	    const auto it = timers.find (id);

	    if (it == timers.end ()) {
		continue;
	    }

	    JSValue callback = JS_DupValue (ctx, it->second.callback);

	    if (once) {
		JS_FreeValue (ctx, it->second.callback);
		timers.erase (it);
	    } else {
		it->second.next = now + it->second.duration;
	    }

	    JSValue result = JS_Call (ctx, callback, JS_NULL, 0, nullptr);

	    if (JS_IsException (result)) {
		this->m_engine.logException ("timer");
	    }

	    JS_FreeValue (ctx, result);
	    JS_FreeValue (ctx, callback);
	}
    };

    run (this->m_intervals, false);
    run (this->m_timeouts, true);
}

JSValue EngineObject::createUserProperties () {
    JSContext* ctx = this->m_engine.getContext ();
    JSValue result = JS_NewObject (ctx);

    // getters keep the values up to date, and without setters scripts cannot change them
    for (const auto& [name, property] : this->m_scene.getScene ().project.properties) {
	if (property == nullptr || property->getType () == DynamicValue::Null) {
	    continue;
	}

	JSValue data[] = { JS_NewString (ctx, name.c_str ()) };
	JSAtom atom = JS_NewAtom (ctx, name.c_str ());

	JS_DefinePropertyGetSet (
	    ctx, result, atom,
	    JS_NewCFunctionData (ctx, engine_get_user_property, 0, static_cast<int> (this->m_instanceId), 1, data),
	    JS_UNDEFINED, JS_PROP_ENUMERABLE
	);

	JS_FreeAtom (ctx, atom);
	JS_FreeValue (ctx, data[0]);
    }

    return result;
}

JSValue EngineObject::registerAudioBuffers (int resolution) {
    JSContext* ctx = this->m_engine.getContext ();

    // same resolutions the shaders have
    resolution = resolution <= 16 ? 16 : resolution <= 32 ? 32 : 64;

    AudioBuffers buffers {
	.resolution = resolution, .left = JS_NewArray (ctx), .right = JS_NewArray (ctx), .average = JS_NewArray (ctx)
    };

    this->m_audioBuffers.push_back (buffers);
    this->updateAudioBuffers ();

    JSValue result = JS_NewObject (ctx);

    JS_SetPropertyStr (ctx, result, "left", JS_DupValue (ctx, buffers.left));
    JS_SetPropertyStr (ctx, result, "right", JS_DupValue (ctx, buffers.right));
    JS_SetPropertyStr (ctx, result, "average", JS_DupValue (ctx, buffers.average));

    return result;
}

void EngineObject::updateAudioBuffers () {
    if (this->m_audioBuffers.empty ()) {
	return;
    }

    JSContext* ctx = this->m_engine.getContext ();
    const auto& recorder = this->m_scene.getAudioContext ().getRecorder ();

    for (const auto& buffers : this->m_audioBuffers) {
	const float* source = buffers.resolution == 16 ? recorder.audio16
	    : buffers.resolution == 32                 ? recorder.audio32
						       : recorder.audio64;

	// the recorder mixes both channels together
	for (int i = 0; i < buffers.resolution; i++) {
	    JS_SetPropertyUint32 (ctx, buffers.left, i, JS_NewFloat64 (ctx, source[i]));
	    JS_SetPropertyUint32 (ctx, buffers.right, i, JS_NewFloat64 (ctx, source[i]));
	    JS_SetPropertyUint32 (ctx, buffers.average, i, JS_NewFloat64 (ctx, source[i]));
	}
    }
}
