#pragma once

#include <JuceHeader.h>

#ifndef VR_VERSION_STRING
 #define VR_VERSION_STRING "1.0.0"
#endif
#ifndef VR_UPDATE_REPO
 #define VR_UPDATE_REPO "" // "owner/repo" on GitHub; set by the build
#endif

/** Looks for a newer release of Vocal Realm on GitHub (at most once a day, in the background). */
class UpdateChecker
{
public:
    struct Info
    {
        juce::String version, downloadUrl;
    };

    ~UpdateChecker() { alive.reset(); }

    static juce::String currentVersion() { return VR_VERSION_STRING; }

    /** True if version a is newer than version b ("1.2.0" > "1.1.9"). */
    static bool isNewer (const juce::String& a, const juce::String& b)
    {
        auto pa = juce::StringArray::fromTokens (a.trimCharactersAtStart ("vV"), ".", {});
        auto pb = juce::StringArray::fromTokens (b.trimCharactersAtStart ("vV"), ".", {});
        for (int i = 0; i < juce::jmax (pa.size(), pb.size()); ++i)
        {
            const int x = pa[i].getIntValue(), y = pb[i].getIntValue();
            if (x != y) return x > y;
        }
        return false;
    }

    void skipVersion (juce::PropertiesFile& settings, const juce::String& v)
    {
        settings.setValue ("skipVersion", v);
        settings.saveIfNeeded();
    }

    /** Calls onFound on the message thread if an update the user hasn't dismissed exists. */
    void checkIfDue (juce::PropertiesFile& settings, std::function<void (Info)> onFound)
    {
        const juce::String repo (VR_UPDATE_REPO);
        if (repo.isEmpty())
            return;

        // show what we already know straight away
        const Info known { settings.getValue ("latestVersion"), settings.getValue ("latestUrl") };
        if (isNewer (known.version, currentVersion()) && known.version != settings.getValue ("skipVersion"))
            onFound (known);

        const auto now = juce::Time::currentTimeMillis();
        if (now - settings.getValue ("lastUpdateCheck", "0").getLargeIntValue() < 20LL * 3600 * 1000)
            return;
        settings.setValue ("lastUpdateCheck", juce::String (now));
        settings.saveIfNeeded();

        std::weak_ptr<int> weak = alive;
        juce::Thread::launch ([weak, repo, &settings, onFound]
        {
            const juce::URL url ("https://api.github.com/repos/" + repo + "/releases/latest");
            auto stream = url.createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                     .withConnectionTimeoutMs (6000)
                                                     .withExtraHeaders ("User-Agent: VocalRealm\r\nAccept: application/vnd.github+json"));
            if (stream == nullptr)
                return;

            const auto json = juce::JSON::parse (stream->readEntireStreamAsString());
            Info info;
            info.version = json["tag_name"].toString().trimCharactersAtStart ("vV");
            info.downloadUrl = json["html_url"].toString();
            if (auto* assets = json["assets"].getArray())
                for (auto& a : *assets)
                    if (a["name"].toString().endsWithIgnoreCase (".zip"))
                        info.downloadUrl = a["browser_download_url"].toString();

            if (info.version.isEmpty())
                return;

            juce::MessageManager::callAsync ([weak, info, &settings, onFound]
            {
                if (weak.expired()) return;
                settings.setValue ("latestVersion", info.version);
                settings.setValue ("latestUrl", info.downloadUrl);
                settings.saveIfNeeded();
                if (isNewer (info.version, currentVersion()) && info.version != settings.getValue ("skipVersion"))
                    onFound (info);
            });
        });
    }

private:
    std::shared_ptr<int> alive = std::make_shared<int> (0);
};
