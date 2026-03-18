#pragma once

#include "audio_engine.hpp"

#include <QRect>
#include <QWidget>

class TimelineWidget : public QWidget {
    Q_OBJECT

public:
    explicit TimelineWidget(QWidget* parent = nullptr);

    void setSession(const AudioSession* session);
    void setSelectedTrack(int index);
    int selectedTrack() const;

signals:
    void trackSelected(int index);
    void trackMoved(int index, double startSeconds);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    int hitTestTrack(int x, int y) const;
    QRect clipRect(int trackIndex) const;
    double startFromPixel(int x, int dragOffset) const;

    const AudioSession* session_ = nullptr;
    int selectedTrack_ = -1;

    bool dragging_ = false;
    int dragOffsetPixels_ = 0;

    int headerWidth_ = 80;
    int topPadding_ = 20;
    int rowHeight_ = 90;
    double pixelsPerSecond_ = 100.0;
};
