#pragma once

#include <JuceHeader.h>

#ifndef VR_VERSION_STRING
 #define VR_VERSION_STRING "1.0.0"
#endif
#ifndef VR_UPDATE_REPO
 #define VR_UPDATE_REPO "" // "owner/repo" on GitHub; set by the build
#endif

/** Finds new releases of Vocal Realm on GitHub and installs them.
    - checkIfDue: quiet check at most once a day (shows the banner)
    - checkNow:   the UPDATES button
    - install:    downloads the release and replaces the VST3 and AU in the user's plug-in folders */
class UpdateChecker
{
public:
    struct Info
    {
        juce::String version, downloadUrl, pageUrl;
        bool isValid() const { return version.isNotEmpty(); }
    };

    ~UpdateChecker() { alive.reset(); }

    static juce::String currentVersion() { return VR_VERSION_STRING; }
    static juce::String repo()           { return VR_UPDATE_REPO; }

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

    /** Reads a GitHub "latest release" JSON answer. */
    static Info parseRelease (const juce::String& json)
    {
        const auto v = juce::JSON::parse (json);
        Info info;
        info.version = v["tag_name"].toString().trimCharactersAtStart ("vV");
        info.pageUrl = v["html_url"].toString();
        info.downloadUrl = info.pageUrl;
        if (auto* assets = v["assets"].getArray())
            for (auto& a : *assets)
                if (a["name"].toString().endsWithIgnoreCase (".zip"))
                    info.downloadUrl = a["browser_download_url"].toString();
        return info;
    }

    void skipVersion (juce::PropertiesFile& settings, const juce::String& v)
    {
        settings.setValue ("skipVersion", v);
        settings.saveIfNeeded();
    }

    /** Quiet daily check. Calls onFound on the message thread if an update the user hasn't dismissed exists. */
    void checkIfDue (juce::PropertiesFile& settings, std::function<void (Info)> onFound)
    {
        if (repo().isEmpty())
            return;

        const Info known { settings.getValue ("latestVersion"), settings.getValue ("latestUrl"), settings.getValue ("latestPage") };
        if (isNewer (known.version, currentVersion()) && known.version != settings.getValue ("skipVersion"))
            onFound (known);

        const auto now = juce::Time::currentTimeMillis();
        if (now - settings.getValue ("lastUpdateCheck", "0").getLargeIntValue() < 20LL * 3600 * 1000)
            return;

        check (settings, [&settings, onFound] (Info info, bool ok)
        {
            if (ok && isNewer (info.version, currentVersion()) && info.version != settings.getValue ("skipVersion"))
                onFound (info);
        });
    }

    /** The UPDATES button: always asks GitHub right now. done(info, ok) runs on the message thread;
        ok is false if GitHub couldn't be reached. */
    void checkNow (juce::PropertiesFile& settings, std::function<void (Info, bool ok)> done)
    {
        if (repo().isEmpty())
        {
            done ({}, false);
            return;
        }
        check (settings, std::move (done));
    }

    /** Downloads the release zip and installs it. Progress (0..1) and done run on the message thread. */
    void install (const Info& info, std::function<void (float)> progress, std::function<void (bool ok, juce::String message)> done)
    {
        std::weak_ptr<int> weak = alive;
        juce::Thread::launch ([weak, info, progress, done]
        {
            juce::String message;
            const bool ok = downloadAndInstall (info, message, [weak, progress] (float p)
            {
                juce::MessageManager::callAsync ([weak, progress, p] { if (! weak.expired() && progress) progress (p); });
            });
            juce::MessageManager::callAsync ([weak, done, ok, message] { if (! weak.expired() && done) done (ok, message); });
        });
    }

    static juce::File vst3Folder()      { return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Audio/Plug-Ins/VST3"); }
    static juce::File auFolder()        { return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Audio/Plug-Ins/Components"); }
    static juce::File workFolder()      { return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("VocalRealmUpdate"); }

    /** Unzips a release and copies the plug-ins into place. Public so it can be tested. */
    static bool installFromZip (const juce::File& zip, const juce::File& work, const juce::File& vst3Dir, const juce::File& auDir,
                                juce::String& message)
    {
        const auto unpacked = work.getChildFile ("unpacked");
        unpacked.deleteRecursively();
        unpacked.createDirectory();

        if (! unzip (zip, unpacked))
        {
            message = "The download could not be opened.";
            return false;
        }

        auto find = [&unpacked] (const juce::String& pattern) -> juce::File
        {
            for (auto& f : unpacked.findChildFiles (juce::File::findDirectories, true, pattern))
                if (! f.getFullPathName().contains ("__MACOSX"))
                    return f;
            return {};
        };
        const auto newVst3 = find ("Vocal Realm.vst3");
        const auto newAu = find ("Vocal Realm.component");
        if (! newVst3.isDirectory())
        {
            message = "The download didn't contain the plugin.";
            return false;
        }

        if (! replaceBundle (newVst3, vst3Dir.getChildFile (newVst3.getFileName())))
        {
            message = "Couldn't write to " + vst3Dir.getFullPathName();
            return false;
        }
        if (newAu.isDirectory())
            replaceBundle (newAu, auDir.getChildFile (newAu.getFileName()));

       #if JUCE_MAC
        // make macOS notice the new Audio Unit
        juce::ChildProcess cp;
        if (cp.start (juce::StringArray { "/usr/bin/killall", "-9", "AudioComponentRegistrar" }))
            cp.waitForProcessToFinish (5000);
       #endif

        unpacked.deleteRecursively();
        return true;
    }

private:
    void check (juce::PropertiesFile& settings, std::function<void (Info, bool)> done)
    {
        settings.setValue ("lastUpdateCheck", juce::String (juce::Time::currentTimeMillis()));
        settings.saveIfNeeded();

        std::weak_ptr<int> weak = alive;
        const auto r = repo();
        juce::Thread::launch ([weak, r, &settings, done]
        {
            Info info;
            bool ok = false;
            const juce::URL url ("https://api.github.com/repos/" + r + "/releases/latest");
            if (auto stream = url.createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                         .withConnectionTimeoutMs (8000)
                                                         .withExtraHeaders ("User-Agent: VocalRealm\r\nAccept: application/vnd.github+json")))
            {
                info = parseRelease (stream->readEntireStreamAsString());
                ok = info.isValid();
            }

            juce::MessageManager::callAsync ([weak, info, ok, &settings, done]
            {
                if (weak.expired()) return;
                if (ok)
                {
                    settings.setValue ("latestVersion", info.version);
                    settings.setValue ("latestUrl", info.downloadUrl);
                    settings.setValue ("latestPage", info.pageUrl);
                    settings.saveIfNeeded();
                }
                done (info, ok);
            });
        });
    }

    static bool downloadAndInstall (const Info& info, juce::String& message, std::function<void (float)> progress)
    {
        if (! info.downloadUrl.endsWithIgnoreCase (".zip"))
        {
            message = "This release has no download attached yet. Try again in a few minutes.";
            return false;
        }

        const auto work = workFolder();
        work.createDirectory();
        const auto zip = work.getChildFile ("VocalRealm-" + info.version + ".zip");
        zip.deleteFile();

        // download (GitHub redirects to its file servers; JUCE follows the redirects)
        {
            int status = 0;
            auto in = juce::URL (info.downloadUrl).createInputStream (
                juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                    .withConnectionTimeoutMs (15000)
                    .withNumRedirectsToFollow (10)
                    .withStatusCode (&status)
                    .withExtraHeaders ("User-Agent: VocalRealm"));
            if (in == nullptr || (status != 0 && status != 200))
            {
                message = "Couldn't download the update. Check your internet connection.";
                return false;
            }

            juce::FileOutputStream out (zip);
            if (! out.openedOk())
            {
                message = "Couldn't save the download.";
                return false;
            }

            const auto total = in->getTotalLength();
            juce::HeapBlock<char> buf (65536);
            juce::int64 got = 0;
            for (;;)
            {
                const int n = in->read (buf, 65536);
                if (n <= 0) break;
                out.write (buf, (size_t) n);
                got += n;
                if (total > 0 && progress) progress ((float) got / (float) total * 0.9f);
            }
            out.flush();
            if (got < 1000)
            {
                message = "The download was incomplete. Please try again.";
                return false;
            }
        }

        if (progress) progress (0.92f);
        const bool ok = installFromZip (zip, work, vst3Folder(), auFolder(), message);
        zip.deleteFile();
        if (progress) progress (1.0f);
        if (ok)
            message = "Vocal Realm " + info.version + " is installed. Restart Ableton (or your DAW) to use it.";
        return ok;
    }

    static bool unzip (const juce::File& zip, const juce::File& dest)
    {
       #if JUCE_MAC
        // ditto keeps the plug-in bundles exactly as built (permissions, signatures)
        juce::ChildProcess cp;
        if (cp.start (juce::StringArray { "/usr/bin/ditto", "-x", "-k", zip.getFullPathName(), dest.getFullPathName() }))
        {
            cp.waitForProcessToFinish (120000);
            if (cp.getExitCode() == 0)
                return true;
        }
       #endif
        juce::ZipFile zf (zip);
        return zf.getNumEntries() > 0 && zf.uncompressTo (dest, true).wasOk();
    }

    static bool replaceBundle (const juce::File& from, const juce::File& to)
    {
        to.getParentDirectory().createDirectory();
        to.deleteRecursively(); // a running copy keeps working until the DAW restarts
       #if JUCE_MAC
        juce::ChildProcess cp;
        if (cp.start (juce::StringArray { "/usr/bin/ditto", from.getFullPathName(), to.getFullPathName() }))
        {
            cp.waitForProcessToFinish (60000);
            if (cp.getExitCode() == 0 && to.isDirectory())
            {
                juce::ChildProcess x;
                if (x.start (juce::StringArray { "/usr/bin/xattr", "-dr", "com.apple.quarantine", to.getFullPathName() }))
                    x.waitForProcessToFinish (10000);
                return true;
            }
        }
       #endif
        return from.copyDirectoryTo (to) && to.isDirectory();
    }

    std::shared_ptr<int> alive = std::make_shared<int> (0);
};
