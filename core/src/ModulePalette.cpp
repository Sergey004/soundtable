#include "ModulePalette.h"

#include "core/AudioModules.h"

namespace soundtable::ui {

namespace {

juce::Colour colourFromTypeXml(const juce::String& hex)
{
    // types.xml stores colours as RRGGBB without a leading alpha.
    const auto value = hex.trim().toLowerCase();
    if (value.length() != 6) {
        return juce::Colours::white;
    }

    auto hexDigit = [] (juce::juce_wchar c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
        if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
        return -1;
    };

    int rgb = 0;
    for (int i = 0; i < 6; ++i) {
        const auto digit = hexDigit(value[i]);
        if (digit < 0) {
            return juce::Colours::white;
        }
        rgb = (rgb << 4) | digit;
    }

    return juce::Colour(static_cast<juce::uint8>((rgb >> 16) & 0xFF),
                        static_cast<juce::uint8>((rgb >> 8) & 0xFF),
                        static_cast<juce::uint8>(rgb & 0xFF));
}

juce::String iconIdForTypeName(const juce::String& typeName)
{
    const auto lower = typeName.toLowerCase();

    if (lower == "input") {
        return "input1";
    }
    if (lower == "output") {
        // The master output has no icon, only the small circle body.
        return {};
    }
    if (lower == "waveshaper") {
        return "waveshaper";
    }

    return lower;
}

}  // namespace

std::vector<ModulePaletteEntry> LoadModulePalette(const juce::File& typesXmlFile)
{
    std::vector<ModulePaletteEntry> entries;

    if (!typesXmlFile.existsAsFile()) {
        return entries;
    }

    const auto xml = juce::XmlDocument::parse(typesXmlFile);
    if (xml == nullptr ||
        !xml->getTagName().equalsIgnoreCase("reactabletypes")) {
        return entries;
    }

    const auto* typesElement = xml->getChildByName("types");
    if (typesElement == nullptr) {
        return entries;
    }

    for (const auto* typeElement : typesElement->getChildWithTagNameIterator("type")) {
        ModulePaletteEntry entry;
        entry.name = typeElement->getStringAttribute("name").trim();
        if (entry.name.isEmpty()) {
            continue;
        }

        entry.shape = typeElement->getStringAttribute("shape").trim();
        entry.colour = colourFromTypeXml(typeElement->getStringAttribute("color"));
        entry.iconId = iconIdForTypeName(entry.name);

        // The subtype marked as default wins, otherwise the first one.
        for (const auto* subtype : typeElement->getChildWithTagNameIterator("subtype")) {
            const auto subtypeName = subtype->getStringAttribute("name").trim();
            if (entry.defaultSubtype.isEmpty()) {
                entry.defaultSubtype = subtypeName;
            }
            if (subtype->getStringAttribute("default").trim() == "1" &&
                !subtypeName.isEmpty()) {
                entry.defaultSubtype = subtypeName;
                break;
            }
        }

        entries.push_back(entry);
    }

    return entries;
}

std::unique_ptr<soundtable::AudioModule> CreateModuleForPaletteEntry(
    const ModulePaletteEntry& entry,
    const std::string& moduleId)
{
    std::unique_ptr<soundtable::AudioModule> module;

    const auto name = entry.name.toLowerCase();

    if (name == "oscillator") {
        module = std::make_unique<soundtable::OscillatorModule>(moduleId);
    } else if (name == "filter") {
        module = std::make_unique<soundtable::FilterModule>(moduleId);
    } else if (name == "loop") {
        module = std::make_unique<soundtable::LoopModule>(moduleId);
    } else if (name == "tempo") {
        module = std::make_unique<soundtable::TempoModule>(moduleId);
    } else if (name == "sampleplay") {
        module = std::make_unique<soundtable::SampleplayModule>(moduleId);
    } else if (name == "modulator") {
        module = std::make_unique<soundtable::ModulatorModule>(moduleId);
    } else if (name == "waveshaper") {
        module = std::make_unique<soundtable::WaveShaperModule>(moduleId);
    } else if (name == "delay") {
        module = std::make_unique<soundtable::DelayModule>(moduleId);
    } else if (name == "input") {
        module = std::make_unique<soundtable::InputModule>(moduleId);
    } else if (name == "lfo") {
        module = std::make_unique<soundtable::LfoModule>(moduleId);
    } else if (name == "sequencer") {
        module = std::make_unique<soundtable::SequencerModule>(moduleId);
    } else if (name == "tonalizer") {
        module = std::make_unique<soundtable::TonalizerModule>(moduleId);
    } else if (name == "volume") {
        module = std::make_unique<soundtable::VolumeModule>(moduleId);
    } else if (name == "accelerometer") {
        module = std::make_unique<soundtable::AccelerometerModule>(moduleId);
    } else if (name == "output") {
        module = std::make_unique<soundtable::OutputModule>(moduleId);
    } else {
        return nullptr;
    }

    if (module == nullptr) {
        return nullptr;
    }

    // Apply the original colour and the default subtype.
    module->OverrideColour(0xFF000000U | (static_cast<std::uint32_t>(
                           entry.colour.getRed()) << 16) |
                           (static_cast<std::uint32_t>(
                               entry.colour.getGreen()) << 8) |
                           static_cast<std::uint32_t>(entry.colour.getBlue()));

    if (!entry.defaultSubtype.isEmpty()) {
        module->set_mode(entry.defaultSubtype.toStdString());
    }

    return module;
}

}  // namespace soundtable::ui
