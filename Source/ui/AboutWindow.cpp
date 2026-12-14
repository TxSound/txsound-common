#include "AboutWindow.h"
#include "TXLookAndFeel.h"
#include "TxCommonData.h"
#include "TxEdition.h"

#if JUCE_WINDOWS
 #include <process.h>
 #define TX_GETPID _getpid
#else
 #include <unistd.h>
 #define TX_GETPID getpid
#endif

namespace tx
{
namespace
{
    constexpr const char* kHide = "aboutHide";          // «No volver a mostrar»
    constexpr const char* kShownPid = "aboutShownPid";  // proceso del host en el que ya se abrio sola

    std::unique_ptr<juce::PropertiesFile> openSettings()
    {
        juce::PropertiesFile::Options o;
        o.storageFormat = juce::PropertiesFile::storeAsXML;
        o.millisecondsBeforeSaving = -1;                 // se guarda a mano, al momento
        return std::make_unique<juce::PropertiesFile> (sharedSettingsFile(), o);
    }

    juce::String fill (juce::String s, const juce::String& key, const juce::String& value)
    {
        return s.replace ("{" + key + "}", value);
    }

    // Cada DLL tiene su copia: evita que varias instancias del mismo plugin la abran a la vez
    std::atomic<bool> openedInThisModule { false };

    class AboutComponent : public juce::Component
    {
    public:
        AboutComponent (const juce::String& productName, const juce::String& version)
        {
            // Edicion Pro: ventana de version, sin el texto de «plugins para aprender» ni la casilla
            title.setText (kPro ? productName : commonText ("about_title"), juce::dontSendNotification);
            title.setFont (juce::FontOptions (21.0f, juce::Font::bold));
            title.setColour (juce::Label::textColourId, txui::accent);
            addAndMakeVisible (title);

            juce::String body;
            if (kPro)
                body = commonText ("about_pro");
            else
                for (auto& line : *commonText()["about_lines"].getArray())
                    body << (body.isEmpty() ? "" : "\n\n") << line.toString();
            text.setMultiLine (true);
            text.setReadOnly (true);
            text.setCaretVisible (false);
            text.setScrollbarsShown (false);
            text.setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
            text.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
            text.setColour (juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
            text.setColour (juce::TextEditor::textColourId, txui::text);
            text.setFont (juce::FontOptions (16.0f));
            text.setText (body, false);
            addAndMakeVisible (text);

            juce::String using_ = fill (commonText ("about_using"), "plugin", productName);
            if (version.isNotEmpty())
                using_ << " · " << fill (commonText ("about_version"), "version", version);
            plugin.setText (using_, juce::dontSendNotification);
            plugin.setFont (juce::FontOptions (13.0f));
            plugin.setColour (juce::Label::textColourId, txui::dim);
            addAndMakeVisible (plugin);

            dontShow.setButtonText (commonText ("about_dont_show"));
            dontShow.setToggleState (! aboutShouldOpenAutomatically(), juce::dontSendNotification);
            dontShow.onClick = [this]
            {
                auto s = openSettings();
                s->setValue (kHide, dontShow.getToggleState());
                s->saveIfNeeded();
            };
            if (! kPro)
                addAndMakeVisible (dontShow);

            close.setButtonText (commonText ("about_close"));
            close.onClick = [this]
            {
                if (auto* w = findParentComponentOfClass<juce::DialogWindow>())
                    w->exitModalState (0);
            };
            addAndMakeVisible (close);

            setSize (600, kPro ? 220 : 300);
        }

        void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff1b1f24)); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (24, 20);
            title.setBounds (r.removeFromTop (32));
            r.removeFromTop (10);
            auto bottom = r.removeFromBottom (32);
            close.setBounds (bottom.removeFromRight (110));
            dontShow.setBounds (bottom.removeFromLeft (240));
            r.removeFromBottom (8);
            plugin.setBounds (r.removeFromBottom (20));
            r.removeFromBottom (6);
            text.setBounds (r);
        }

    private:
        juce::Label title, plugin;
        juce::TextEditor text;
        juce::ToggleButton dontShow;
        juce::TextButton close;
    };
} // namespace

juce::File sharedSettingsFile()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
               .getChildFile ("TxSound").getChildFile ("TxSound.settings");
}

juce::var commonText()
{
    static const juce::var root = juce::JSON::parse (juce::String::fromUTF8 (TxCommonData::es_json, TxCommonData::es_jsonSize));
    return root;
}

juce::String commonText (const char* key)
{
    return commonText()[juce::Identifier (key)].toString();
}

bool aboutShouldOpenAutomatically()
{
    return ! openSettings()->getBoolValue (kHide, false);
}

juce::DialogWindow* showAboutWindow (juce::Component& around, juce::LookAndFeel& lnf,
                                     const juce::String& productName, const juce::String& version)
{
    auto* content = new AboutComponent (productName, version);
    content->setLookAndFeel (&lnf);
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (content);
    o.dialogTitle = productName + " · " + commonText (kPro ? "about_pro_window_title" : "about_window_title");
    o.dialogBackgroundColour = juce::Colour (0xff1b1f24);
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.componentToCentreAround = &around;
    return o.launchAsync();
}

//==============================================================================
AboutButton::AboutButton()
   #if defined (JucePlugin_Name) && defined (JucePlugin_VersionString)
    : AboutButton (JucePlugin_Name, JucePlugin_VersionString)
   #elif defined (JucePlugin_Name)
    : AboutButton (JucePlugin_Name, {})
   #else
    : AboutButton ("TxSound", {})
   #endif
{
}

AboutButton::AboutButton (const juce::String& productName, const juce::String& v)
    : product (productName), version (v)
{
    setButtonText ("i");
    setTooltip (commonText (kPro ? "about_pro_button_tooltip" : "about_button_tooltip"));
    setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2a2f36));
    onClick = [this] { open(); };
}

AboutButton::~AboutButton()
{
    // Si se cierra el editor (o se descarga el plugin) con la ventana abierta, se cierra con el
    delete window.getComponent();
}

void AboutButton::open()
{
    if (window != nullptr)
    {
        window->toFront (true);
        return;
    }
    auto* around = getTopLevelComponent();
    window = showAboutWindow (around != nullptr ? *around : *this, getLookAndFeel(), product, version);
}

void AboutButton::parentHierarchyChanged()
{
    juce::TextButton::parentHierarchyChanged();
    if (! kPro && autoOpen && ! firstOpenScheduled && getParentComponent() != nullptr)
        scheduleFirstOpen();
}

void AboutButton::scheduleFirstOpen()
{
    firstOpenScheduled = true;
    if (! openedInThisModule.load())
    {
        triesLeft = 24;          // se espera hasta ~6 s a que el host muestre el editor
        startTimer (250);
    }
}

void AboutButton::timerCallback()
{
    if (! autoOpen || openedInThisModule.load() || --triesLeft < 0)
    {
        stopTimer();
        return;
    }
    if (! isShowing())
        return;

    stopTimer();
    openedInThisModule = true;
    auto s = openSettings();
    const int pid = (int) TX_GETPID();
    // El usuario no la quiere, u otro plugin de la suite ya la ha abierto en este mismo host
    if (s->getBoolValue (kHide, false) || s->getIntValue (kShownPid, -1) == pid)
        return;
    s->setValue (kShownPid, pid);
    s->saveIfNeeded();
    open();
}

} // namespace tx
