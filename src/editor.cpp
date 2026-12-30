#include "editor.hpp"
#include "levelstring.hpp"

#include <Geode/Geode.hpp>
#include <Geode/binding/ColorAction.hpp>
#include <Geode/binding/EditorUI.hpp>
#include <Geode/binding/GJEffectManager.hpp>
#include <Geode/binding/GJSpriteColor.hpp>
#include <Geode/binding/GameObject.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>

#include <cmath>
#include <unordered_set>

using namespace geode::prelude;

namespace autodeco {
namespace {

// Channels 981-986 colour the decoration. 987-990 remember the level's old colours.
constexpr int kFirstChannel = TopCore;
constexpr int kLastDecoChannel = Fill;
constexpr int kFirstBackup = 987;
constexpr int kLastChannel = 990;
constexpr int kLevelChannels[] = {1000, 1001, 1002, 1009}; // background, ground, line, ground 2
constexpr int kObjectLimit = 80000;

bool usesChannel(GameObject* object, int first, int last) {
    for (auto color : {object->m_baseColor, object->m_detailColor}) {
        if (color && color->m_colorID >= first && color->m_colorID <= last) return true;
    }
    return false;
}

bool isDecoObject(GameObject* object) {
    switch (object->m_objectID) {
        case kSquare: case kGlowStraight: case kGlowOuter: case kGlowInner:
        case kGlowRound: case kTriangle: case kTriangleWide:
            return usesChannel(object, kFirstChannel, kLastDecoChannel);
        default:
            return false;
    }
}

// Invisible blocks, invisible spikes, start positions and special collision blocks.
bool isIgnored(int id) {
    static std::unordered_set<int> const ids{
        31, 144, 145, 146, 147, 204, 205, 206, 459, 673, 674, 1340, 1343, 1755, 1813, 1816, 1829, 1859, 2866
    };
    return ids.contains(id);
}

std::vector<GameObject*> allObjects(LevelEditorLayer* editor) {
    std::vector<GameObject*> out;
    for (auto object : CCArrayExt<GameObject*>(editor->m_objects)) out.push_back(object);
    return out;
}

size_t removeOld(LevelEditorLayer* editor) {
    // Nothing may stay selected, or the editor would keep pointers to removed objects.
    if (editor->m_editorUI) editor->m_editorUI->deselectAll();
    size_t count = 0;
    for (auto object : allObjects(editor)) {
        if (!isDecoObject(object)) continue;
        editor->removeObject(object, true);
        ++count;
    }
    return count;
}

void refresh(LevelEditorLayer* editor) {
    if (!editor->m_editorUI) return;
    editor->m_editorUI->updateButtons();
    editor->m_editorUI->updateObjectInfoLabel();
}

ColorAction* channel(LevelEditorLayer* editor, int id) {
    return editor->m_effectManager ? editor->m_effectManager->getColorAction(id) : nullptr;
}

void paint(ColorAction* action, ccColor3B color) {
    action->m_color = color;
    action->m_fromColor = color;
    action->m_toColor = color;
    action->m_duration = 0.f;
    action->m_copyID = 0;
    action->m_playerColor = 0;
    action->m_fromOpacity = 1.f;
    action->m_toOpacity = 1.f;
    action->m_currentOpacity = 1.f;
}

void setupDecoChannels(LevelEditorLayer* editor) {
    struct Entry { int id; ccColor3B color; bool blending; };
    Entry const entries[] = {
        {TopCore, {225, 255, 255}, false},
        {TopGlow, {0, 210, 255}, true},
        {SideCore, {255, 215, 255}, false},
        {SideGlow, {230, 40, 255}, true},
        {HazardGlow, {255, 30, 110}, true},
        {Fill, {10, 7, 24}, false},
    };
    for (auto const& entry : entries) {
        if (auto action = channel(editor, entry.id)) {
            paint(action, entry.color);
            action->m_blending = entry.blending;
        }
    }
}

// A backup channel with blending turned on is one that holds a saved colour.
void darkenLevel(LevelEditorLayer* editor) {
    ccColor3B const dark[] = {{12, 8, 30}, {16, 10, 40}, {150, 240, 255}, {26, 14, 60}};
    for (int i = 0; i < 4; ++i) {
        auto target = channel(editor, kLevelChannels[i]);
        auto backup = channel(editor, kFirstBackup + i);
        if (!target || !backup) continue;
        if (!backup->m_blending) {
            paint(backup, target->m_fromColor);
            backup->m_blending = true;
        }
        paint(target, dark[i]);
    }
}

void restoreLevel(LevelEditorLayer* editor) {
    for (int i = 0; i < 4; ++i) {
        auto target = channel(editor, kLevelChannels[i]);
        auto backup = channel(editor, kFirstBackup + i);
        if (!target || !backup || !backup->m_blending) continue;
        paint(target, backup->m_fromColor);
        backup->m_blending = false;
    }
}

Input collect(LevelEditorLayer* editor, double groundY) {
    Input input;
    input.groundY = groundY;
    for (auto object : allObjects(editor)) {
        if (isDecoObject(object) || object->m_isHide || object->m_isTrigger) continue;
        if (isIgnored(object->m_objectID)) continue;

        auto type = object->m_objectType;
        if (type == GameObjectType::Decoration) continue;

        double rotation = std::fmod(object->getRotation(), 360.f);
        if (rotation < 0) rotation += 360;
        int turns = static_cast<int>(std::lround(rotation / 90)) % 4;
        bool square = std::abs(rotation - std::lround(rotation / 90) * 90) < 0.5;

        auto box = object->getObjectRect();
        Rect rect{box.getMinX(), box.getMinY(), box.getMaxX(), box.getMaxY()};

        if (type == GameObjectType::Solid) {
            if (square) input.blocks.push_back(rect);
        }
        else if (type == GameObjectType::Slope) {
            if (square) input.slopes.push_back({rect, turns, object->isFlipX(), object->isFlipY()});
        }
        else {
            // Spikes, saws, orbs, portals: the dark fill must leave them visible.
            auto size = object->getContentSize();
            double width = std::max(size.width * std::abs(object->getScaleX()), box.size.width);
            double height = std::max(size.height * std::abs(object->getScaleY()), box.size.height);
            if (square && turns % 2) std::swap(width, height);
            auto position = object->getPosition();
            input.keepClear.push_back({
                position.x - width / 2, position.y - height / 2,
                position.x + width / 2, position.y + height / 2
            });
            if (type == GameObjectType::Hazard || type == GameObjectType::AnimatedHazard) {
                input.hazards.push_back({position.x, position.y, width, height});
            }
        }
    }
    return input;
}

} // namespace

Result decorate(Settings const& settings) {
    auto editor = LevelEditorLayer::get();
    if (!editor) return {false, "Open a level in the editor first."};

    for (auto object : allObjects(editor)) {
        if (!isDecoObject(object) && usesChannel(object, kFirstChannel, kLastChannel)) {
            return {false, "This level already uses color channels 981-990. "
                "Move those objects to other channels and try again."};
        }
    }

    // Ask the game where y = 0 of a level string ends up. That is the top of the ground.
    double yOffset = 0;
    auto probe = editor->createObjectsFromString("1,211,2,0,3,0;", true, true);
    if (!probe || probe->count() == 0) return {false, "The game did not create any objects."};
    auto probeObject = static_cast<GameObject*>(probe->objectAtIndex(0));
    yOffset = probeObject->getPositionY();
    editor->removeObject(probeObject, true);

    auto input = collect(editor, yOffset);
    if (input.blocks.empty() && input.slopes.empty() && input.hazards.empty()) {
        return {false, "Nothing to decorate: place some blocks first."};
    }

    Options options{settings.darkFill, settings.hazardGlow};
    auto pieces = buildNeon(input, options);

    size_t kept = 0;
    for (auto object : allObjects(editor)) kept += !isDecoObject(object);
    if (kept + pieces.size() > kObjectLimit) {
        return {false, fmt::format("Too big: {} decoration objects would exceed the {} object limit.",
            pieces.size(), kObjectLimit)};
    }

    removeOld(editor);
    setupDecoChannels(editor);
    if (settings.darkBackground) darkenLevel(editor);
    else restoreLevel(editor);
    editor->createObjectsFromString(serialize(pieces, yOffset), true, true);
    refresh(editor);

    return {true, fmt::format("Done: {} decoration objects added.", pieces.size())};
}

Result removeDecoration() {
    auto editor = LevelEditorLayer::get();
    if (!editor) return {false, "Open a level in the editor first."};
    auto count = removeOld(editor);
    restoreLevel(editor);
    refresh(editor);
    if (count == 0) return {false, "There is no Auto Deco decoration here."};
    return {true, fmt::format("Removed {} decoration objects.", count)};
}

} // namespace autodeco
