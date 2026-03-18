#include "timeline_widget.hpp"

#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

TimelineWidget::TimelineWidget(QWidget* parent)
    : QWidget(parent) {
    setMinimumHeight(220);
    setMouseTracking(true);
}

void TimelineWidget::setSession(const AudioSession* session) {
    session_ = session;

    const int trackCount = session_ == nullptr ? 0 : static_cast<int>(session_->tracks().size());
    const int minHeight = topPadding_ * 2 + std::max(1, trackCount) * rowHeight_;
    setMinimumHeight(minHeight);

    if (trackCount == 0) {
        selectedTrack_ = -1;
    } else if (selectedTrack_ >= trackCount) {
        selectedTrack_ = trackCount - 1;
    }

    update();
}

void TimelineWidget::setSelectedTrack(int index) {
    selectedTrack_ = index;
    update();
}

int TimelineWidget::selectedTrack() const {
    return selectedTrack_;
}

void TimelineWidget::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);

    QPainter painter(this);
    painter.fillRect(rect(), QColor(24, 28, 34));

    painter.setPen(QColor(70, 75, 88));
    for (int x = headerWidth_; x < width(); x += static_cast<int>(pixelsPerSecond_)) {
        painter.drawLine(x, 0, x, height());
        const int sec = static_cast<int>((x - headerWidth_) / pixelsPerSecond_);
        painter.drawText(x + 3, 14, QString::number(sec) + "s");
    }

    painter.setPen(QColor(90, 100, 120));
    painter.drawLine(headerWidth_, 0, headerWidth_, height());

    if (session_ == nullptr) {
        return;
    }

    const auto& tracks = session_->tracks();
    for (int i = 0; i < static_cast<int>(tracks.size()); ++i) {
        const QRect clip = clipRect(i);
        const bool selected = i == selectedTrack_;

        QColor fill = selected ? QColor(76, 153, 255) : QColor(52, 112, 185);
        if (tracks[static_cast<std::size_t>(i)].muted) {
            fill = QColor(92, 92, 92);
        }

        painter.fillRect(clip, fill);
        painter.setPen(QColor(220, 230, 240));
        painter.drawRect(clip);

        const int yCenter = clip.center().y();
        const int halfHeight = std::max(1, clip.height() / 2 - 6);

        const Track& track = tracks[static_cast<std::size_t>(i)];
        const std::size_t frames = track.clip.frameCount();
        if (frames > 0 && clip.width() > 2) {
            const std::size_t channels = static_cast<std::size_t>(track.clip.channels);
            painter.setPen(QColor(235, 245, 255));

            for (int px = 0; px < clip.width(); ++px) {
                const double t0 = static_cast<double>(px) / static_cast<double>(clip.width());
                const double t1 = static_cast<double>(px + 1) / static_cast<double>(clip.width());

                std::size_t f0 = static_cast<std::size_t>(t0 * static_cast<double>(frames));
                std::size_t f1 = static_cast<std::size_t>(t1 * static_cast<double>(frames));
                f1 = std::max(f1, f0 + 1);
                f1 = std::min(f1, frames);

                float peak = 0.0F;
                for (std::size_t frame = f0; frame < f1; ++frame) {
                    const std::size_t idx = frame * channels;
                    if (idx < track.clip.samples.size()) {
                        const float value = std::fabs(track.clip.samples[idx]);
                        peak = std::max(peak, value);
                    }
                }

                const int amp = static_cast<int>(peak * static_cast<float>(halfHeight));
                const int x = clip.left() + px;
                painter.drawLine(x, yCenter - amp, x, yCenter + amp);
            }
        }

        painter.setPen(QColor(235, 240, 250));
        painter.drawText(10, clip.top() + 20, QString("Track %1").arg(i));
    }
}

void TimelineWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton || session_ == nullptr) {
        QWidget::mousePressEvent(event);
        return;
    }

    const int hit = hitTestTrack(event->pos().x(), event->pos().y());
    if (hit >= 0) {
        selectedTrack_ = hit;
        emit trackSelected(hit);

        const QRect clip = clipRect(hit);
        dragOffsetPixels_ = std::max(0, event->pos().x() - clip.left());
        dragging_ = true;
        update();
    } else {
        selectedTrack_ = -1;
        emit trackSelected(-1);
        update();
    }
}

void TimelineWidget::mouseMoveEvent(QMouseEvent* event) {
    if (dragging_ && selectedTrack_ >= 0) {
        const double newStart = startFromPixel(event->pos().x(), dragOffsetPixels_);
        emit trackMoved(selectedTrack_, newStart);
        return;
    }

    QWidget::mouseMoveEvent(event);
}

void TimelineWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        dragging_ = false;
    }
    QWidget::mouseReleaseEvent(event);
}

void TimelineWidget::wheelEvent(QWheelEvent* event) {
    const int delta = event->angleDelta().y();
    if (delta > 0) {
        pixelsPerSecond_ *= 1.1;
    } else if (delta < 0) {
        pixelsPerSecond_ *= 0.9;
    }

    pixelsPerSecond_ = std::clamp(pixelsPerSecond_, 25.0, 500.0);
    update();
}

int TimelineWidget::hitTestTrack(int x, int y) const {
    if (session_ == nullptr) {
        return -1;
    }

    const auto& tracks = session_->tracks();
    for (int i = 0; i < static_cast<int>(tracks.size()); ++i) {
        if (clipRect(i).contains(x, y)) {
            return i;
        }
    }
    return -1;
}

QRect TimelineWidget::clipRect(int trackIndex) const {
    if (session_ == nullptr || trackIndex < 0 || trackIndex >= static_cast<int>(session_->tracks().size())) {
        return {};
    }

    const Track& track = session_->tracks()[static_cast<std::size_t>(trackIndex)];
    const double duration = static_cast<double>(track.clip.frameCount()) /
                            static_cast<double>(track.clip.sampleRate);

    const int x = headerWidth_ + static_cast<int>(track.startSeconds * pixelsPerSecond_);
    const int y = topPadding_ + trackIndex * rowHeight_ + 8;
    const int w = std::max(20, static_cast<int>(duration * pixelsPerSecond_));
    const int h = rowHeight_ - 16;

    return QRect(x, y, w, h);
}

double TimelineWidget::startFromPixel(int x, int dragOffset) const {
    const int timelineX = x - headerWidth_ - dragOffset;
    const double start = static_cast<double>(timelineX) / pixelsPerSecond_;
    return std::max(0.0, start);
}
