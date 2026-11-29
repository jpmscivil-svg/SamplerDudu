// X-14 throwaway: portable standalone feasibility. Writes portable_probe_log.txt next to the exe.
#include <juce_gui_basics/juce_gui_basics.h>
class App : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "DuduPortableProbe"; }
    const juce::String getApplicationVersion() override { return "0.0.1"; }
    void initialise (const juce::String&) override
    {
        auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
        auto dir = exe.getParentDirectory();
        const bool portable = dir.getChildFile ("portable").existsAsFile();
        auto dataDir = portable ? dir.getChildFile ("data") : juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("DuduPortableProbe");
        const bool created = dataDir.createDirectory().wasOk();
        auto settings = dataDir.getChildFile ("settings.json");
        const bool wrote = settings.replaceWithText ("{\"lastRun\":\"" + juce::Time::getCurrentTime().toISO8601 (true) + "\"}");
        juce::String rep;
        rep << "exe=" << exe.getFullPathName() << "\nportableMarker=" << (int) portable << "\ndataDir=" << dataDir.getFullPathName()
            << "\ndataDirCreated=" << (int) created << "\nsettingsWritten=" << (int) wrote << "\nexeDirWritable=" << (int) dir.hasWriteAccess()
            << "\nuser=" << juce::SystemStats::getLogonName() << "\nos=" << juce::SystemStats::getOperatingSystemName()
            << "\ncpu=" << juce::SystemStats::getCpuModel() << " cores=" << juce::SystemStats::getNumPhysicalCpus() << "/" << juce::SystemStats::getNumCpus()
            << "\nramMB=" << juce::SystemStats::getMemorySizeInMegabytes() << "\ntime=" << juce::Time::getCurrentTime().toISO8601 (true) << "\n";
        (portable ? dir : dataDir).getChildFile ("portable_probe_log.txt").replaceWithText (rep);
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "DuduPortableProbe", rep, "Close", nullptr,
                                                juce::ModalCallbackFunction::create ([] (int) { juce::JUCEApplication::quit(); }));
    }
    void shutdown() override {}
};
START_JUCE_APPLICATION (App)
