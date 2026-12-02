#include "treecontroller.h"

#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>
#include <QtMath>
#include <algorithm>
#include <functional>
#include <limits>

void TreeController::next() {
    if (m_playing) {
        pause();
    }
    if (m_step >= m_frames.size() - 1) {
        return;
    }
    ++m_step;
    rebuild();
    if (m_step >= m_frames.size() - 1) {
        pause();
    }
}

void TreeController::previous() {
    if (m_playing) {
        pause();
    }
    if (m_step <= 0) {
        return;
    }
    --m_step;
    rebuild();
}

void TreeController::play() {
    if (m_frames.size() < 2 || m_step >= m_frames.size() - 1) {
        return;
    }
    if (m_playing) {
        return;
    }
    m_playing = true;
    m_timer.start(std::max(1, qRound(m_frameDelay / m_speed)));
    emit playingChanged();
}

void TreeController::pause() {
    m_timer.stop();
    if (!m_playing) {
        return;
    }
    m_playing = false;
    emit playingChanged();
}

void TreeController::finish() {
    if (m_frames.isEmpty()) {
        return;
    }
    m_step = m_frames.size() - 1;
    pause();
    rebuild();
}

void TreeController::tick() {
    if (m_step >= m_frames.size() - 1) {
        pause();
        return;
    }
    ++m_step;
    rebuild();
    if (m_step >= m_frames.size() - 1) {
        pause();
    }
}
