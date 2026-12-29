#pragma once

#include "ObjectAdapter.h"

namespace WallpaperEngine::Scripting::Adapters {
class ScriptableObjectAdapter : public ObjectAdapter {
public:
    explicit ScriptableObjectAdapter (ScriptEngine& engine, std::string name);

    JSValue instantiate (ScriptableObject& object) override;
    JSValue instantiate (Data::Model::DynamicValue& value) override;

    /**
     * @return The id of the object the given value represents, -1 if it's not one
     */
    [[nodiscard]] int getObjectId (JSContext* ctx, JSValueConst value) const;

private:
    JSClassExoticMethods m_exoticMethods;
    std::string m_name;
};
}