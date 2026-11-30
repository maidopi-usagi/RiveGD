#include "rive_view_model_preset.h"
#include "../rive_variant_utils.h"
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>

String RiveViewModelPreset::RestorePaths::translate(const String &p_path, bool p_to_saved) const {
    if (list_indices.is_empty() || p_path.is_empty()) return p_path;
    const PackedStringArray segments = p_path.split(".");
    String source;
    String target;
    for (int i = 0; i < segments.size(); ++i) {
        const String segment = segments[i];
        String mapped = segment;
        if (const auto *indices = list_indices.getptr(p_to_saved ? source : target)) {
            if (!segment.is_valid_int()) return String();
            const int64_t index = segment.to_int();
            if (index < 0 || index > INT32_MAX) return String();
            const int64_t next = p_to_saved ? indices->find(static_cast<int32_t>(index)) :
                    (index < indices->size() ? (*indices)[index] : -1);
            if (next < 0) return String();
            mapped = String::num_int64(next);
        }
        if (i) {
            source += ".";
            target += ".";
        }
        source += segment;
        target += mapped;
    }
    return target;
}

bool RiveViewModelPreset::RestorePaths::replace_branch(const String &p_path, const RestorePaths &p_branch) {
    if (list_indices.is_empty() && p_branch.list_indices.is_empty()) return false;
    const String prefix = p_path + String(".");
    PackedStringArray replaced;
    for (const auto &entry : list_indices) {
        if (entry.key == p_path || entry.key.begins_with(prefix)) replaced.push_back(entry.key);
    }
    for (int i = 0; i < replaced.size(); ++i) list_indices.erase(replaced[i]);
    for (const auto &entry : p_branch.list_indices) {
        list_indices[entry.key.is_empty() ? p_path : prefix + entry.key] = entry.value;
    }
    return !replaced.is_empty();
}

void RiveViewModelPreset::_warn_restore(PackedStringArray *p_warnings, const String &p_path, const String &p_message) {
    if (!p_warnings) return;
    if (p_warnings->size() < 16) p_warnings->push_back(p_path + String(": ") + p_message);
    else if (p_warnings->size() == 16) p_warnings->push_back("More saved ViewModel settings could not be restored.");
}

void RiveViewModelPreset::_bind_methods() {
    ClassDB::bind_static_method(get_class_static(), D_METHOD("from_instance", "instance"), &RiveViewModelPreset::from_instance);
    ClassDB::bind_method(D_METHOD("set_view_model_name", "name"), &RiveViewModelPreset::set_view_model_name);
    ClassDB::bind_method(D_METHOD("get_view_model_name"), &RiveViewModelPreset::get_view_model_name);
    ClassDB::bind_method(D_METHOD("set_instance_name", "name"), &RiveViewModelPreset::set_instance_name);
    ClassDB::bind_method(D_METHOD("get_instance_name"), &RiveViewModelPreset::get_instance_name);
    ClassDB::bind_method(D_METHOD("set_instance_index", "index"), &RiveViewModelPreset::set_instance_index);
    ClassDB::bind_method(D_METHOD("get_instance_index"), &RiveViewModelPreset::get_instance_index);
    ClassDB::bind_method(D_METHOD("set_blank", "blank"), &RiveViewModelPreset::set_blank);
    ClassDB::bind_method(D_METHOD("is_blank"), &RiveViewModelPreset::is_blank);
    ClassDB::bind_method(D_METHOD("set_values", "values"), &RiveViewModelPreset::set_values);
    ClassDB::bind_method(D_METHOD("get_values"), &RiveViewModelPreset::get_values);
    ClassDB::bind_method(D_METHOD("instantiate", "file", "artboard_name"), &RiveViewModelPreset::instantiate, DEFVAL(String()));
    ADD_PROPERTY(PropertyInfo(Variant::STRING, "view_model_name"), "set_view_model_name", "get_view_model_name");
    ADD_PROPERTY(PropertyInfo(Variant::STRING, "instance_name"), "set_instance_name", "get_instance_name");
    ADD_PROPERTY(PropertyInfo(Variant::INT, "instance_index", PROPERTY_HINT_RANGE, "-1,65535,1,or_greater"), "set_instance_index", "get_instance_index");
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "blank"), "set_blank", "is_blank");
    ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "values"), "set_values", "get_values");
}

void RiveViewModelPreset::set_view_model_name(const String &p_name) { if (view_model_name != p_name) { view_model_name = p_name; emit_changed(); } }
void RiveViewModelPreset::set_instance_name(const String &p_name) { if (instance_name != p_name) { instance_name = p_name; emit_changed(); } }
void RiveViewModelPreset::set_instance_index(int p_index) { if (p_index >= -1 && instance_index != p_index) { instance_index = p_index; emit_changed(); } }
void RiveViewModelPreset::set_blank(bool p_blank) { if (blank != p_blank) { blank = p_blank; emit_changed(); } }
void RiveViewModelPreset::set_values(const Dictionary &p_values) {
    rive_integration::assign_deep_dictionary_copy(values, p_values);
    emit_changed();
}

Ref<RiveViewModelInstance> RiveViewModelPreset::instantiate(const Ref<RiveFile> &p_file, const String &p_artboard_name) const {
    RestoreContext context{p_file, false};
    RestorePaths paths;
    auto result = instantiate_recursive(context, p_artboard_name, String(), String(), paths);
    if (result.is_null()) WARN_PRINT("Invalid RiveViewModelPreset: check schema, instance selection, values, or reference cycles.");
    return result;
}

Ref<RiveViewModelInstance> RiveViewModelPreset::_restore(const Ref<RiveFile> &p_file, const String &p_artboard,
        RestorePaths &r_paths, PackedStringArray *p_warnings) const {
    RestoreContext context{p_file, true, p_warnings};
    return instantiate_recursive(context, p_artboard, String(), "View Model Preset", r_paths);
}

bool RiveViewModelPreset::RestoreContext::apply_list(const Ref<RiveViewModelList> &p_list, const Array &p_presets,
        const String &p_path, const String &p_label, RestorePaths &r_paths) {
    RestorePaths branch;
    const auto keep_original = [&](const String &p_reason) {
        if (!recover) return false;
        _warn_restore(warnings, p_label, p_reason);
        RestorePaths blocked;
        blocked.list_indices[""] = PackedInt32Array();
        r_paths.replace_branch(p_path, blocked);
        return true;
    };
    if (p_list.is_null()) return keep_original("saved list path does not exist or is no longer a list.");
    const bool use_artboard_model = active.empty();
    if ((recover || use_artboard_model) && p_presets.size() > 1000) {
        return keep_original("saved list exceeds the item limit; kept the original list.");
    }
    const auto initial = use_artboard_model ? Ref<RiveViewModelInstance>() : p_list->get_item(0);
    const String inferred = initial.is_valid() ? initial->get_view_model_name() : String();
    Array items;
    PackedInt32Array indices;
    for (int i = 0; i < p_presets.size(); ++i) {
        const String label = p_label + String("[") + String::num_int64(i) + "]";
        const Ref<RiveViewModelPreset> preset = p_presets[i].get_type() == Variant::OBJECT ?
                Ref<RiveViewModelPreset>(p_presets[i]) : Ref<RiveViewModelPreset>();
        RestorePaths item_paths;
        const auto item = preset.is_valid() && (use_artboard_model || !preset->view_model_name.is_empty() || !inferred.is_empty()) ?
                preset->instantiate_recursive(*this, String(), inferred, label, item_paths) : Ref<RiveViewModelInstance>();
        if (item.is_null()) {
            if (!recover) return false;
            _warn_restore(warnings, label, "skipped an item with an unavailable ViewModel or invalid preset.");
            indices.push_back(-1);
            continue;
        }
        const int index = items.size();
        indices.push_back(index);
        branch.replace_branch(String::num_int64(index), item_paths);
        items.push_back(item);
    }
    if (!p_presets.is_empty() && items.is_empty()) return keep_original("no saved items could be restored; kept the original list.");
    if (!p_list->set_items(items)) return keep_original("could not replace the list; kept the original list.");
    if (items.size() != p_presets.size()) branch.list_indices[""] = indices;
    r_paths.replace_branch(p_path, branch);
    return true;
}

Ref<RiveViewModelInstance> RiveViewModelPreset::instantiate_recursive(RestoreContext &p_context,
        const String &p_artboard, const String &p_inferred_model, const String &p_label, RestorePaths &r_paths) const {
    if (p_context.file.is_null() || p_context.active.size() > 32 || !p_context.active.insert(this).second) return nullptr;
    struct RemoveActive {
        std::unordered_set<const RiveViewModelPreset *> &active;
        const RiveViewModelPreset *preset;
        ~RemoveActive() { active.erase(preset); }
    } remove{p_context.active, this};
    const String model = view_model_name.is_empty() ? p_inferred_model : view_model_name;
    const auto instantiate_base = [&](const String &p_name, int p_index) {
        return model.is_empty() ? p_context.file->instantiate_view_model_for_artboard(p_artboard, p_name, p_index, blank) :
                p_context.file->instantiate_view_model(model, p_name, p_index, blank);
    };
    auto result = instantiate_base(instance_name, instance_index);
    if (result.is_null() && p_context.recover && (!instance_name.is_empty() || instance_index >= 0)) {
        result = instantiate_base(String(), -1);
        if (result.is_valid()) _warn_restore(p_context.warnings, p_label, "saved instance unavailable; used the model's default instance.");
    }
    if (result.is_null()) return nullptr;

    Dictionary overrides;
    const Array keys = values.keys();
    for (int64_t i = 0; i < keys.size(); ++i) {
        const Variant key = keys[i];
        const String path = key.get_type() == Variant::STRING || key.get_type() == Variant::STRING_NAME ?
                RiveViewModelInstance::canonicalize_property_path(key) : String();
        if (path.is_empty() || overrides.has(path)) {
            if (!p_context.recover) return nullptr;
            _warn_restore(p_context.warnings, p_label, "skipped an invalid or duplicate property path.");
            continue;
        }
        overrides[path] = values[key];
    }
    Array paths = overrides.keys();
    paths.sort();
    for (int i = 0; i < paths.size(); ++i) {
        const String path = r_paths.translate(paths[i]);
        const String label = p_label + String(".") + String(paths[i]);
        const auto apply_value = [&]() {
            if (path.is_empty()) return false;
            const Variant &value = overrides[paths[i]];
            if (value.get_type() == Variant::ARRAY) {
                return p_context.apply_list(result->get_list_property(path), value, path, label, r_paths);
            }
            const Dictionary info = result->get_property_info(path);
            if (info.is_empty() || String(info["type"]) == "trigger" || bool(info["read_only"])) return false;
            if (value.get_type() == Variant::OBJECT) {
                const Ref<RiveViewModelPreset> child = value;
                if (child.is_valid()) {
                    const auto previous = result->get_view_model_property(path);
                    if (previous.is_null()) return false;
                    RestorePaths child_paths;
                    const auto restored = child->instantiate_recursive(p_context, String(), previous->get_view_model_name(), label, child_paths);
                    if (restored.is_null() || !result->replace_view_model(path, restored)) return false;
                    r_paths.replace_branch(path, child_paths);
                    return true;
                }
                const Ref<Resource> resource = value;
                if (static_cast<Object *>(value) && resource.is_null()) return false;
            }
            return result->set_property_value(path, value);
        };
        if (apply_value()) continue;
        if (!p_context.recover) return nullptr;
        _warn_restore(p_context.warnings, label, "skipped an incompatible property value or preset.");
    }
    return result;
}
