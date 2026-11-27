#include "MainComponent.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>
#include <vector>

#include "AudioEngine.h"
#include "MainComponentHelpers.h"
#include "MainComponent_ModulePanelEnvelope.h"
#include "core/AudioModules.h"

using soundtable::ui::isConnectionGeometricallyActive;
using soundtable::ui::makeConnectionKey;

void MainComponent::mouseMove(const juce::MouseEvent& event)
{
    // Do not trigger repaints on plain hover events. All visual
    // updates are driven by the timer and by explicit drag/click
    // gestures (mouseDown/mouseDrag/mouseUp/mouseWheelMove).
    juce::Component::mouseMove(event);
}

void MainComponent::mouseDoubleClick(const juce::MouseEvent& event)
{
    // Ignore right-button double-clicks so that only left-button
    // double-clicks open the per-module detail panel.
    if (event.mods.isRightButtonDown()) {
        juce::Component::mouseDoubleClick(event);
        return;
    }

    const auto bounds = getLocalBounds().toFloat();
    const auto& objects = scene_.objects();
    const auto& modules = scene_.modules();

    const juce::Point<float> pos = event.position;
    constexpr float kHitRadius = 30.0F;

    for (const auto& [id, object] : objects) {
        juce::ignoreUnused(id);

        if (object.docked() ||
            object.logical_id() == soundtable::MASTER_OUTPUT_ID) {
            continue;
        }

        if (!isInsideMusicArea(object)) {
            continue;
        }

        const auto centrePos = objectTableToScreen(object, bounds);
        const float cx = centrePos.x;
        const float cy = centrePos.y;

        const float dx = pos.x - cx;
        const float dy = pos.y - cy;
        const float distSq = dx * dx + dy * dy;
        if (distSq > kHitRadius * kHitRadius) {
            continue;
        }

        // Open or focus the per-module detail panel for the module
        // under the double-click. The window remains open until the
        // user explicitly clicks the close tab.
        ModulePanelState panel{};
        panel.moduleId = object.logical_id();
        panel.visible = true;

        // Default to the first settings tab declared by the module.
        // This allows each module to decide whether the initial view
        // should be Envelope, Files, Settings, etc.
        panel.activeTab = ModulePanelState::Tab::kSettings;

        const auto modIt = modules.find(panel.moduleId);
        if (modIt != modules.end() && modIt->second != nullptr) {
            auto* modulePtr = modIt->second.get();
            const auto& tabs = modulePtr->supported_settings_tabs();
            if (!tabs.empty()) {
                using Kind = soundtable::AudioModule::SettingsTabKind;
                const Kind kind = tabs.front().kind;
                switch (kind) {
                case Kind::kEnvelope:
                    panel.activeTab = ModulePanelState::Tab::kEnvelope;
                    break;
                case Kind::kLoopFiles:
                    panel.activeTab = ModulePanelState::Tab::kLoopFiles;
                    break;
                case Kind::kXYControl:
                    panel.activeTab = ModulePanelState::Tab::kXYControl;
                    break;
                case Kind::kSettings:
                default:
                    panel.activeTab = ModulePanelState::Tab::kSettings;
                    break;
                }
            }
        }

        modulePanels_[panel.moduleId] = panel;
        repaintWithRateLimit();
        return;
    }

    // Fallback to default behaviour when double-clicking outside
    // any module.
    juce::Component::mouseDoubleClick(event);
}

void MainComponent::mouseWheelMove(const juce::MouseEvent& event,
                                   const juce::MouseWheelDetails& wheel)
{
    // Allow the JUCE base class to handle any default behaviour
    // (scrolling in parent components, etc.) before applying our own
    // interaction mapping.
    juce::Component::mouseWheelMove(event, wheel);

    soundtable::ui::InteractionSystem::WheelEvent normalised{};
    normalised.position = event.position;
    normalised.deltaY = static_cast<float>(wheel.deltaY);
    normalised.isCtrlDown = event.mods.isCtrlDown();
    normalised.isShiftDown = event.mods.isShiftDown();
    normalised.source = soundtable::ui::InteractionSystem::WheelEvent::Source::kMouse;

    interactionSystem_.handleWheel(normalised);
}

void MainComponent::mouseDown(const juce::MouseEvent& event)
{
    // JUCE 9 reports every finger through its own MouseInputSource, so
    // source.getIndex() identifies the pointer (0 for the mouse, one
    // slot per finger for multi-touch).
    const int pointerId = juce::jmax(0, event.source.getIndex());
    beginMultiTouchPointer(pointerId, event.position);
    soundtable::ui::InteractionSystem::PointerEvent normalised{};
    normalised.position = event.position;
    normalised.isPrimary = true;
    normalised.isRightButton = event.mods.isRightButtonDown();
    normalised.isCtrlDown = event.mods.isCtrlDown();
    normalised.isShiftDown = event.mods.isShiftDown();
    normalised.source = soundtable::ui::InteractionSystem::PointerEvent::Source::kMouse;

    interactionSystem_.handlePointerDown(normalised);

    // If the primary pointer grabbed a module that a secondary finger
    // was already holding, the primary gesture wins and the secondary
    // pointer releases that module.
    if (draggedObjectId_ != 0) {
        for (auto it = multiTouchPointers_.begin();
             it != multiTouchPointers_.end();) {
            if (it->second.objectId == draggedObjectId_) {
                it = multiTouchPointers_.erase(it);
            } else {
                ++it;
            }
        }
    }
}

void MainComponent::handlePointerDown(juce::Point<float> position,
                                      const juce::ModifierKeys& mods)
{
    soundtable::ui::InteractionSystem::PointerEvent event{};
    event.position = position;
    event.isPrimary = true;
    event.isRightButton = mods.isRightButtonDown();
    event.isCtrlDown = mods.isCtrlDown();
    event.isShiftDown = mods.isShiftDown();
    event.source = soundtable::ui::InteractionSystem::PointerEvent::Source::kMouse;

    interactionSystem_.handlePointerDown(event);
}

void MainComponent::mouseDrag(const juce::MouseEvent& event)
{
    // Secondary pointers are handled by the multi-touch layer only.
    const int pointerId = juce::jmax(0, event.source.getIndex());
    if (primaryPointerId_ != pointerId) {
        updateMultiTouchPointer(pointerId, event.position);
        return;
    }

    soundtable::ui::InteractionSystem::PointerEvent normalised{};
    normalised.position = event.position;
    normalised.isPrimary = true;
    normalised.isRightButton = event.mods.isRightButtonDown();
    normalised.isCtrlDown = event.mods.isCtrlDown();
    normalised.isShiftDown = event.mods.isShiftDown();
    normalised.source = soundtable::ui::InteractionSystem::PointerEvent::Source::kMouse;

    interactionSystem_.handlePointerDrag(normalised);
}

void MainComponent::handlePointerDrag(juce::Point<float> position,
                                      const juce::ModifierKeys& mods)
{
    soundtable::ui::InteractionSystem::PointerEvent event{};
    event.position = position;
    event.isPrimary = true;
    event.isRightButton = mods.isRightButtonDown();
    event.isCtrlDown = mods.isCtrlDown();
    event.isShiftDown = mods.isShiftDown();
    event.source = soundtable::ui::InteractionSystem::PointerEvent::Source::kMouse;

    interactionSystem_.handlePointerDrag(event);
}

void MainComponent::maybeRetriggerOscillatorOnFreqChange(
    const std::string& moduleId, soundtable::AudioModule* module)
{
    // Only Oscillator modules expose a per-voice amplitude envelope
    // that we can explicitly retrigger on pitch/frequency changes.
    if (module == nullptr ||
        !module->is<soundtable::OscillatorModule>()) {
        return;
    }

    const auto it = moduleVoiceIndex_.find(moduleId);
    if (it == moduleVoiceIndex_.end()) {
        return;
    }

    const int voiceIndex = it->second;
    if (voiceIndex < 0 || voiceIndex >= AudioEngine::kMaxVoices) {
        return;
    }

    // Treat any effective pitch/frequency change as a new MIDI-style
    // note event for this Oscillator voice so that the envelope
    // restarts from its attack phase and the updated ADSR settings
    // are always applied, regardless of whether the visual envelope
    // has a sustain plateau or behaves like a one-shot shape.
    audioEngine_.triggerVoiceEnvelope(voiceIndex);
}

void MainComponent::updateOscillatorSustainFromEnvelope(
    const std::string& moduleId)
{
    const auto& modules = scene_.modules();
    const auto modIt = modules.find(moduleId);
    if (modIt == modules.end() || modIt->second == nullptr) {
        return;
    }

    auto* module = modIt->second.get();
    auto* oscModule = dynamic_cast<soundtable::OscillatorModule*>(module);
    if (oscModule == nullptr) {
        return;
    }

    const auto& env = oscModule->envelope();
    const auto& xs = env.points_x;
    const auto& ys = env.points_y;
    const std::size_t n = ys.size();

    float sustainLevel = 1.0F;
    bool hasSustainPlateau = false;

    if (n > 0 && xs.size() == n) {
        constexpr float kMinPlateauWidth = 0.15F;

        float bestLevel = 1.0F;
        float bestWidth = 0.0F;

        for (std::size_t i = 1; i + 1 < n;) {
            const float y = ys[i];
            if (y <= 0.0F) {
                ++i;
                continue;
            }

            std::size_t j = i + 1;
            while (j + 1 < n && std::abs(ys[j] - y) < 1.0e-3F) {
                ++j;
            }

            const float width =
                static_cast<float>(xs[j - 1] - xs[i]);
            if (width > bestWidth) {
                bestWidth = width;
                bestLevel = y;
            }

            i = j;
        }

        if (bestWidth >= kMinPlateauWidth && bestLevel > 0.0F) {
            sustainLevel = bestLevel;
            hasSustainPlateau = true;
        } else {
            float maxY = 0.0F;
            for (std::size_t i = 0; i + 1 < n; ++i) {
                maxY = std::max(maxY, ys[i]);
            }
            sustainLevel = (maxY > 0.0F) ? maxY : 1.0F;
        }
    }

    const float effectiveReleaseMs =
        (env.release > 0.0F) ? env.release : env.decay;
    const float durationMsToUse =
        hasSustainPlateau ? 0.0F : env.duration;

    const auto voiceIt = moduleVoiceIndex_.find(moduleId);
    if (voiceIt == moduleVoiceIndex_.end()) {
        return;
    }

    const int voiceIndex = voiceIt->second;
    if (voiceIndex < 0 || voiceIndex >= AudioEngine::kMaxVoices) {
        return;
    }

    audioEngine_.setVoiceEnvelope(voiceIndex, env.attack, env.decay,
                                  durationMsToUse, effectiveReleaseMs,
                                  sustainLevel);
}

void MainComponent::mouseUp(const juce::MouseEvent& event)
{
    const int pointerId = juce::jmax(0, event.source.getIndex());
    endMultiTouchPointer(pointerId);

    // Secondary pointers are handled by the multi-touch layer only.
    if (primaryPointerId_ != pointerId) {
        return;
    }

    soundtable::ui::InteractionSystem::PointerEvent normalised{};
    normalised.position = lastPointerPosition_;
    normalised.isPrimary = true;
    normalised.isRightButton = event.mods.isRightButtonDown();
    normalised.isCtrlDown = event.mods.isCtrlDown();
    normalised.isShiftDown = event.mods.isShiftDown();
    normalised.source = soundtable::ui::InteractionSystem::PointerEvent::Source::kMouse;

    interactionSystem_.handlePointerUp(normalised);
}

void MainComponent::handlePointerUp(const juce::ModifierKeys& mods)
{
    juce::ignoreUnused(mods);

    soundtable::ui::InteractionSystem::PointerEvent event{};
    event.position = lastPointerPosition_;
    event.isPrimary = true;
    event.isRightButton = false;
    event.isCtrlDown = false;
    event.isShiftDown = false;
    event.source = soundtable::ui::InteractionSystem::PointerEvent::Source::kMouse;

    interactionSystem_.handlePointerUp(event);
}

void MainComponent::handleTuioCursorDown(const float normX,
                                         const float normY)
{
    const auto bounds = getLocalBounds().toFloat();
    juce::Point<float> position{bounds.getX() + normX * bounds.getWidth(),
                                bounds.getY() + normY * bounds.getHeight()};

    juce::Logger::writeToLog(
        "[soundtable-core] TUIO cursor DOWN at px=" +
        juce::String(position.x, 1) + "," +
        juce::String(position.y, 1));

    soundtable::ui::InteractionSystem::PointerEvent normalised{};
    normalised.position = position;
    normalised.isPrimary = true;
    normalised.isRightButton = false;
    normalised.isCtrlDown = false;
    normalised.isShiftDown = false;
    normalised.source = soundtable::ui::InteractionSystem::PointerEvent::Source::kTuio;

    interactionSystem_.handlePointerDown(normalised);
}

void MainComponent::handleTuioCursorMove(const float normX,
                                         const float normY)
{
    const auto bounds = getLocalBounds().toFloat();
    juce::Point<float> position{bounds.getX() + normX * bounds.getWidth(),
                                bounds.getY() + normY * bounds.getHeight()};

    juce::Logger::writeToLog(
        "[soundtable-core] TUIO cursor MOVE at px=" +
        juce::String(position.x, 1) + "," +
        juce::String(position.y, 1));

    soundtable::ui::InteractionSystem::PointerEvent normalised{};
    normalised.position = position;
    normalised.isPrimary = true;
    normalised.isRightButton = false;
    normalised.isCtrlDown = false;
    normalised.isShiftDown = false;
    normalised.source = soundtable::ui::InteractionSystem::PointerEvent::Source::kTuio;

    interactionSystem_.handlePointerDrag(normalised);
}

void MainComponent::handleTuioCursorUp()
{
    soundtable::ui::InteractionSystem::PointerEvent normalised{};
    normalised.position = lastPointerPosition_;
    normalised.isPrimary = true;
    normalised.isRightButton = false;
    normalised.isCtrlDown = false;
    normalised.isShiftDown = false;
    normalised.source = soundtable::ui::InteractionSystem::PointerEvent::Source::kTuio;

    interactionSystem_.handlePointerUp(normalised);
}

void MainComponent::applyControlDropMuteIfNeeded(
    const juce::ModifierKeys& mods)
{
    if (!mods.isCtrlDown()) {
        return;
    }

    if (draggedObjectId_ == 0) {
        return;
    }

    const auto& objects = scene_.objects();
    const auto it = objects.find(draggedObjectId_);
    if (it == objects.end()) {
        return;
    }

    const auto& obj = it->second;
    if (!isInsideMusicArea(obj)) {
        return;
    }

    const auto& modules = scene_.modules();
    const auto modIt = modules.find(obj.logical_id());
    if (modIt == modules.end() || modIt->second == nullptr) {
        return;
    }

    auto* module = modIt->second.get();

    // Only apply this behaviour to Loop, Oscillator and Sampleplay
    // modules, mapping to their respective gain/amp parameters.
    if (module->is<soundtable::OscillatorModule>()) {
        scene_.SetModuleParameter(obj.logical_id(), "gain", 0.0F);
    } else if (module->is<soundtable::LoopModule>() ||
               module->is<soundtable::SampleplayModule>()) {
        scene_.SetModuleParameter(obj.logical_id(), "amp", 0.0F);
    }
}

// ---------------------------------------------------------------------------
// Multi-touch support.
//
// The primary pointer drives the full single-pointer gesture set (side
// control bars, module panels, radial mode menus). Any additional pointer
// grabs a module body and drags/rotates it independently, so several
// modules can be manipulated at the same time, as in the original
// Reactable instrument.
// ---------------------------------------------------------------------------

std::int64_t MainComponent::findModuleAtPosition(juce::Point<float> position) const
{
    const auto& objects = scene_.objects();
    const auto boundsLocal = getLocalBounds().toFloat();
    constexpr float radius = 30.0F;

    for (const auto& [id, object] : objects) {
        if (object.logical_id() == soundtable::MASTER_OUTPUT_ID ||
            object.docked()) {
            continue;
        }

        const auto centrePos = objectTableToScreen(object, boundsLocal);
        const float dx = position.x - centrePos.x;
        const float dy = position.y - centrePos.y;

        if (dx * dx + dy * dy <= radius * radius) {
            return id;
        }
    }

    return 0;
}

void MainComponent::beginMultiTouchPointer(int pointerId,
                                           juce::Point<float> position)
{
    if (primaryPointerId_ < 0) {
        // The first pointer keeps the full single-pointer behaviour.
        primaryPointerId_ = pointerId;
        return;
    }

    const auto objectId = findModuleAtPosition(position);
    if (objectId == 0) {
        return;
    }

    for (const auto& [id, state] : multiTouchPointers_) {
        if (state.objectId == objectId) {
            // Already held by another finger.
            return;
        }
    }

    MultiTouchPointer state;
    state.objectId = objectId;
    state.lastPosition = position;

    const auto& objects = scene_.objects();
    const auto it = objects.find(objectId);
    if (it != objects.end()) {
        const auto boundsLocal = getLocalBounds().toFloat();
        const auto centre = objectTableToScreen(it->second, boundsLocal);
        state.grabOffset = position - centre;
        state.grabAngleRadians =
            std::atan2(state.grabOffset.y, state.grabOffset.x);
    }

    multiTouchPointers_[pointerId] = state;
}

void MainComponent::updateMultiTouchPointer(int pointerId,
                                             juce::Point<float> position)
{
    const auto it = multiTouchPointers_.find(pointerId);
    if (it == multiTouchPointers_.end()) {
        return;
    }

    auto& state = it->second;
    const auto& objects = scene_.objects();
    const auto objIt = objects.find(state.objectId);
    if (objIt == objects.end()) {
        multiTouchPointers_.erase(it);
        return;
    }

    auto updated = objIt->second;
    if (updated.docked()) {
        // Docked modules live in the dock strip and are not draggable
        // through the multi-touch layer.
        return;
    }

    const auto boundsLocal = getLocalBounds().toFloat();
    const auto centre = boundsLocal.getCentre();
    const float tableRadius =
        0.45F * std::min(boundsLocal.getWidth(), boundsLocal.getHeight());

    // Rotation: orbiting the module around its centre turns it. The
    // angle is measured against the module position before it moves, so
    // moving and rotating do not interfere with each other.
    const auto moduleCentre = objectTableToScreen(updated, boundsLocal);
    const float dxC = position.x - moduleCentre.x;
    const float dyC = position.y - moduleCentre.y;
    const float currentAngle = std::atan2(dyC, dxC);
    float delta = currentAngle - state.grabAngleRadians;
    while (delta > juce::MathConstants<float>::pi) {
        delta -= 2.0F * juce::MathConstants<float>::pi;
    }
    while (delta < -juce::MathConstants<float>::pi) {
        delta += 2.0F * juce::MathConstants<float>::pi;
    }
    state.grabAngleRadians = currentAngle;

    const float radiusFromCentre = std::sqrt(dxC * dxC + dyC * dyC);
    if (radiusFromCentre > 26.0F) {
        updated.set_angle_radians(updated.angle_radians() + delta);
    }

    // Position: the module follows the finger, keeping the offset that
    // was present when it was grabbed.
    const float dx = (position.x - state.grabOffset.x) - centre.x;
    const float dy = (position.y - state.grabOffset.y) - centre.y;
    updated.set_position(juce::jlimit(-1.0F, 1.0F, dx / tableRadius),
                         juce::jlimit(-1.0F, 1.0F, dy / tableRadius));

    scene_.UpsertObject(updated);
    state.lastPosition = position;
    repaintWithRateLimit();
}

void MainComponent::endMultiTouchPointer(int pointerId)
{
    multiTouchPointers_.erase(pointerId);

    if (primaryPointerId_ == pointerId) {
        // The primary pointer is gone: the next pointer press becomes
        // the new primary one. Fingers that are still down keep their
        // module under multi-touch control until they lift.
        primaryPointerId_ = -1;
    }
}
