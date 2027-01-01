#include "LivePresentationOverlay.hpp"
#include <QDateTime>
#include <QVariantMap>

namespace ro_screenshot {

LivePresentationOverlay::LivePresentationOverlay(QObject *parent)
    : QObject(parent) {
  m_pruneTimer.setInterval(100);
  connect(&m_pruneTimer, &QTimer::timeout, this, [this]() {
    if (pruneExpiredInternal(1500)) {
      emit presentationUpdated();
    }
    if (m_laserTrail.isEmpty() && m_keystrokes.isEmpty()) {
      m_pruneTimer.stop();
    }
  });
}

bool LivePresentationOverlay::isLaserActive() const { return m_laserActive; }

void LivePresentationOverlay::setLaserActive(bool active) {
  if (m_laserActive != active) {
    m_laserActive = active;
    if (!active) {
      m_laserTrail.clear();
      if (m_keystrokes.isEmpty()) {
        m_pruneTimer.stop();
      }
    }
    emit laserActiveChanged(active);
    emit presentationUpdated();
  }
}

bool LivePresentationOverlay::isKeystrokeOverlayActive() const {
  return m_keystrokeActive;
}

void LivePresentationOverlay::setKeystrokeOverlayActive(bool active) {
  if (m_keystrokeActive != active) {
    m_keystrokeActive = active;
    if (!active) {
      m_keystrokes.clear();
      if (!m_currentKeystroke.isEmpty()) {
        m_currentKeystroke.clear();
        emit currentKeystrokeChanged(QString());
      }
      if (m_laserTrail.isEmpty()) {
        m_pruneTimer.stop();
      }
    }
    emit keystrokeOverlayActiveChanged(active);
    emit presentationUpdated();
  }
}

QString LivePresentationOverlay::currentKeystroke() const {
  return m_currentKeystroke;
}

QVariantList LivePresentationOverlay::laserTrail() const {
  QVariantList list;
  list.reserve(m_laserTrail.size());
  for (const auto &pt : m_laserTrail) {
    QVariantMap item;
    item[QStringLiteral("x")] = pt.pos.x();
    item[QStringLiteral("y")] = pt.pos.y();
    item[QStringLiteral("timestampMs")] = pt.timestampMs;
    item[QStringLiteral("radius")] = pt.radius;
    item[QStringLiteral("color")] = pt.color.name(QColor::HexArgb);
    list.append(item);
  }
  return list;
}

QVariantList LivePresentationOverlay::keystrokes() const {
  QVariantList list;
  list.reserve(m_keystrokes.size());
  for (const auto &ks : m_keystrokes) {
    QVariantMap item;
    item[QStringLiteral("keySequence")] = ks.keySequence;
    item[QStringLiteral("timestampMs")] = ks.timestampMs;
    item[QStringLiteral("durationMs")] = ks.durationMs;
    item[QStringLiteral("isMouseClick")] = ks.isMouseClick;
    item[QStringLiteral("clickX")] = ks.clickPos.x();
    item[QStringLiteral("clickY")] = ks.clickPos.y();
    list.append(item);
  }
  return list;
}

void LivePresentationOverlay::addLaserPoint(qreal x, qreal y) {
  if (!m_laserActive)
    return;

  pruneExpiredInternal(1500);

  LaserPoint pt;
  pt.pos = QPointF(x, y);
  pt.timestampMs = QDateTime::currentMSecsSinceEpoch();
  m_laserTrail.append(pt);

  if (!m_pruneTimer.isActive()) {
    m_pruneTimer.start();
  }
  emit presentationUpdated();
}

void LivePresentationOverlay::recordKeystroke(const QString &keyCombo) {
  if (!m_keystrokeActive || keyCombo.isEmpty())
    return;

  m_currentKeystroke = keyCombo;
  KeystrokeBadge badge;
  badge.keySequence = keyCombo;
  badge.timestampMs = QDateTime::currentMSecsSinceEpoch();
  m_keystrokes.append(badge);

  if (!m_pruneTimer.isActive()) {
    m_pruneTimer.start();
  }
  emit currentKeystrokeChanged(keyCombo);
  emit presentationUpdated();
}

void LivePresentationOverlay::recordMouseClick(qreal x, qreal y, int button) {
  if (!m_keystrokeActive)
    return;

  const QString btnStr = (button == 1)
                             ? QStringLiteral("Left Click")
                             : (button == 2 ? QStringLiteral("Right Click")
                                            : QStringLiteral("Middle Click"));

  m_currentKeystroke = btnStr;
  KeystrokeBadge badge;
  badge.keySequence = btnStr;
  badge.timestampMs = QDateTime::currentMSecsSinceEpoch();
  badge.isMouseClick = true;
  badge.clickPos = QPointF(x, y);
  m_keystrokes.append(badge);

  if (!m_pruneTimer.isActive()) {
    m_pruneTimer.start();
  }
  emit currentKeystrokeChanged(btnStr);
  emit presentationUpdated();
}

void LivePresentationOverlay::pruneExpired(qint64 maxAgeMs) {
  if (pruneExpiredInternal(maxAgeMs)) {
    emit presentationUpdated();
  }
  if (m_laserTrail.isEmpty() && m_keystrokes.isEmpty()) {
    m_pruneTimer.stop();
  }
}

bool LivePresentationOverlay::pruneExpiredInternal(qint64 maxAgeMs) {
  const qint64 now = QDateTime::currentMSecsSinceEpoch();
  bool changed = false;

  // Prune laser trail
  for (qsizetype i = m_laserTrail.size() - 1; i >= 0; --i) {
    if (now - m_laserTrail[i].timestampMs > maxAgeMs) {
      m_laserTrail.remove(i);
      changed = true;
    }
  }

  // Prune keystrokes
  for (qsizetype i = m_keystrokes.size() - 1; i >= 0; --i) {
    if (now - m_keystrokes[i].timestampMs > m_keystrokes[i].durationMs) {
      m_keystrokes.remove(i);
      changed = true;
    }
  }

  if (m_keystrokes.isEmpty() && !m_currentKeystroke.isEmpty()) {
    m_currentKeystroke.clear();
    emit currentKeystrokeChanged(QString());
    changed = true;
  }

  return changed;
}

} // namespace ro_screenshot
