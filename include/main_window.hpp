#pragma once

#include "audio_engine.hpp"

#include <QElapsedTimer>
#include <QMainWindow>
#include <QString>

#include <memory>

class QLabel;
class QLineEdit;
class QListWidget;
class QDoubleSpinBox;
class QSpinBox;
class QTimer;
class TimelineWidget;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);

private slots:
    void browseImport();
    void importWav();
    void exportMix();

    void setTrackGain();
    void toggleTrackMute();
    void trimTrack();
    void fadeInTrack();
    void fadeOutTrack();
    void removeTrack();
    void playTrack();
    void playSegment();
    void stopPlayback();

    void browseApiOutput();
    void generateApiSfx();

    void onTimelineTrackSelected(int index);
    void onTimelineTrackMoved(int index, double startSeconds);

private:
    int selectedTrackIndex() const;
    std::string resolveApiKey() const;
    void refreshTrackViews();
    void setStatus(const QString& text);
    void startPlaybackTimer(double durationSeconds, const QString& label);
    void stopPlaybackTimer(const QString& statusText, bool finishedNaturally);
    void updatePlaybackStatus();

    AudioSession session_;

    QLineEdit* importPathEdit_ = nullptr;
    QDoubleSpinBox* startSpin_ = nullptr;
    QDoubleSpinBox* gainSpin_ = nullptr;

    QListWidget* trackList_ = nullptr;
    TimelineWidget* timeline_ = nullptr;

    QDoubleSpinBox* trimStartSpin_ = nullptr;
    QDoubleSpinBox* trimEndSpin_ = nullptr;
    QDoubleSpinBox* fadeSpin_ = nullptr;

    QLineEdit* apiEndpointEdit_ = nullptr;
    QLineEdit* apiPromptEdit_ = nullptr;
    QSpinBox* apiDurationSpin_ = nullptr;
    QLineEdit* apiKeyEdit_ = nullptr;
    QLineEdit* apiOutputEdit_ = nullptr;

    QLabel* playbackStatusLabel_ = nullptr;
    QLabel* statusLabel_ = nullptr;

    QTimer* playbackTimer_ = nullptr;
    std::unique_ptr<QElapsedTimer> playbackElapsed_;
    double playbackDurationSeconds_ = 0.0;
    QString playbackLabel_ = "idle";
};
