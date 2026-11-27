#pragma once

#include <juce_graphics/juce_graphics.h>

#include <memory>
#include <vector>

#include "core/Scene.h"

namespace soundtable::ui {

// One entry of the module palette. The data comes from the original
// Reactable types.xml (shipped inside reactableresources.zip), i.e. the
// same file that defines the body shapes and colours of the original
// mobile app.
struct ModulePaletteEntry {
    juce::String name;           // e.g. "Oscillator"
    juce::String shape;          // atlas sprite: square55, circle60, ...
    juce::Colour colour;         // body colour as in types.xml
    juce::String defaultSubtype; // e.g. "sine"
    juce::String iconId;         // atlas icon id, e.g. "oscillator"
};

// Parses the original types.xml into palette entries. Returns an empty
// vector when the file cannot be read.
std::vector<ModulePaletteEntry> LoadModulePalette(const juce::File& typesXmlFile);

// Creates a ready-to-use module for a palette entry. The module gets the
// colour and the default subtype from the original definition.
std::unique_ptr<soundtable::AudioModule> CreateModuleForPaletteEntry(
    const ModulePaletteEntry& entry,
    const std::string& moduleId);

}  // namespace soundtable::ui
