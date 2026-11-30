#ifndef RIVE_VIEW_MODEL_PRESET_H
#define RIVE_VIEW_MODEL_PRESET_H

#include "rive_file.h"
#include "../scene/rive_view_model.h"
#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <unordered_set>

class RiveViewModelPreset : public Resource {
    GDCLASS(RiveViewModelPreset, Resource);

public:
    struct RestorePaths {
        HashMap<String, PackedInt32Array> list_indices;
        String translate(const String &p_path, bool p_to_saved = false) const;
        bool replace_branch(const String &p_path, const RestorePaths &p_branch);
    };

    struct RestoreContext {
        Ref<RiveFile> file;
        bool recover;
        PackedStringArray *warnings = nullptr;
        std::unordered_set<const RiveViewModelPreset *> active = {};
        bool apply_list(const Ref<RiveViewModelList> &p_list, const Array &p_presets,
                const String &p_path, const String &p_label, RestorePaths &r_paths);
    };

    Ref<RiveViewModelInstance> _restore(const Ref<RiveFile> &p_file, const String &p_artboard,
            RestorePaths &r_paths, PackedStringArray *p_warnings) const;
    static void _warn_restore(PackedStringArray *p_warnings, const String &p_path, const String &p_message);

private:
    String view_model_name;
    String instance_name;
    int instance_index = -1;
    bool blank = false;
    Dictionary values;
    Ref<RiveViewModelInstance> instantiate_recursive(RestoreContext &p_context, const String &p_artboard,
            const String &p_inferred_model, const String &p_label, RestorePaths &r_paths) const;
protected:
    static void _bind_methods();
public:
    static Ref<RiveViewModelPreset> from_instance(const Ref<RiveViewModelInstance> &p_instance);
    static Ref<RiveViewModelPreset> _capture_instance(const Ref<RiveViewModelInstance> &p_instance,
            const Ref<RiveViewModelInstance> &p_property_root, const String &p_prefix);
    void set_view_model_name(const String &p_name);
    String get_view_model_name() const { return view_model_name; }
    void set_instance_name(const String &p_name);
    String get_instance_name() const { return instance_name; }
    void set_instance_index(int p_index);
    int get_instance_index() const { return instance_index; }
    void set_blank(bool p_blank);
    bool is_blank() const { return blank; }
    void set_values(const Dictionary &p_values);
    Dictionary get_values() const { return values.duplicate(true); }
    Ref<RiveViewModelInstance> instantiate(const Ref<RiveFile> &p_file, const String &p_artboard_name = "") const;
};

#endif
