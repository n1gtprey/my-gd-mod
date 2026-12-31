#include "editor.hpp"
#include "levelstring.hpp"

#include <Geode/Geode.hpp>
#include <Geode/binding/ColorAction.hpp>
#include <Geode/binding/ColorActionSprite.hpp>
#include <Geode/binding/EditorUI.hpp>
#include <Geode/binding/GJEffectManager.hpp>
#include <Geode/binding/GJSpriteColor.hpp>
#include <Geode/binding/GameObject.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/binding/LevelSettingsObject.hpp>

#include <cmath>
#include <unordered_set>

using namespace geode::prelude;

namespace autodeco {
namespace {

// Channels 981-986 colour the decoration. 987-990 remember the level's old colours.
constexpr int kFirstChannel = Core;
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

// The managers that hold the level's color channels: the one that draws and the one that
// gets saved. Usually they are the same object.
std::vector<GJEffectManager*> colorManagers(LevelEditorLayer* editor) {
    std::vector<GJEffectManager*> out;
    auto settings = editor->m_levelSettings;
    if (settings && settings->m_effectManager) out.push_back(settings->m_effectManager);
    if (editor->m_effectManager && (out.empty() || out.front() != editor->m_effectManager)) {
        out.push_back(editor->m_effectManager);
    }
    return out;
}

ColorAction* channel(LevelEditorLayer* editor, int id) {
    auto managers = colorManagers(editor);
    return managers.empty() ? nullptr : managers.front()->getColorAction(id);
}

// A channel has two halves: the setting that is saved with the level (ColorAction) and the
// color that objects are drawn with right now (ColorActionSprite). Both have to be set.
void paint(LevelEditorLayer* editor, int id, ccColor3B color, bool blending = false) {
    for (auto manager : colorManagers(editor)) {
        auto action = manager->getColorAction(id);
        if (!action) action = ColorAction::create();
        if (!action) continue;
        action->m_colorID = id;
        manager->setColorAction(action, id);

        action->m_color = color;
        action->m_fromColor = color;
        action->m_toColor = color;
        action->m_duration = 0.f;
        action->m_blending = blending;
        action->m_copyID = 0;
        action->m_playerColor = 0;
        action->m_fromOpacity = 1.f;
        action->m_toOpacity = 1.f;
        action->m_currentOpacity = 1.f;

        for (auto sprite : {manager->getColorSprite(id), action->m_colorSprite}) {
            if (!sprite) continue;
            sprite->m_color = color;
            sprite->m_opacity = 255.f;
        }
    }
}

ccColor3B toColor(Rgb c) {
    return {c.r, c.g, c.b};
}

void setupDecoChannels(LevelEditorLayer* editor, Rgb base) {
    paint(editor, Core, toColor(whiten(base, .88)));
    paint(editor, Glow, toColor(base));
    paint(editor, Shade, toColor(base));
    paint(editor, Tint, toColor(whiten(base, .5)));
    paint(editor, HazardGlow, toColor(base));
    paint(editor, Fill, toColor(whiten(base, .97)));
}

// A backup channel with blending turned on is one that holds a saved color.
void blackenLevel(LevelEditorLayer* editor, Rgb base) {
    ccColor3B const colors[] = {{0, 0, 0}, {0, 0, 0}, toColor(whiten(base, .88)), {0, 0, 0}};
    for (int i = 0; i < 4; ++i) {
        auto target = channel(editor, kLevelChannels[i]);
        auto backup = channel(editor, kFirstBackup + i);
        if (target && (!backup || !backup->m_blending)) {
            paint(editor, kFirstBackup + i, target->m_fromColor, true);
        }
        paint(editor, kLevelChannels[i], colors[i]);
    }
}

void restoreLevel(LevelEditorLayer* editor) {
    for (int i = 0; i < 4; ++i) {
        auto backup = channel(editor, kFirstBackup + i);
        if (!backup || !backup->m_blending) continue;
        paint(editor, kLevelChannels[i], backup->m_fromColor);
        paint(editor, kFirstBackup + i, {255, 255, 255}); // back to an unused channel
    }
}

void showColors(LevelEditorLayer* editor) {
    if (editor->m_effectManager) editor->m_effectManager->processColors();
    editor->updateLevelColors();
}

bool colorsWillBeSaved(LevelEditorLayer* editor) {
    if (!editor->m_levelSettings) return false;
    std::string save = editor->m_levelSettings->getSaveString();
    return save.find(fmt::format("6_{}_", static_cast<int>(Core))) != std::string::npos;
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

    Options options{settings.fill, settings.patterns, settings.spikeGlow, settings.groundGlow};
    auto pieces = buildNeon(input, options);
    auto base = kPresets[std::clamp<int>(settings.color, 0, kPresets.size() - 1)].color;

    size_t kept = 0;
    for (auto object : allObjects(editor)) kept += !isDecoObject(object);
    if (kept + pieces.size() > kObjectLimit) {
        return {false, fmt::format("Too big: {} decoration objects would exceed the {} object limit.",
            pieces.size(), kObjectLimit)};
    }

    removeOld(editor);
    setupDecoChannels(editor, base);
    if (settings.blackBackground) blackenLevel(editor, base);
    else restoreLevel(editor);
    editor->createObjectsFromString(serialize(pieces, yOffset), true, true);
    showColors(editor);
    refresh(editor);

    auto message = fmt::format("Done: {} decoration objects added.", pieces.size());
    if (!colorsWillBeSaved(editor)) {
        message += " Warning: the colors may not be saved. Check channels 981-986 after reopening the level.";
    }
    return {true, message};
}

Result removeDecoration() {
    auto editor = LevelEditorLayer::get();
    if (!editor) return {false, "Open a level in the editor first."};
    auto count = removeOld(editor);
    restoreLevel(editor);
    showColors(editor);
    refresh(editor);
    if (count == 0) return {false, "There is no Auto Deco decoration here."};
    return {true, fmt::format("Removed {} decoration objects.", count)};
}

} // namespace autodeco
