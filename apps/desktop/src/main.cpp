#include "MainWindow.hpp"
#include "mastercraft/common/logger.hpp"

#include <memory>

class MastercraftStudioApplication : public juce::JUCEApplication {
public:
    const juce::String getApplicationName() override { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise(const juce::String& commandLine) override {
        mastercraft::common::Logger::instance().info("App", "Starting MASTERCRAFT Studio v0.1.0");
        mainWindow_ = std::make_unique<MainWindow>(getApplicationName());

        if (commandLine.contains("--smoke-test")) {
            mastercraft::common::Logger::instance().info("App", "Smoke test mode: quitting cleanly.");
            quit();
        }
    }

    void shutdown() override {
        mainWindow_.reset();
        mastercraft::common::Logger::instance().info("App", "MASTERCRAFT Studio shutdown complete.");
    }

    void systemRequestedQuit() override {
        quit();
    }

private:
    std::unique_ptr<MainWindow> mainWindow_;
};

START_JUCE_APPLICATION(MastercraftStudioApplication)
