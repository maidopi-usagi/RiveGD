#ifndef RIVE_FOCUS_DATA_H
#define RIVE_FOCUS_DATA_H

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/binder_common.hpp>
#include <rive/input/focus_node.hpp>

using namespace godot;

class RiveFocusData : public RefCounted {
    GDCLASS(RiveFocusData, RefCounted);
    friend class RivePlayer;

    ObjectID player_id;
    rive::rcp<rive::FocusNode> node;
    template <typename F> void update(F p_change);

protected:
    static void _bind_methods();

public:
    static constexpr const char *BEHAVIOR_HINT = "Parent Scope,Closed Loop,Stop";
    enum Behavior {
        PARENT_SCOPE = static_cast<int>(rive::EdgeBehavior::parentScope),
        CLOSED_LOOP = static_cast<int>(rive::EdgeBehavior::closedLoop),
        STOP = static_cast<int>(rive::EdgeBehavior::stop),
    };

    bool is_valid() const;
    bool is_focusable() const { return is_valid() && node->canFocus(); }
    void set_focusable(bool p_enabled);
    bool is_traversable() const { return is_valid() && node->canTraverse(); }
    void set_traversable(bool p_enabled);
    Behavior get_behavior() const { return is_valid() ? static_cast<Behavior>(node->edgeBehavior()) : PARENT_SCOPE; }
    void set_behavior(Behavior p_behavior);
};

VARIANT_ENUM_CAST(RiveFocusData::Behavior);

#endif
