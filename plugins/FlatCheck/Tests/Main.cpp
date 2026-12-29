// FlatCheck tests. Run with no arguments for everything, or name the groups:
//   FlatCheckTests data parser sound
#include <juce_events/juce_events.h>
#include <iostream>

struct Printer : juce::UnitTestRunner
{
    void logMessage (const juce::String& s) override { std::cout << s << std::endl; }
};

int main (int argc, char* argv[])
{
    // Never touch the real settings file.
    const auto temp = juce::File::createTempFile ("flatcheck");
   #if JUCE_WINDOWS
    _putenv_s ("FLATCHECK_SETTINGS_DIR", temp.getFullPathName().toRawUTF8());
   #else
    setenv ("FLATCHECK_SETTINGS_DIR", temp.getFullPathName().toRawUTF8(), 1);
   #endif

    juce::ScopedJuceInitialiser_GUI juceIsReady;    // a message loop object only, no windows
    Printer runner;
    runner.setAssertOnFailure (false);

    int failed = 0, passed = 0;
    const auto count = [&]                          // the runner forgets each group when the next one starts
    {
        for (int i = 0; i < runner.getNumResults(); ++i)
        {
            failed += runner.getResult (i)->failures;
            passed += runner.getResult (i)->passes;
        }
    };

    if (argc < 2)
    {
        runner.runAllTests (1234);
        count();
    }
    for (int i = 1; i < argc; ++i)
    {
        if (juce::UnitTest::getTestsInCategory (argv[i]).isEmpty())
        {
            std::cout << "No test group called " << argv[i] << std::endl;
            return 2;
        }
        runner.runTestsInCategory (argv[i], 1234);
        count();
    }

    std::cout << "\nTOTAL: " << passed << " checks passed, " << failed << " failed" << std::endl;
    return failed == 0 && passed > 0 ? 0 : 1;
}