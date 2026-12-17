#include "rive_player.h"
#include "../renderer/rive_renderer.h"
#include <rive/focus_data.hpp>
#include <rive/input/focus_manager.hpp>
#include <rive/layout_component.hpp>
#include <rive/nested_artboard.hpp>

namespace {
using FocusNodes = std::vector<std::pair<String, rive::rcp<rive::FocusNode>>>;

String focus_key(HashMap<String, int> &names, String name, const String &suffix) {
    name = name.replace("%", "%25").replace("/", "%2F").replace(":", "%3A");
    String key = name + suffix;
    if (int *count = names.getptr(key)) {
        do {
            key = name + " (" + String::num_int64(++(*count)) + ")" + suffix;
        } while (names.has(key));
    }
    names.insert(key, 1);
    return key;
}

void collect_focus_nodes(rive::Artboard *board, const String &path, const String &target, FocusNodes &nodes, int depth = 0) {
    if (!board || depth >= 32) return;
    HashMap<String, int> names;
    for (auto *object : board->objects()) {
        if (nodes.size() >= 1000 || (!target.is_empty() && !nodes.empty())) return;
        if (!object) continue;
        if (object->is<rive::FocusData>()) {
            auto *data = object->as<rive::FocusData>();
            auto *owner = data->parent();
            String name = String::utf8(owner && !owner->name().empty() ? owner->name().c_str() : data->name().c_str());
            if (name.is_empty()) name = owner && owner->is<rive::LayoutComponent>() ? "Layout" : "Focus";
            const String key = path + focus_key(names, name, "");
            if (target.is_empty() || target == key) nodes.emplace_back(key, data->focusNode());
        } else if (object->is<rive::NestedArtboard>()) {
            auto *nested = object->as<rive::NestedArtboard>();
            auto *child = nested->artboardInstance();
            if (!child) continue;
            const String name = String::utf8(nested->name().empty() ? child->name().c_str() : nested->name().c_str());
            const String prefix = path + focus_key(names, name.is_empty() ? String("Artboard") : name, "/");
            if (target.is_empty() || target.begins_with(prefix)) collect_focus_nodes(child, prefix, target, nodes, depth + 1);
        }
    }
}
}

HashMap<String, Ref<RiveFocusData>> RivePlayer::get_focus_targets(const String &p_target) const {
    FocusNodes nodes;
    rive_integration::run_on_rive_render_thread([&]() {
        collect_focus_nodes(artboard.get(), "", p_target, nodes);
    });
    HashMap<String, Ref<RiveFocusData>> result;
    for (auto &[key, node] : nodes) {
        auto &data = result[key];
        data.instantiate();
        data->player_id = ObjectID(get_instance_id());
        data->node = std::move(node);
    }
    return result;
}

Dictionary RivePlayer::get_focus_data_list() const {
    Dictionary result;
    for (const auto &entry : get_focus_targets()) result[entry.key] = entry.value;
    return result;
}

Ref<RiveFocusData> RivePlayer::get_focus_data(const String &p_name, const String &p_path) const {
    if (p_name.is_empty()) return {};
    const String key = p_path.is_empty() ? p_name : p_path + String("/") + p_name;
    const auto targets = get_focus_targets(key);
    return targets.is_empty() ? Ref<RiveFocusData>() : targets[key];
}

void RiveFocusData::_bind_methods() {
    ClassDB::bind_method(D_METHOD("is_valid"), &RiveFocusData::is_valid);
    ClassDB::bind_method(D_METHOD("is_focusable"), &RiveFocusData::is_focusable);
    ClassDB::bind_method(D_METHOD("set_focusable", "enabled"), &RiveFocusData::set_focusable);
    ClassDB::bind_method(D_METHOD("is_traversable"), &RiveFocusData::is_traversable);
    ClassDB::bind_method(D_METHOD("set_traversable", "enabled"), &RiveFocusData::set_traversable);
    ClassDB::bind_method(D_METHOD("get_behavior"), &RiveFocusData::get_behavior);
    ClassDB::bind_method(D_METHOD("set_behavior", "behavior"), &RiveFocusData::set_behavior);
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "focusable"), "set_focusable", "is_focusable");
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "traversable"), "set_traversable", "is_traversable");
    ADD_PROPERTY(PropertyInfo(Variant::INT, "behavior", PROPERTY_HINT_ENUM, BEHAVIOR_HINT), "set_behavior", "get_behavior");
    BIND_ENUM_CONSTANT(PARENT_SCOPE);
    BIND_ENUM_CONSTANT(CLOSED_LOOP);
    BIND_ENUM_CONSTANT(STOP);
}

bool RiveFocusData::is_valid() const {
    return node && node->focusable() && ObjectDB::get_instance(player_id);
}

template <typename F>
void RiveFocusData::update(F p_change) {
    Ref<RivePlayer> player = Object::cast_to<RivePlayer>(ObjectDB::get_instance(player_id));
    if (player.is_null() || !node) return;
    bool changed = false;
    rive_integration::run_on_rive_render_thread([&]() {
        auto *data = dynamic_cast<rive::FocusData *>(node->focusable());
        if (!data) return;
        p_change(*data);
        changed = true;
    });
    if (changed) player->emit_signal("changed");
}

void RiveFocusData::set_focusable(bool p_enabled) {
    if (is_focusable() == p_enabled) return;
    update([&](rive::FocusData &data) {
        data.canFocus(p_enabled);
        auto *manager = node->manager();
        if (!p_enabled && manager && manager->primaryFocusPtr() == node.get()) manager->clearFocus();
    });
}

void RiveFocusData::set_traversable(bool p_enabled) {
    if (is_traversable() == p_enabled) return;
    update([&](rive::FocusData &data) { data.canTraverse(p_enabled); });
}

void RiveFocusData::set_behavior(Behavior p_behavior) {
    ERR_FAIL_COND(p_behavior < PARENT_SCOPE || p_behavior > STOP);
    if (get_behavior() == p_behavior) return;
    update([&](rive::FocusData &data) { data.edgeBehaviorValue(p_behavior); });
}
