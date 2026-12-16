#pragma once
// The VibeOrgan Studio window: the Voices, Stops, Organ and MIDI Offline workspaces, the
// shared audition transport and keyboard, and the editors. Presentation only, as in the
// Windows Tcl/Tk interface (ui/studio.tcl and ui/editors.tcl): every document operation,
// MIDI scheduling and DSP goes through the Session commands.
#include "StudioSession.h"
#include "Widgets.h"

#include <QPointer>
#include <QWidget>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

class QApplication;
class QCheckBox;
class QComboBox;
class QGroupBox;
class QGridLayout;
class QLabel;
class QProgressBar;
class QPushButton;
class QScrollArea;
class QTabWidget;
class QTimer;
class QVBoxLayout;

namespace studio::gui {
// The monochrome Studio theme (light editing surfaces, graphite bands and plots).
void applyTheme(QApplication& application);

class StudioWindow : public QWidget {
public:
    // examples: the folder the file dialogs start in (may be empty).
    StudioWindow(Session& session, std::string examples, QWidget* parent = nullptr);
    ~StudioWindow() override;

    // Questions and error reports; the tests replace them to run without a user.
    std::function<bool(const QString&)> confirm;
    std::function<void(const QString&)> showError;
    std::function<void(const QString&)> showInfo;
    // Answers a command in place of the session when it returns a value (tests only).
    std::function<std::optional<std::string>(const std::vector<std::string>&)> intercept;

    QString status() const;

protected:
    void closeEvent(QCloseEvent*) override;

private:
    friend struct StudioWindowTest;
    struct Aborted {};

    Session& session_;
    std::string examples_;

    // --- Commands ---
    // Runs a command; a failure is reported to the user and throws Aborted.
    std::string safe(const std::vector<std::string>& args);
    // Runs a command without reporting.
    std::string call(const std::vector<std::string>& args);
    // Runs an action from a button: errors go to the status line.
    void guard(const std::function<void()>& action);
    QPushButton* button(QLayout* layout, const QString& text, std::function<void()> action);
    void setStatus(const std::string& text);
    std::string fieldLookup(const std::string& kind, const std::string& path);
    std::vector<std::string> initialDirectory(const std::vector<std::string>& parts) const;
    QString openFile(const QString& title, const std::vector<std::string>& folder,
                     const QString& filter);
    QStringList openFiles(const QString& title, const std::vector<std::string>& folder,
                          const QString& filter);
    QString saveFile(const QString& title, const QString& suffix, const QString& filter);
    bool confirmReplace(const std::string& kind);
    Dialog* dialog(const std::string& key, const QString& title, int width, int height,
                   bool modal = false);
    QWidget* existing(const std::string& key) const;
    void destroyDialog(const std::string& key);

    // --- Main layout ---
    void buildHeader(QLayout*);
    void buildVoice(QWidget*);
    void buildStop(QWidget*);
    void buildOrgan(QWidget*);
    void buildMidi(QWidget*);
    void buildTransport(QVBoxLayout*);
    std::string currentWorkspace() const;
    void selectWorkspace(const std::string& workspace);
    void workspaceChanged();

    // --- Refresh ---
    void refreshAll();
    void refreshVoice();
    void refreshStop();
    void refreshRanks();
    void refreshOrgan();
    void refreshMidi();
    void halt();
    void invalidate() { halt(); }

    // --- Documents ---
    void openDoc(const std::string& kind, const std::string& extension);
    void saveDoc(const std::string& kind, const std::string& extension);

    // --- Voice workspace ---
    // Labelled sliders in the units of the Python Studio (voice_layout): the output level in
    // dB, the others in their own units. The slider snaps to the step of its parameter.
    struct VoiceRow {
        Entry* entry = nullptr;
        ValueSlider* slider = nullptr;
        double lo = 0, hi = 1, step = .01;
    };
    struct CharacterRow {
        Entry* entry = nullptr;
        ValueSlider* slider = nullptr;
        bool integer = false;
    };
    QComboBox* voiceModel_ = nullptr;
    QComboBox* voicePreset_ = nullptr;
    QComboBox* voiceFootage_ = nullptr;
    QLabel* voiceRange_ = nullptr;
    QGroupBox* voiceBox_ = nullptr;
    QWidget* voiceTermination_ = nullptr;
    QComboBox* voiceTerminationChoice_ = nullptr;
    QLabel* voiceDelay_ = nullptr;
    QWidget* voiceForm_ = nullptr;
    QGridLayout* voiceGrid_ = nullptr;
    QScrollArea* voiceScroll_ = nullptr;
    Entry* voiceNote_ = nullptr;
    QLabel* voiceTarget_ = nullptr;
    QPushButton* voicePlay_ = nullptr;
    QCheckBox* voiceFullTune_ = nullptr;
    // The embedded monitor: tuner, waveform, VibeVerb and pipe details.
    QTabWidget* voiceMonitor_ = nullptr;
    QLabel* voiceTuner_ = nullptr;
    QLabel* voiceDiagnostics_ = nullptr;
    QLabel* voiceScopeInfo_ = nullptr;
    QLabel* voiceRoom_ = nullptr;
    QLabel* voicePipeDetails_ = nullptr;
    QComboBox* voiceScopeMode_ = nullptr;
    QCheckBox* voiceScopeNormalize_ = nullptr;
    Sketch* voiceScope_ = nullptr;
    std::string voiceKind_, voiceParameterNote_;
    std::map<std::string, VoiceRow> voiceRows_;
    std::map<std::string, std::string> voiceValues_;
    std::map<std::string, CharacterRow> characterRows_;
    QPushButton* characterFactory_ = nullptr;
    QPushButton* characterNone_ = nullptr;
    Rows voicePresets_;
    // The registers shown for the selected model, and the last one loaded for each model.
    Rows voiceRegisters_;
    std::map<std::string, std::string> voiceLastRegister_;
    // The scope view: an analysis (Measure / scope), or the live signal while a note sounds.
    enum class ScopeView { None, Analysis, Live } scopeView_ = ScopeView::None;
    std::vector<double> analysisWave_, analysisHarmonics_;

    void initializeVoicePresets();
    void refreshVoicePreset();
    void chooseVoicePreset(int index);
    void showVoiceRegisters(const std::string& kind);
    void chooseVoiceModel();
    void refreshVoiceParameters(const std::string& note);
    void addVoiceParameter(const Row& layout, int row);
    void addVoiceCharacterRows(int row);
    void refreshVoiceCharacter();
    void refreshVoiceHeader();
    std::string voiceValueText(const std::string& name, const std::string& value) const;
    std::string voiceTextValue(const std::string& name, const std::string& text) const;
    double voiceSliderValue(const std::string& name, const std::string& value) const;
    void restoreVoiceParameter(const std::string& name);
    void previewVoiceSlider(const std::string& name, double value);
    void commitVoiceParameter(const std::string& name);
    void commitVoiceCharacter(const std::string& name);
    void voiceCharacterReset(const std::string& mode);
    void voiceEdited();
    void selectVoiceTermination();
    void applyVoiceTerminationToAll();
    void applyVoiceFootage();
    void toggleVoicePlay();
    void syncVoicePlayButton();
    void voiceTuneNote();
    void analyze();
    void paintVoiceScope(QPainter&);
    void propagate();
    void loadTemplate();
    void sendVoice();
    void editLibraryVoice();
    void replaceVoice();
    void voiceReferences();
    void voiceMore();
    void voiceCatalogue();
    void footageDialog();

    // --- Stop workspace ---
    // One current keyboard section, its pipes with their volumes in dB, and the voice
    // library, as in the Python Stop Builder. Typed volumes apply on Set or Return, and
    // before another section, pipe or key is chosen.
    struct StopLevels {
        bool loaded = false;
        int section = 0, rank = -1, note = 69;
        std::string master, sectionDb, pipe, key;
    };
    Entry* stopName_ = nullptr;
    QComboBox* stopSectionChoice_ = nullptr;
    QPushButton* stopPrevious_ = nullptr;
    QPushButton* stopNext_ = nullptr;
    QPushButton* stopRemoveBreak_ = nullptr;
    QPushButton* stopUndoBreak_ = nullptr;
    QPushButton* stopClear_ = nullptr;
    QPushButton* stopBreakToggle_ = nullptr;
    QWidget* stopBreakTools_ = nullptr;
    QComboBox* stopBreakGrid_ = nullptr;
    QComboBox* stopBreakChoice_ = nullptr;
    QPushButton* stopAddBreak_ = nullptr;
    Sketch* stopOverview_ = nullptr;
    QTreeWidget* voices_ = nullptr;
    QTreeWidget* ranks_ = nullptr;
    QPushButton* stopFine_ = nullptr;
    Entry* stopMasterDb_ = nullptr;
    Entry* stopSectionDb_ = nullptr;
    Entry* stopPipeDb_ = nullptr;
    Entry* stopKeyDb_ = nullptr;
    Entry* stopDecayDb_ = nullptr;
    QComboBox* stopDecaySpan_ = nullptr;
    QComboBox* stopDivision_ = nullptr;
    QLabel* stopMapping_ = nullptr;
    int stopSection_ = 0;
    std::vector<std::string> stopLibraryIds_;
    StopLevels stopLevels_;
    int selectedSection();
    int selectedRank();
    std::vector<int> stopSectionStarts();
    std::string voiceId();
    void importVoice();
    void stopOp(const std::vector<std::string>& args);
    void stopEdited();
    void quickRankGain(const std::string& action);
    void stopQuickGain(const std::string& action);
    void loadStopLevels();
    bool commitStopLevels();
    void refreshStopMapping();
    void switchStopSection(int index);
    void refreshBreakChoices();
    void toggleBreakTools();
    void addStopBreak();
    void removeStopBreak();
    void undoStopBreak();
    void clearStopSection();
    void paintStopOverview(QPainter&);
    void stopAddVoice();
    void stopRemoveRank();
    void stopMoveRank(int step);
    void stopRankChanged();
    void applyStopDecay();
    void applyStopDivision();
    void commitStopName();
    void fineTuningDialog();
    void rankTools();
    void mappingDialog();
    void stopKeySelected(int note);
    void sendStop();
    void editStop();
    void replaceStop();

    // --- Organ workspace ---
    Entry* organName_ = nullptr;
    QLabel* organSummary_ = nullptr;
    QTreeWidget* registration_ = nullptr;
    QComboBox* assignDivision_ = nullptr;
    QComboBox* division_ = nullptr;
    Entry* organMaster_ = nullptr;
    std::string divisionValue() const;
    void newOrganTemplate();
    void importStop();
    void toggleRegistration();
    void organOp(const std::vector<std::string>& args);
    void commitOrganName();
    void commitOrganMaster();
    void assignOrganStop();
    void compassDialog();
    void couplerDialog(const std::string& kind);
    void organTools();
    void windDialog();
    void zoneDialog();
    Rows zoneRows();
    void loadRoomPreset();
    void lateEngineDialog();
    // Builds the late engine controls into a layout; the returned function applies them.
    std::function<void()> buildLateEngine(QWidget* owner, QVBoxLayout* layout);
    // Church acoustics (Acoustics.cpp): zones and listener, decay and room, advanced, late.
    struct Acoustics;
    std::shared_ptr<Acoustics> acoustics_;
    void acousticsDialog();
    void refreshAcousticsZones();
    void loadAcousticsZone();
    void applyAcousticsZone();
    void applyAcoustics();

    // --- MIDI workspace ---
    QLabel* midiInfo_ = nullptr;
    Sketch* midiRoll_ = nullptr;
    QPushButton* midiPlay_ = nullptr;
    QPushButton* midiPause_ = nullptr;
    QProgressBar* midiProgress_ = nullptr;
    Rows midiNotes_;
    void drawMidiPreview();
    void midiLoad();
    void routeDialog();
    void settingsDialog();
    void exportMidi();
    void midiEvents();
    void midiRegistration();
    void refreshMidiRegistration();
    void auditionMidiRegistrationDivision();
    void toggleMidiPlayback();
    void toggleMidiPause();
    void syncMidiTransport();
    void resetMidiKeyboardAudio();
    void refreshMidiKeyboard();
    void syncMidiWet();

    // Piano roll and automation.
    struct Roll;
    std::shared_ptr<Roll> roll_;
    void pianoEditor();
    void rollDraw();
    void rollRefresh();
    void automationDialog();

    // --- Shared transport, keyboard and audition ---
    QTabWidget* tabs_ = nullptr;
    QLabel* statusLine_ = nullptr;
    QLabel* divisionLabel_ = nullptr;
    QComboBox* audioDivision_ = nullptr;
    Entry* workers_ = nullptr;
    Entry* a4_ = nullptr;
    QComboBox* temperament_ = nullptr;
    QPushButton* playButton_ = nullptr;
    QCheckBox* audition_ = nullptr;
    QCheckBox* dry_ = nullptr;
    QLabel* level_ = nullptr;
    ValueSlider* volume_ = nullptr;
    QLabel* volumeValue_ = nullptr;
    ValueSlider* wet_ = nullptr;
    QLabel* wetValue_ = nullptr;
    QPushButton* roomDefault_ = nullptr;
    Sketch* keyboard_ = nullptr;
    QTimer* wetTimer_ = nullptr;

    std::string meterText_ = "Peak -inf dBFS";
    std::string lastWorkspace_;
    std::map<std::string, double> wetByWorkspace_, volumeDb_;
    std::map<std::string, bool> dryByWorkspace_;
    double wetDb_ = -12;
    int selectedNote_ = 69;
    std::vector<std::string> audioDivisions_;
    std::string midiKeyboardDivision_;
    bool audioReady_ = false;
    std::string preparedWorkspace_;
    std::vector<int> pressed_;
    int pressedDivision_ = -1;
    std::set<int> computerKeys_;
    int midiDevice_ = -1;
    std::string midiChannel_ = "All";
    // Held MIDI notes by (channel, note): the division and whether the key is still down.
    std::map<std::pair<int, int>, std::pair<int, bool>> midiHeld_;
    std::set<int> midiSustain_;
    std::string checkoutVoice_, checkoutStop_;

    std::string audioDivisionValue() const;
    void setAudioDivisions(const std::vector<std::string>& values, const std::string& current);
    void prepare();
    bool midiKeyboardBusy();
    void keyboardDivisionChanged();
    std::pair<int, int> keyboardCompass();
    void note(int number, bool on);
    void toggleNote(int number);
    void paintKeyboard(QPainter&);
    void keyboardPress(QMouseEvent*);
    void keyboardKey(QKeyEvent*, bool down);
    void releaseKeys();
    void playSelected();
    void volumeChanged(const std::string& workspace, double value);
    void wetChanged();
    void wetSliderChanged(double value);
    void showWet(double value);
    void resetWet();

    // --- MIDI input ---
    void midiInputDialog();
    void releaseMidiKey(std::pair<int, int> key);
    void releaseMidi(int channel = -1);
    void midiInputEvent(int message);
    void pollMidiInput();

    // --- Monitor, calibration and audio output ---
    std::vector<std::string> scopeData_;
    std::string scopeMode_ = "Wet / Stereo";
    bool scopeNormalize_ = true;
    std::string scopeInfo_ = "Start playback", scopeTuner_ = "Tuner: —",
                scopeDiagnostics_;
    void refreshScopeDiagnostics();
    void scopeDialog();
    void clearScope();
    void drawScope(QPainter&, QSize);
    void updateScopeText();
    void updateAudioMonitor();
    void tuneBank(const std::string& mode = "full");
    void cancelBank();
    void closeCalibration();
    void audioDialog();
    void applyAudioSettings();
    void poll();

    // --- Structured editors ---
    void jsonEditor(const std::string& kind, const std::string& key);
    void fieldsDialog(const std::string& kind, const std::string& path, const QString& title);
    void askValue(const QString& title, const QString& label, const QString& value,
                  std::function<void(const std::string&)> callback);

    std::map<std::string, QPointer<Dialog>> dialogs_;
    // State of the open editors.
    std::vector<std::pair<std::string, std::string>> fieldChanges_;
    QTreeWidget* fieldTable_ = nullptr;
    QTreeWidget* calibrationTable_ = nullptr;
    QTreeWidget* audioTable_ = nullptr;
    QTreeWidget* zoneTable_ = nullptr;
    QTreeWidget* midiInputTable_ = nullptr;
    bool calibrationReady_ = false;
};
}
