#include "main_window.hpp"

#include "api_client.hpp"
#include "playback.hpp"
#include "timeline_widget.hpp"
#include "wav_io.hpp"

#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <cstdlib>
#include <stdexcept>

namespace {

void showError(QWidget* parent, const std::exception& ex) {
    QMessageBox::critical(parent, "Audio Mixer Error", ex.what());
}

QString formatSeconds(double seconds) {
    const double safeSeconds = std::max(0.0, seconds);
    const int totalMilliseconds = static_cast<int>(safeSeconds * 1000.0);
    const int totalSeconds = totalMilliseconds / 1000;
    const int minutes = totalSeconds / 60;
    const int secs = totalSeconds % 60;
    const int tenths = (totalMilliseconds % 1000) / 100;
    return QString("%1:%2.%3")
        .arg(minutes, 2, 10, QChar('0'))
        .arg(secs, 2, 10, QChar('0'))
        .arg(tenths);
}

} // namespace

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent) {
    setWindowTitle("Audio Mixer - Qt");
    resize(1200, 760);

    playbackTimer_ = new QTimer(this);
    playbackTimer_->setInterval(100);
    connect(playbackTimer_, &QTimer::timeout, this, &MainWindow::updatePlaybackStatus);

    auto* root = new QWidget(this);
    auto* layout = new QVBoxLayout(root);

    auto* importRow = new QHBoxLayout();
    importPathEdit_ = new QLineEdit();
    auto* browseImportButton = new QPushButton("Browse...");
    auto* importButton = new QPushButton("Import WAV");

    startSpin_ = new QDoubleSpinBox();
    startSpin_->setRange(0.0, 36000.0);
    startSpin_->setDecimals(3);
    startSpin_->setValue(0.0);

    gainSpin_ = new QDoubleSpinBox();
    gainSpin_->setRange(0.0, 8.0);
    gainSpin_->setDecimals(3);
    gainSpin_->setValue(1.0);

    importRow->addWidget(new QLabel("File"));
    importRow->addWidget(importPathEdit_, 1);
    importRow->addWidget(browseImportButton);
    importRow->addWidget(new QLabel("Start(s)"));
    importRow->addWidget(startSpin_);
    importRow->addWidget(new QLabel("Gain"));
    importRow->addWidget(gainSpin_);
    importRow->addWidget(importButton);

    layout->addLayout(importRow);

    auto* centerLayout = new QHBoxLayout();
    timeline_ = new TimelineWidget();
    trackList_ = new QListWidget();
    trackList_->setMinimumWidth(320);
    centerLayout->addWidget(timeline_, 1);
    centerLayout->addWidget(trackList_);
    layout->addLayout(centerLayout, 1);

    auto* editGroup = new QGroupBox("Track Editing");
    auto* editGrid = new QGridLayout(editGroup);

    trimStartSpin_ = new QDoubleSpinBox();
    trimStartSpin_->setRange(0.0, 36000.0);
    trimStartSpin_->setDecimals(3);
    trimStartSpin_->setValue(0.0);

    trimEndSpin_ = new QDoubleSpinBox();
    trimEndSpin_->setRange(0.001, 36000.0);
    trimEndSpin_->setDecimals(3);
    trimEndSpin_->setValue(1.0);

    fadeSpin_ = new QDoubleSpinBox();
    fadeSpin_->setRange(0.0, 36000.0);
    fadeSpin_->setDecimals(3);
    fadeSpin_->setValue(0.5);

    auto* gainButton = new QPushButton("Set Gain");
    auto* muteButton = new QPushButton("Toggle Mute");
    auto* trimButton = new QPushButton("Trim");
    auto* fadeInButton = new QPushButton("Fade In");
    auto* fadeOutButton = new QPushButton("Fade Out");
    auto* removeButton = new QPushButton("Remove Track");
    auto* playTrackButton = new QPushButton("Play Track");
    auto* playSegmentButton = new QPushButton("Play Segment");
    auto* stopPlaybackButton = new QPushButton("Stop");

    editGrid->addWidget(new QLabel("Trim Start(s)"), 0, 0);
    editGrid->addWidget(trimStartSpin_, 0, 1);
    editGrid->addWidget(new QLabel("Trim End(s)"), 0, 2);
    editGrid->addWidget(trimEndSpin_, 0, 3);
    editGrid->addWidget(new QLabel("Fade(s)"), 0, 4);
    editGrid->addWidget(fadeSpin_, 0, 5);
    editGrid->addWidget(gainButton, 1, 0);
    editGrid->addWidget(muteButton, 1, 1);
    editGrid->addWidget(trimButton, 1, 2);
    editGrid->addWidget(fadeInButton, 1, 3);
    editGrid->addWidget(fadeOutButton, 1, 4);
    editGrid->addWidget(removeButton, 1, 5);
    editGrid->addWidget(playTrackButton, 2, 3);
    editGrid->addWidget(playSegmentButton, 2, 4);
    editGrid->addWidget(stopPlaybackButton, 2, 5);

    layout->addWidget(editGroup);

    auto* apiGroup = new QGroupBox("API Sound Effect Generation");
    auto* apiForm = new QGridLayout(apiGroup);

    apiEndpointEdit_ = new QLineEdit("https://api.example.com/sfx");
    apiPromptEdit_ = new QLineEdit("metal hit impact");
    apiDurationSpin_ = new QSpinBox();
    apiDurationSpin_->setRange(1, 120);
    apiDurationSpin_->setValue(2);
    apiKeyEdit_ = new QLineEdit();
    apiOutputEdit_ = new QLineEdit("generated_sfx.wav");

    auto* browseApiOutButton = new QPushButton("Browse...");
    auto* generateButton = new QPushButton("Generate + Import");
    auto* exportButton = new QPushButton("Export Mixed WAV");

    apiForm->addWidget(new QLabel("Endpoint"), 0, 0);
    apiForm->addWidget(apiEndpointEdit_, 0, 1, 1, 4);
    apiForm->addWidget(new QLabel("Prompt"), 1, 0);
    apiForm->addWidget(apiPromptEdit_, 1, 1, 1, 4);
    apiForm->addWidget(new QLabel("Duration(s)"), 2, 0);
    apiForm->addWidget(apiDurationSpin_, 2, 1);
    apiForm->addWidget(new QLabel("API Key"), 2, 2);
    apiForm->addWidget(apiKeyEdit_, 2, 3, 1, 2);
    apiForm->addWidget(new QLabel("Output WAV"), 3, 0);
    apiForm->addWidget(apiOutputEdit_, 3, 1, 1, 3);
    apiForm->addWidget(browseApiOutButton, 3, 4);
    apiForm->addWidget(generateButton, 4, 3, 1, 2);
    apiForm->addWidget(exportButton, 4, 0, 1, 2);

    layout->addWidget(apiGroup);

    playbackStatusLabel_ = new QLabel("Playback: idle (00:00.0 / 00:00.0)");
    layout->addWidget(playbackStatusLabel_);

    statusLabel_ = new QLabel("Ready.");
    layout->addWidget(statusLabel_);

    setCentralWidget(root);

    connect(browseImportButton, &QPushButton::clicked, this, &MainWindow::browseImport);
    connect(importButton, &QPushButton::clicked, this, &MainWindow::importWav);
    connect(exportButton, &QPushButton::clicked, this, &MainWindow::exportMix);

    connect(gainButton, &QPushButton::clicked, this, &MainWindow::setTrackGain);
    connect(muteButton, &QPushButton::clicked, this, &MainWindow::toggleTrackMute);
    connect(trimButton, &QPushButton::clicked, this, &MainWindow::trimTrack);
    connect(fadeInButton, &QPushButton::clicked, this, &MainWindow::fadeInTrack);
    connect(fadeOutButton, &QPushButton::clicked, this, &MainWindow::fadeOutTrack);
    connect(removeButton, &QPushButton::clicked, this, &MainWindow::removeTrack);
    connect(playTrackButton, &QPushButton::clicked, this, &MainWindow::playTrack);
    connect(playSegmentButton, &QPushButton::clicked, this, &MainWindow::playSegment);
    connect(stopPlaybackButton, &QPushButton::clicked, this, &MainWindow::stopPlayback);

    connect(browseApiOutButton, &QPushButton::clicked, this, &MainWindow::browseApiOutput);
    connect(generateButton, &QPushButton::clicked, this, &MainWindow::generateApiSfx);

    connect(trackList_, &QListWidget::currentRowChanged, this, &MainWindow::onTimelineTrackSelected);
    connect(timeline_, &TimelineWidget::trackSelected, this, &MainWindow::onTimelineTrackSelected);
    connect(timeline_, &TimelineWidget::trackMoved, this, &MainWindow::onTimelineTrackMoved);

    refreshTrackViews();
}

void MainWindow::browseImport() {
    const QString file = QFileDialog::getOpenFileName(this, "Choose WAV", QString(), "WAV Files (*.wav)");
    if (!file.isEmpty()) {
        importPathEdit_->setText(file);
    }
}

void MainWindow::importWav() {
    try {
        const std::string path = importPathEdit_->text().toStdString();
        session_.importWav(path, startSpin_->value(), static_cast<float>(gainSpin_->value()));
        refreshTrackViews();
        setStatus("Track imported.");
    } catch (const std::exception& ex) {
        showError(this, ex);
    }
}

void MainWindow::exportMix() {
    try {
        AudioBuffer mix = session_.mixDown();
        if (mix.empty()) {
            throw std::runtime_error("No tracks to export.");
        }

        const QString file = QFileDialog::getSaveFileName(this, "Export Mix", QString(), "WAV Files (*.wav)");
        if (file.isEmpty()) {
            return;
        }

        wav::writeWavFile(file.toStdString(), mix);
        setStatus("Mix exported.");
    } catch (const std::exception& ex) {
        showError(this, ex);
    }
}

void MainWindow::setTrackGain() {
    try {
        const int index = selectedTrackIndex();
        session_.setTrackGain(static_cast<std::size_t>(index), static_cast<float>(gainSpin_->value()));
        refreshTrackViews();
        setStatus("Track gain updated.");
    } catch (const std::exception& ex) {
        showError(this, ex);
    }
}

void MainWindow::toggleTrackMute() {
    try {
        const int index = selectedTrackIndex();
        const bool muted = session_.tracks()[static_cast<std::size_t>(index)].muted;
        session_.setTrackMuted(static_cast<std::size_t>(index), !muted);
        refreshTrackViews();
        setStatus(!muted ? "Track muted." : "Track unmuted.");
    } catch (const std::exception& ex) {
        showError(this, ex);
    }
}

void MainWindow::trimTrack() {
    try {
        const int index = selectedTrackIndex();
        session_.trimTrack(static_cast<std::size_t>(index), trimStartSpin_->value(), trimEndSpin_->value());
        refreshTrackViews();
        setStatus("Track trimmed.");
    } catch (const std::exception& ex) {
        showError(this, ex);
    }
}

void MainWindow::fadeInTrack() {
    try {
        const int index = selectedTrackIndex();
        session_.fadeInTrack(static_cast<std::size_t>(index), fadeSpin_->value());
        refreshTrackViews();
        setStatus("Fade-in applied.");
    } catch (const std::exception& ex) {
        showError(this, ex);
    }
}

void MainWindow::fadeOutTrack() {
    try {
        const int index = selectedTrackIndex();
        session_.fadeOutTrack(static_cast<std::size_t>(index), fadeSpin_->value());
        refreshTrackViews();
        setStatus("Fade-out applied.");
    } catch (const std::exception& ex) {
        showError(this, ex);
    }
}

void MainWindow::removeTrack() {
    try {
        const int index = selectedTrackIndex();
        session_.removeTrack(static_cast<std::size_t>(index));
        refreshTrackViews();
        setStatus("Track removed.");
    } catch (const std::exception& ex) {
        showError(this, ex);
    }
}

void MainWindow::playTrack() {
    try {
        const int index = selectedTrackIndex();
        const auto& tracks = session_.tracks();
        const Track& selectedTrack = tracks[static_cast<std::size_t>(index)];

        AudioBuffer mix = session_.mixDown();
        if (mix.empty()) {
            throw std::runtime_error("No tracks available to play.");
        }

        const double mixDuration = static_cast<double>(mix.frameCount()) / static_cast<double>(mix.sampleRate);
        const double start = std::clamp(selectedTrack.startSeconds, 0.0, mixDuration);
        AudioBuffer playable = playback::sliceBuffer(mix, start, mixDuration);

        playback::playBuffer(playable);
        startPlaybackTimer(mixDuration - start, QString("mix from track %1").arg(index));
        setStatus(QString("Playing mix from %1s so tracks continue in timeline order.")
                      .arg(start, 0, 'f', 2));
    } catch (const std::exception& ex) {
        showError(this, ex);
    }
}

void MainWindow::playSegment() {
    try {
        const int index = selectedTrackIndex();
        const double start = trimStartSpin_->value();
        const double end = trimEndSpin_->value();

        AudioBuffer mix = session_.mixDown();
        if (mix.empty()) {
            throw std::runtime_error("No tracks available to play.");
        }

        AudioBuffer segment = playback::sliceBuffer(mix, start, end);
        playback::playBuffer(segment);
        startPlaybackTimer(end - start, QString("timeline segment %1-%2s")
                                         .arg(start, 0, 'f', 2)
                                         .arg(end, 0, 'f', 2));
        setStatus(QString("Playing timeline segment %1-%2s (selected track %3 context).")
                      .arg(start, 0, 'f', 2)
                      .arg(end, 0, 'f', 2)
                      .arg(index));
    } catch (const std::exception& ex) {
        showError(this, ex);
    }
}

void MainWindow::stopPlayback() {
    playback::stop();
    stopPlaybackTimer("Playback stopped.", false);
}

void MainWindow::browseApiOutput() {
    const QString file = QFileDialog::getSaveFileName(this, "Generated SFX Output", apiOutputEdit_->text(), "WAV Files (*.wav)");
    if (!file.isEmpty()) {
        apiOutputEdit_->setText(file);
    }
}

void MainWindow::generateApiSfx() {
    try {
        const std::string endpoint = apiEndpointEdit_->text().toStdString();
        const std::string prompt = apiPromptEdit_->text().toStdString();
        const int duration = apiDurationSpin_->value();
        const std::string apiKey = resolveApiKey();
        const std::string output = apiOutputEdit_->text().toStdString();

        ApiClient::generateSoundEffect(endpoint, apiKey, prompt, duration, output);
        session_.importWav(output, startSpin_->value(), static_cast<float>(gainSpin_->value()));

        refreshTrackViews();
        setStatus("SFX generated and imported.");
    } catch (const std::exception& ex) {
        showError(this, ex);
    }
}

void MainWindow::onTimelineTrackSelected(int index) {
    if (index >= 0) {
        trackList_->setCurrentRow(index);
        timeline_->setSelectedTrack(index);
    } else {
        trackList_->clearSelection();
        timeline_->setSelectedTrack(-1);
    }
}

void MainWindow::onTimelineTrackMoved(int index, double startSeconds) {
    try {
        session_.moveTrack(static_cast<std::size_t>(index), startSeconds);
        startSpin_->setValue(startSeconds);
        refreshTrackViews();
        trackList_->setCurrentRow(index);
        timeline_->setSelectedTrack(index);
        setStatus(QString("Track %1 moved to %2s").arg(index).arg(startSeconds, 0, 'f', 2));
    } catch (const std::exception& ex) {
        showError(this, ex);
    }
}

int MainWindow::selectedTrackIndex() const {
    int index = trackList_->currentRow();
    if (index < 0) {
        index = timeline_->selectedTrack();
    }
    if (index < 0) {
        throw std::runtime_error("Select a track first.");
    }
    return index;
}

std::string MainWindow::resolveApiKey() const {
    std::string key = apiKeyEdit_->text().toStdString();
    if (!key.empty()) {
        return key;
    }

#ifdef _WIN32
    char* keyFromEnv = nullptr;
    std::size_t keyLen = 0;
    if (_dupenv_s(&keyFromEnv, &keyLen, "SFX_API_KEY") == 0 && keyFromEnv != nullptr) {
        key.assign(keyFromEnv);
        free(keyFromEnv);
    }
#else
    const char* keyFromEnv = std::getenv("SFX_API_KEY");
    if (keyFromEnv != nullptr) {
        key.assign(keyFromEnv);
    }
#endif

    if (key.empty()) {
        throw std::runtime_error("API key is required (field or SFX_API_KEY env var).");
    }
    return key;
}

void MainWindow::refreshTrackViews() {
    const int current = trackList_->currentRow();

    trackList_->clear();
    const auto& tracks = session_.tracks();
    for (std::size_t i = 0; i < tracks.size(); ++i) {
        const Track& track = tracks[i];
        const double duration = static_cast<double>(track.clip.frameCount()) /
                                static_cast<double>(track.clip.sampleRate);

        const QString line = QString("[%1] start=%2s dur=%3s gain=%4 %5")
                                 .arg(static_cast<int>(i))
                                 .arg(track.startSeconds, 0, 'f', 2)
                                 .arg(duration, 0, 'f', 2)
                                 .arg(track.gain, 0, 'f', 2)
                                 .arg(track.muted ? "(muted)" : "(active)");
        trackList_->addItem(line);
    }

    timeline_->setSession(&session_);

    if (!tracks.empty()) {
        const int newIndex = current >= 0 && current < static_cast<int>(tracks.size()) ? current : 0;
        trackList_->setCurrentRow(newIndex);
        timeline_->setSelectedTrack(newIndex);
    } else {
        timeline_->setSelectedTrack(-1);
    }
}

void MainWindow::setStatus(const QString& text) {
    statusLabel_->setText(text);
}

void MainWindow::startPlaybackTimer(double durationSeconds, const QString& label) {
    playbackTimer_->stop();
    playbackDurationSeconds_ = std::max(0.0, durationSeconds);
    playbackLabel_ = label;
    playbackElapsed_ = std::make_unique<QElapsedTimer>();
    playbackElapsed_->start();
    updatePlaybackStatus();
    if (playbackDurationSeconds_ > 0.0) {
        playbackTimer_->start();
    }
}

void MainWindow::stopPlaybackTimer(const QString& statusText, bool finishedNaturally) {
    playbackTimer_->stop();

    const QString elapsed = finishedNaturally ? formatSeconds(playbackDurationSeconds_)
                                              : formatSeconds(playbackElapsed_ ? playbackElapsed_->elapsed() / 1000.0 : 0.0);
    const QString total = formatSeconds(playbackDurationSeconds_);
    playbackStatusLabel_->setText(
        QString("Playback: %1 (%2 / %3)")
            .arg(finishedNaturally ? "finished" : "stopped")
            .arg(elapsed)
            .arg(total));

    playbackElapsed_.reset();
    playbackDurationSeconds_ = 0.0;
    playbackLabel_ = "idle";
    setStatus(statusText);
}

void MainWindow::updatePlaybackStatus() {
    const double elapsedSeconds = playbackElapsed_ == nullptr ? 0.0 : playbackElapsed_->elapsed() / 1000.0;
    const double clampedElapsed = std::min(elapsedSeconds, playbackDurationSeconds_);

    playbackStatusLabel_->setText(
        QString("Playback: %1 (%2 / %3)")
            .arg(playbackLabel_)
            .arg(formatSeconds(clampedElapsed))
            .arg(formatSeconds(playbackDurationSeconds_)));

    if (elapsedSeconds >= playbackDurationSeconds_) {
        stopPlaybackTimer("Playback finished.", true);
    }
}
