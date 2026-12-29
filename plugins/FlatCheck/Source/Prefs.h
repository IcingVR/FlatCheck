#pragma once

// FlatCheck - settings for the whole computer: look, saved headphones, last setup.

#include <juce_data_structures/juce_data_structures.h>

namespace flat
{
class Prefs : public juce::ChangeBroadcaster
{
public:
    Prefs()
    {
        // Tests point this somewhere else so they never touch real settings.
        const auto custom = juce::SystemStats::getEnvironmentVariable ("FLATCHECK_SETTINGS_DIR", {});
        auto folder = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
       #if JUCE_MAC
        folder = folder.getChildFile ("Application Support");
       #endif
        folder = custom.isNotEmpty() ? juce::File (custom) : folder.getChildFile ("FlatCheck");

        juce::PropertiesFile::Options o;
        o.millisecondsBeforeSaving = 800;
        o.storageFormat = juce::PropertiesFile::storeAsXML;
        file = std::make_unique<juce::PropertiesFile> (folder.getChildFile ("settings.xml"), o);
    }

    juce::String get (const juce::String& key, const juce::String& fallback) const  { return file->getValue (key, fallback); }

    void set (const juce::String& key, const juce::String& value)
    {
        if (file->getValue (key, "\n") == value) return;
        file->setValue (key, value);
        sendChangeMessage();
    }

    juce::StringArray savedHeadphones() const       { return juce::StringArray::fromLines (get ("saved", {})); }
    bool isSaved (const juce::String& name) const   { return savedHeadphones().contains (name); }
    void toggleSaved (const juce::String& name)
    {
        auto s = savedHeadphones();
        s.removeEmptyStrings();
        if (s.contains (name)) s.removeString (name); else s.add (name);
        set ("saved", s.joinIntoString ("\n"));
    }

    void flush()                                    { file->saveIfNeeded(); }

private:
    std::unique_ptr<juce::PropertiesFile> file;
};
}