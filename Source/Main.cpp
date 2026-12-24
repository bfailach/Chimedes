#include <juce_gui_extra/juce_gui_extra.h>

#include "BinaryData.h"

#include "ui/ChimedesLookAndFeel.h"
#include "ui/MainComponent.h"
#include "ui/Theme.h"
#include "ui/WindowStyle.h"

class ChimedesApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override          { return true; }

    void initialise (const juce::String& commandLine) override
    {
        // The theme applies to the whole app, including menus and pop-ups.
        juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);
        mainWindow = std::make_unique<MainWindow> (getApplicationName());

        // Double-clicking a .chimedes file: the system passes its path as an argument.
        const auto path = commandLine.unquoted().trim();
        if (path.isNotEmpty() && juce::File::isAbsolutePath (path))
            if (auto* content = mainContent())
                content->openFile (juce::File (path));
    }

    void shutdown() override
    {
        mainWindow = nullptr;
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

    void systemRequestedQuit() override
    {
        // With unsaved changes, ask first.
        if (auto* content = mainContent())
            content->confirmDiscardChanges ([] { juce::JUCEApplication::getInstance()->quit(); });
        else
            quit();
    }

    chimedes::ui::MainComponent* mainContent() const
    {
        return mainWindow != nullptr ? dynamic_cast<chimedes::ui::MainComponent*> (mainWindow->getContentComponent())
                                     : nullptr;
    }

private:
    class MainWindow : public juce::DocumentWindow
    {
    public:
        explicit MainWindow (const juce::String& name)
            : DocumentWindow (name, chimedes::ui::theme::background, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new chimedes::ui::MainComponent(), true);
            setResizable (true, true);
            setResizeLimits (minWidth, minHeight, 32768, 32768);

            // On a small screen the window starts as large as fits.
            auto width = getWidth(), height = getHeight();
            if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            {
                width = std::max (minWidth, std::min (width, juce::roundToInt (display->userBounds.getWidth()) - 40));
                height = std::max (minHeight, std::min (height, juce::roundToInt (display->userBounds.getHeight()) - 60));
            }
            centreWithSize (width, height);
            if (auto* content = dynamic_cast<chimedes::ui::MainComponent*> (getContentComponent()))
                content->frameEditor();   // the opening graph, at the final size
            setVisible (true);
            chimedes::ui::applyDarkTitleBar (*this);  // after setVisible: needs the native window

           #if JUCE_LINUX || JUCE_BSD
            // Windows and macOS take the icon from the executable or the app bundle;
            // on Linux the window needs it set by hand.
            if (auto* peer = getPeer())
                peer->setIcon (juce::ImageCache::getFromMemory (BinaryData::chimedesicon256_png,
                                                                BinaryData::chimedesicon256_pngSize));
           #endif
        }

        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }

    private:
        // Below this the floating panels would cover each other.
        static constexpr int minWidth = 1000;
        static constexpr int minHeight = 640;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
    };

    chimedes::ui::ChimedesLookAndFeel lookAndFeel;  // must outlive the window
    std::unique_ptr<MainWindow> mainWindow;
};

START_JUCE_APPLICATION (ChimedesApplication)
