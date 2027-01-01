#include "WlrScreencopyProvider.hpp"
#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>

namespace ro_screenshot {

namespace {

QRect findFocusedSwayRect(const QJsonObject &node) {
  for (const QString &listKey :
       {QStringLiteral("nodes"), QStringLiteral("floating_nodes")}) {
    const QJsonValue childrenVal = node.value(listKey);
    if (!childrenVal.isArray()) {
      continue;
    }
    const QJsonArray children = childrenVal.toArray();
    for (const QJsonValue &childVal : children) {
      if (!childVal.isObject()) {
        continue;
      }
      const QRect childRect = findFocusedSwayRect(childVal.toObject());
      if (childRect.isValid() && !childRect.isEmpty()) {
        return childRect;
      }
    }
  }

  if (node.value(QStringLiteral("focused")).toBool()) {
    const QJsonValue rectVal = node.value(QStringLiteral("rect"));
    if (rectVal.isObject()) {
      const QJsonObject rectObj = rectVal.toObject();
      const int x = rectObj.value(QStringLiteral("x")).toInt();
      const int y = rectObj.value(QStringLiteral("y")).toInt();
      const int w = rectObj.value(QStringLiteral("width")).toInt();
      const int h = rectObj.value(QStringLiteral("height")).toInt();
      if (w > 0 && h > 0) {
        return QRect(x, y, w, h);
      }
    }
  }
  return {};
}

} // namespace

WlrScreencopyProvider::WlrScreencopyProvider(QObject *parent)
    : IScreenshotProvider(parent) {}

WlrScreencopyProvider::~WlrScreencopyProvider() {
  if (m_timeoutTimer) {
    m_timeoutTimer->stop();
    m_timeoutTimer->disconnect(this);
    m_timeoutTimer = nullptr;
  }
  if (m_process) {
    m_process->disconnect(this);
    if (m_process->state() != QProcess::NotRunning) {
      m_process->kill();
      m_process->waitForFinished(1000);
    }
    m_process = nullptr;
  }
  m_isCapturing = false;
}

bool WlrScreencopyProvider::isAvailable() const {
  return !QStandardPaths::findExecutable(QStringLiteral("grim")).isEmpty();
}

CaptureErrorCode
WlrScreencopyProvider::classifyGrimError(const QString &standardError) {
  const QString normalized = standardError.trimmed().toLower();
  const bool lacksSupport =
      normalized.contains(QStringLiteral("doesn't support")) ||
      normalized.contains(QStringLiteral("does not support"));
  const bool mentionsCapture =
      normalized.contains(QStringLiteral("screencopy")) ||
      normalized.contains(QStringLiteral("capture"));
  if (normalized.contains(
          QStringLiteral("doesn't support the screen capture protocol")) ||
      normalized.contains(
          QStringLiteral("does not support the screen capture protocol")) ||
      normalized.contains(QStringLiteral("screencopy protocol")) ||
      normalized.contains(QStringLiteral("unsupported protocol")) ||
      normalized.contains(QStringLiteral("wlr-screencopy")) ||
      normalized.contains(QStringLiteral("zwlr_screencopy")) ||
      normalized.contains(QStringLiteral("ext-image-copy-capture")) ||
      (lacksSupport && mentionsCapture)) {
    return CaptureErrorCode::PortalUnavailable;
  }
  if (normalized.contains(QStringLiteral("permission denied")) ||
      normalized.contains(QStringLiteral("access denied")) ||
      normalized.contains(QStringLiteral("not authorized"))) {
    return CaptureErrorCode::PermissionDenied;
  }
  return CaptureErrorCode::Unknown;
}

QRect WlrScreencopyProvider::parseHyprlandActiveWindow(
    const QByteArray &jsonData) {
  QJsonParseError parseError;
  const QJsonDocument doc = QJsonDocument::fromJson(jsonData, &parseError);
  if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
    return {};
  }

  const QJsonObject obj = doc.object();
  if (obj.value(QStringLiteral("hidden")).toBool(false)) {
    return {};
  }
  const QJsonValue atVal = obj.value(QStringLiteral("at"));
  const QJsonValue sizeVal = obj.value(QStringLiteral("size"));
  if (!atVal.isArray() || !sizeVal.isArray()) {
    return {};
  }
  const QJsonArray atArr = atVal.toArray();
  const QJsonArray sizeArr = sizeVal.toArray();
  if (atArr.size() < 2 || sizeArr.size() < 2) {
    return {};
  }
  if (!atArr.at(0).isDouble() || !atArr.at(1).isDouble() ||
      !sizeArr.at(0).isDouble() || !sizeArr.at(1).isDouble()) {
    return {};
  }

  const int x = atArr.at(0).toInt();
  const int y = atArr.at(1).toInt();
  const int w = sizeArr.at(0).toInt();
  const int h = sizeArr.at(1).toInt();
  if (w <= 0 || h <= 0) {
    return {};
  }
  return QRect(x, y, w, h);
}

QRect WlrScreencopyProvider::parseSwayFocusedWindow(
    const QByteArray &jsonData) {
  QJsonParseError parseError;
  const QJsonDocument doc = QJsonDocument::fromJson(jsonData, &parseError);
  if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
    return {};
  }
  return findFocusedSwayRect(doc.object());
}

QRect WlrScreencopyProvider::queryActiveWindowGeometry() const {
  if (!qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE")) {
    const QString hyprctl =
        QStandardPaths::findExecutable(QStringLiteral("hyprctl"));
    if (!hyprctl.isEmpty()) {
      QProcess proc;
      proc.start(hyprctl,
                 {QStringLiteral("-j"), QStringLiteral("activewindow")});
      if (proc.waitForFinished(1500) &&
          proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0) {
        const QRect rect =
            parseHyprlandActiveWindow(proc.readAllStandardOutput());
        if (rect.isValid() && !rect.isEmpty()) {
          return rect;
        }
      } else if (proc.state() != QProcess::NotRunning) {
        proc.kill();
        proc.waitForFinished(200);
      }
    }
  }

  if (!qEnvironmentVariableIsEmpty("SWAYSOCK")) {
    const QString swaymsg =
        QStandardPaths::findExecutable(QStringLiteral("swaymsg"));
    if (!swaymsg.isEmpty()) {
      QProcess proc;
      proc.start(swaymsg, {QStringLiteral("-t"), QStringLiteral("get_tree")});
      if (proc.waitForFinished(1500) &&
          proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0) {
        const QRect rect = parseSwayFocusedWindow(proc.readAllStandardOutput());
        if (rect.isValid() && !rect.isEmpty()) {
          return rect;
        }
      } else if (proc.state() != QProcess::NotRunning) {
        proc.kill();
        proc.waitForFinished(200);
      }
    }
  }

  return {};
}

void WlrScreencopyProvider::stopCapture(bool emitCancelled) {
  if (!m_isCapturing) {
    return;
  }

  m_isCapturing = false;
  if (m_timeoutTimer) {
    m_timeoutTimer->stop();
    m_timeoutTimer->disconnect(this);
    m_timeoutTimer->deleteLater();
    m_timeoutTimer = nullptr;
  }
  if (m_process) {
    m_process->disconnect(this);
    m_process->kill();
    m_process->deleteLater();
    m_process = nullptr;
  }
  if (emitCancelled) {
    emit captureCancelled();
  }
}

void WlrScreencopyProvider::cancel() { stopCapture(true); }

void WlrScreencopyProvider::capture(CaptureMode mode,
                                    const QVariantMap & /*options*/) {
  stopCapture(false);
  m_isCapturing = true;
  emit captureStarted(mode);

  QStringList grimArgs;
  QRect targetWindowRect;
  if (mode == CaptureMode::Window) {
    targetWindowRect = queryActiveWindowGeometry();
    if (targetWindowRect.isValid() && !targetWindowRect.isEmpty()) {
      grimArgs << QStringLiteral("-g")
               << QStringLiteral("%1,%2 %3x%4")
                      .arg(targetWindowRect.x())
                      .arg(targetWindowRect.y())
                      .arg(targetWindowRect.width())
                      .arg(targetWindowRect.height());
    } else {
      qInfo() << "[wlr-screencopy] Active window geometry unavailable; falling "
                 "back to full capture.";
    }
  }
  grimArgs << QStringLiteral("-t") << QStringLiteral("png")
           << QStringLiteral("-");

  auto *process = new QProcess(this);
  auto *timeout = new QTimer(this);
  timeout->setSingleShot(true);
  m_process = process;
  m_timeoutTimer = timeout;

  connect(timeout, &QTimer::timeout, this, [this, process, timeout]() {
    if (!m_isCapturing || process != m_process) {
      return;
    }
    m_isCapturing = false;
    m_process = nullptr;
    m_timeoutTimer = nullptr;
    process->kill();
    process->deleteLater();
    timeout->deleteLater();
    emit captureFailed(QStringLiteral("grim capture timed out."),
                       CaptureErrorCode::Timeout);
  });

  connect(process, &QProcess::errorOccurred, this,
          [this, process, timeout](QProcess::ProcessError error) {
            if (error != QProcess::FailedToStart || !m_isCapturing ||
                process != m_process) {
              return;
            }
            m_isCapturing = false;
            m_process = nullptr;
            m_timeoutTimer = nullptr;
            timeout->stop();
            process->deleteLater();
            timeout->deleteLater();
            emit captureFailed(
                QStringLiteral("grim process could not be started."),
                CaptureErrorCode::PortalUnavailable);
          });

  connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
          this,
          [this, process, timeout,
           targetWindowRect](int exitCode, QProcess::ExitStatus status) {
            if (!m_isCapturing || process != m_process) {
              return;
            }
            m_isCapturing = false;
            m_process = nullptr;
            m_timeoutTimer = nullptr;
            timeout->stop();

            const QByteArray stderrOutput = process->readAllStandardError();
            const QByteArray imageData = process->readAllStandardOutput();
            process->deleteLater();
            timeout->deleteLater();

            if (status != QProcess::NormalExit || exitCode != 0) {
              const QString error = QString::fromUtf8(stderrOutput).trimmed();
              emit captureFailed(
                  tr("grim ekran yakalama işlemi başarısız oldu: %1")
                      .arg(error.isEmpty() ? tr("Bilinmeyen hata") : error),
                  classifyGrimError(error));
              return;
            }

            QImage image;
            if (!image.loadFromData(imageData, "PNG") || image.isNull()) {
              emit captureFailed(
                  QStringLiteral("Invalid image stream returned by grim."),
                  CaptureErrorCode::InvalidImage);
              return;
            }
            const QRect reportedRect =
                (targetWindowRect.isValid() && !targetWindowRect.isEmpty())
                    ? targetWindowRect
                    : image.rect();
            emit captureReady(image, reportedRect);
          });

  process->start(QStringLiteral("grim"), grimArgs);
  timeout->start(6000);
}

} // namespace ro_screenshot
