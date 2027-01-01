#include "ScreenRecorderEngine.hpp"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QRandomGenerator>
#include <QRectF>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUuid>
#ifdef Q_OS_UNIX
#include <csignal>
#include <sys/types.h>
#endif

namespace ro_screenshot {

ScreenRecorderEngine::ScreenRecorderEngine(QObject *parent)
    : QObject(parent), m_durationTimer(new QTimer(this)),
      m_audioTimer(new QTimer(this)), m_gifDurationTimer(new QTimer(this)) {
  m_durationTimer->setInterval(1000);
  connect(m_durationTimer, &QTimer::timeout, this,
          &ScreenRecorderEngine::handleDurationTick);

  m_audioTimer->setInterval(100);
  connect(m_audioTimer, &QTimer::timeout, this,
          &ScreenRecorderEngine::handleAudioPulse);

  m_gifDurationTimer->setSingleShot(true);
  connect(m_gifDurationTimer, &QTimer::timeout, this, [this]() {
    if (isRecording()) {
      stopRecording();
    }
  });
}

ScreenRecorderEngine::~ScreenRecorderEngine() {
  m_durationTimer->stop();
  m_audioTimer->stop();
  m_gifDurationTimer->stop();
  m_audioLevel = 0.0;

  if (m_recorderProcess) {
    m_recorderProcess->disconnect(this);
    if (m_recorderProcess->state() != QProcess::NotRunning) {
      m_recorderProcess->kill();
      m_recorderProcess->waitForFinished(2000);
    }
    delete m_recorderProcess;
    m_recorderProcess = nullptr;
  }

  if (m_state != RecordingState::Idle && !m_options.outputPath.isEmpty() &&
      QFile::exists(m_options.outputPath)) {
    QFile::remove(m_options.outputPath);
  }
  if (!m_tempVideoPath.isEmpty() && QFile::exists(m_tempVideoPath)) {
    QFile::remove(m_tempVideoPath);
  }
  m_tempVideoPath.clear();
  m_state = RecordingState::Idle;
}

bool ScreenRecorderEngine::isRecording() const {
  return m_state == RecordingState::Recording ||
         m_state == RecordingState::Paused;
}

bool ScreenRecorderEngine::isPaused() const {
  return m_state == RecordingState::Paused;
}

ScreenRecorderEngine::RecordingState ScreenRecorderEngine::state() const {
  return m_state;
}

int ScreenRecorderEngine::recordingDurationSeconds() const {
  return m_elapsedSeconds;
}

QString ScreenRecorderEngine::formattedDuration() const {
  int m = m_elapsedSeconds / 60;
  int s = m_elapsedSeconds % 60;
  return QString("%1:%2").arg(m, 2, 10, QChar('0')).arg(s, 2, 10, QChar('0'));
}

double ScreenRecorderEngine::audioLevel() const { return m_audioLevel; }

bool ScreenRecorderEngine::micEnabled() const { return m_micEnabled; }

void ScreenRecorderEngine::setMicEnabled(bool enabled) {
  if (m_micEnabled != enabled) {
    m_micEnabled = enabled;
    emit micChanged();
  }
}

bool ScreenRecorderEngine::systemAudioEnabled() const {
  return m_systemAudioEnabled;
}

void ScreenRecorderEngine::setSystemAudioEnabled(bool enabled) {
  if (m_systemAudioEnabled != enabled) {
    m_systemAudioEnabled = enabled;
    emit systemAudioChanged();
  }
}

bool ScreenRecorderEngine::webcamPiPEnabled() const {
  return m_webcamPiPEnabled;
}

void ScreenRecorderEngine::setWebcamPiPEnabled(bool enabled) {
  if (m_webcamPiPEnabled != enabled) {
    m_webcamPiPEnabled = enabled;
    emit webcamPiPChanged();
  }
}

void ScreenRecorderEngine::handleDurationTick() {
  if (m_state == RecordingState::Recording) {
    m_elapsedSeconds++;
    emit durationChanged();
  }
}

void ScreenRecorderEngine::handleAudioPulse() {
  if (m_state == RecordingState::Recording &&
      (m_micEnabled || m_systemAudioEnabled)) {
    // Simulated dynamic VU meter amplitude
    m_audioLevel = 0.2 + (QRandomGenerator::global()->generateDouble() * 0.65);
    emit audioLevelChanged();
  } else if (m_audioLevel > 0.0) {
    m_audioLevel = 0.0;
    emit audioLevelChanged();
  }
}

void ScreenRecorderEngine::handleRecorderError(QProcess::ProcessError) {
  auto *proc = qobject_cast<QProcess *>(sender());
  if (!proc || proc != m_recorderProcess) {
    return;
  }
  if (m_state == RecordingState::Idle || m_state == RecordingState::Encoding) {
    return;
  }

  const QString errMsg = proc->errorString();
  m_durationTimer->stop();
  m_audioTimer->stop();
  m_gifDurationTimer->stop();
  m_audioLevel = 0.0;

  m_recorderProcess = nullptr;
  proc->disconnect(this);
  proc->deleteLater();

  if (!m_tempVideoPath.isEmpty() && QFile::exists(m_tempVideoPath)) {
    QFile::remove(m_tempVideoPath);
  }
  m_tempVideoPath.clear();

  m_state = RecordingState::Idle;
  emit audioLevelChanged();
  emit stateChanged();
  emit recordingFailed(tr("Recorder process error: %1").arg(errMsg));
}

void ScreenRecorderEngine::handleRecorderFinished(
    int exitCode, QProcess::ExitStatus exitStatus) {
  auto *proc = qobject_cast<QProcess *>(sender());
  if (!proc || proc != m_recorderProcess) {
    return;
  }
  if (m_state == RecordingState::Idle || m_state == RecordingState::Encoding) {
    return;
  }

  m_durationTimer->stop();
  m_audioTimer->stop();
  m_gifDurationTimer->stop();
  m_audioLevel = 0.0;

  m_recorderProcess = nullptr;
  proc->disconnect(this);
  proc->deleteLater();

  const QString tempVideoPath = m_tempVideoPath;
  m_tempVideoPath.clear();

  if (exitStatus != QProcess::NormalExit || exitCode != 0) {
    if (!tempVideoPath.isEmpty() && QFile::exists(tempVideoPath)) {
      QFile::remove(tempVideoPath);
    }
    m_state = RecordingState::Idle;
    emit audioLevelChanged();
    emit stateChanged();
    emit recordingFailed(
        tr("Recorder process exited unexpectedly (code %1).").arg(exitCode));
    return;
  }

  bool gifConverted = true;
  if (!tempVideoPath.isEmpty()) {
    m_state = RecordingState::Encoding;
    emit audioLevelChanged();
    emit stateChanged();

    const int gifFps = m_options.gifFramerate > 0 ? m_options.gifFramerate : 15;
    gifConverted =
        convertTempVideoToGif(tempVideoPath, m_options.outputPath, gifFps);
    if (QFile::exists(tempVideoPath)) {
      QFile::remove(tempVideoPath);
    }
    if (!gifConverted && QFile::exists(m_options.outputPath)) {
      QFile::remove(m_options.outputPath);
    }
  } else {
    emit audioLevelChanged();
  }

  m_state = RecordingState::Idle;
  emit stateChanged();

  if (!gifConverted) {
    emit recordingFailed(tr("Failed to convert recording to GIF."));
  } else {
    emit recordingFinished(m_options.outputPath, m_options.produceGif);
  }
}

bool ScreenRecorderEngine::startRecordingWithOptions(
    const QVariantMap &options) {
  RecordingOptions parsed;
  if (options.contains(QStringLiteral("outputPath"))) {
    parsed.outputPath = options.value(QStringLiteral("outputPath")).toString();
  }
  if (options.contains(QStringLiteral("targetRegion"))) {
    const QVariant regionVar = options.value(QStringLiteral("targetRegion"));
    if (regionVar.metaType().id() == QMetaType::QRect) {
      parsed.targetRegion = regionVar.toRect();
    } else if (regionVar.metaType().id() == QMetaType::QRectF) {
      parsed.targetRegion = regionVar.toRectF().toAlignedRect();
    } else if (regionVar.canConvert<QRect>()) {
      parsed.targetRegion = regionVar.toRect();
    } else if (regionVar.canConvert<QVariantMap>()) {
      const QVariantMap regionMap = regionVar.toMap();
      if (regionMap.contains(QStringLiteral("width")) &&
          regionMap.contains(QStringLiteral("height"))) {
        parsed.targetRegion =
            QRect(regionMap.value(QStringLiteral("x")).toInt(),
                  regionMap.value(QStringLiteral("y")).toInt(),
                  regionMap.value(QStringLiteral("width")).toInt(),
                  regionMap.value(QStringLiteral("height")).toInt());
      }
    }
  }
  if (options.contains(QStringLiteral("framerate"))) {
    bool ok = false;
    const int fps = options.value(QStringLiteral("framerate")).toInt(&ok);
    if (ok && fps > 0) {
      parsed.framerate = fps;
    }
  }
  if (options.contains(QStringLiteral("gifFramerate"))) {
    bool ok = false;
    const int gifFps = options.value(QStringLiteral("gifFramerate")).toInt(&ok);
    if (ok && gifFps > 0) {
      parsed.gifFramerate = gifFps;
    }
  }
  if (options.contains(QStringLiteral("produceGif"))) {
    parsed.produceGif = options.value(QStringLiteral("produceGif")).toBool();
  }
  if (options.contains(QStringLiteral("recordMic"))) {
    parsed.recordMic = options.value(QStringLiteral("recordMic")).toBool();
  }
  if (options.contains(QStringLiteral("recordSystemAudio"))) {
    parsed.recordSystemAudio =
        options.value(QStringLiteral("recordSystemAudio")).toBool();
  }
  if (options.contains(QStringLiteral("cameraOverlay"))) {
    parsed.cameraOverlay =
        options.value(QStringLiteral("cameraOverlay")).toBool();
  }
  return startRecording(parsed);
}

bool ScreenRecorderEngine::startRecording(const RecordingOptions &options) {
  if (m_state != RecordingState::Idle) {
    return false;
  }
  if (options.outputPath.trimmed().isEmpty()) {
    emit recordingFailed(tr("Recording output path is empty."));
    return false;
  }

  // Recording pipeline hook (wf-recorder on Wayland, ffmpeg x11grab otherwise)
  const bool isWayland = QGuiApplication::platformName().contains(
      QStringLiteral("wayland"), Qt::CaseInsensitive);
  const QString wfRecorder =
      isWayland ? QStandardPaths::findExecutable(QStringLiteral("wf-recorder"))
                : QString();
  const QString ffmpeg =
      QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
  if (wfRecorder.isEmpty() && ffmpeg.isEmpty()) {
    emit recordingFailed(tr(
        "No supported screen recorder found (install wf-recorder or ffmpeg)."));
    return false;
  }
  if (!wfRecorder.isEmpty() && options.produceGif && ffmpeg.isEmpty()) {
    emit recordingFailed(
        tr("GIF recording with wf-recorder requires ffmpeg for conversion."));
    return false;
  }

  m_options = options;
  m_tempVideoPath.clear();
  setMicEnabled(options.recordMic);
  setSystemAudioEnabled(options.recordSystemAudio);

  m_elapsedSeconds = 0;
  m_state = RecordingState::Recording;
  m_durationTimer->start();
  m_audioTimer->start();

  emit stateChanged();
  emit durationChanged();

  m_recorderProcess = new QProcess(this);
  connect(m_recorderProcess, &QProcess::errorOccurred, this,
          &ScreenRecorderEngine::handleRecorderError);
  connect(m_recorderProcess,
          QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
          &ScreenRecorderEngine::handleRecorderFinished);

  QString prog;
  QStringList args;

  if (!wfRecorder.isEmpty()) {
    prog = wfRecorder;
    if (options.targetRegion.isValid() && !options.targetRegion.isEmpty()) {
      args << QStringLiteral("-g")
           << QStringLiteral("%1,%2 %3x%4")
                  .arg(options.targetRegion.x())
                  .arg(options.targetRegion.y())
                  .arg(options.targetRegion.width())
                  .arg(options.targetRegion.height());
    }
    if (!options.produceGif &&
        (options.recordMic || options.recordSystemAudio)) {
      args << QStringLiteral("-a");
    }
    if (options.produceGif) {
      m_tempVideoPath =
          QStringLiteral("%1/ro_rec_%2_%3.mp4")
              .arg(QDir::tempPath(),
                   QString::number(QDateTime::currentMSecsSinceEpoch()),
                   QUuid::createUuid().toString(QUuid::Id128));
      args << QStringLiteral("-f") << m_tempVideoPath;
    } else {
      args << QStringLiteral("-f") << options.outputPath;
    }
  } else {
    prog = ffmpeg;
    const QString displayEnv =
        qEnvironmentVariable("DISPLAY", QStringLiteral(":0.0"));
    QString inputTarget =
        displayEnv.isEmpty() ? QStringLiteral(":0.0") : displayEnv;
    const int effectiveFps =
        options.produceGif
            ? (options.gifFramerate > 0 ? options.gifFramerate : 15)
            : (options.framerate > 0 ? options.framerate : 30);
    args << QStringLiteral("-y") << QStringLiteral("-f")
         << QStringLiteral("x11grab") << QStringLiteral("-framerate")
         << QString::number(effectiveFps);
    if (options.targetRegion.isValid() && !options.targetRegion.isEmpty()) {
      args << QStringLiteral("-video_size")
           << QStringLiteral("%1x%2")
                  .arg(options.targetRegion.width())
                  .arg(options.targetRegion.height());
      inputTarget += QStringLiteral("+%1,%2")
                         .arg(options.targetRegion.x())
                         .arg(options.targetRegion.y());
    }
    args << QStringLiteral("-i") << inputTarget;
#ifdef Q_OS_LINUX
    if (!options.produceGif &&
        (options.recordMic || options.recordSystemAudio)) {
      const QString runtimeDir = qEnvironmentVariable("XDG_RUNTIME_DIR");
      const bool hasPulse =
          !qEnvironmentVariable("PULSE_SERVER").isEmpty() ||
          (!runtimeDir.isEmpty() &&
           QFile::exists(runtimeDir + QStringLiteral("/pulse/native")));
      if (hasPulse) {
        args << QStringLiteral("-f") << QStringLiteral("pulse")
             << QStringLiteral("-i") << QStringLiteral("default");
      }
    }
#endif
    args << options.outputPath;
  }

  m_recorderProcess->start(prog, args);
  return true;
}

bool ScreenRecorderEngine::startRegionGif(const QRect &region, int durationSec,
                                          const QString &outputPath) {
  RecordingOptions opt;
  opt.produceGif = true;
  opt.targetRegion = region;
  opt.framerate = 15;
  opt.gifFramerate = 15;

  if (outputPath.isEmpty()) {
    QString picDir =
        QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    opt.outputPath =
        QString("%1/ro-ScreenShot_%2.gif")
            .arg(picDir)
            .arg(QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss"));
  } else {
    opt.outputPath = outputPath;
  }

  bool ok = startRecording(opt);
  if (ok && durationSec > 0) {
    m_gifDurationTimer->start(durationSec * 1000);
  }
  return ok;
}

bool ScreenRecorderEngine::pauseRecording() {
  if (m_state != RecordingState::Recording) {
    return false;
  }
#ifdef Q_OS_UNIX
  if (m_recorderProcess && m_recorderProcess->state() != QProcess::NotRunning) {
    const qint64 pid = m_recorderProcess->processId();
    if (pid > 0) {
      ::kill(static_cast<pid_t>(pid), SIGSTOP);
    }
  }
#endif
  m_state = RecordingState::Paused;
  m_durationTimer->stop();
  m_audioTimer->stop();
  m_audioLevel = 0.0;
  emit audioLevelChanged();
  emit stateChanged();
  return true;
}

bool ScreenRecorderEngine::resumeRecording() {
  if (m_state != RecordingState::Paused) {
    return false;
  }
#ifdef Q_OS_UNIX
  if (m_recorderProcess && m_recorderProcess->state() != QProcess::NotRunning) {
    const qint64 pid = m_recorderProcess->processId();
    if (pid > 0) {
      ::kill(static_cast<pid_t>(pid), SIGCONT);
    }
  }
#endif
  m_state = RecordingState::Recording;
  m_durationTimer->start();
  m_audioTimer->start();
  emit stateChanged();
  return true;
}

bool ScreenRecorderEngine::stopRecording() {
  if (!isRecording()) {
    return false;
  }

  const bool wasPaused = (m_state == RecordingState::Paused);
  m_durationTimer->stop();
  m_audioTimer->stop();
  m_gifDurationTimer->stop();
  m_audioLevel = 0.0;
  emit audioLevelChanged();

  m_state = RecordingState::Encoding;
  emit stateChanged();

  if (m_recorderProcess) {
    QProcess *proc = m_recorderProcess;
    m_recorderProcess = nullptr;
    proc->disconnect(this);
    if (proc->state() == QProcess::Starting) {
      proc->waitForStarted(1000);
    }
    if (proc->state() != QProcess::NotRunning) {
#ifdef Q_OS_UNIX
      if (wasPaused) {
        const qint64 pid = proc->processId();
        if (pid > 0) {
          ::kill(static_cast<pid_t>(pid), SIGCONT);
        }
      }
#else
      Q_UNUSED(wasPaused);
#endif
      proc->terminate();
      if (!proc->waitForFinished(4000)) {
        proc->kill();
        proc->waitForFinished(2000);
      }
    }
    proc->deleteLater();
  } else {
    Q_UNUSED(wasPaused);
  }

  const QString tempVideoPath = m_tempVideoPath;
  m_tempVideoPath.clear();

  bool gifConverted = true;
  if (!tempVideoPath.isEmpty()) {
    const int gifFps = m_options.gifFramerate > 0 ? m_options.gifFramerate : 15;
    gifConverted =
        convertTempVideoToGif(tempVideoPath, m_options.outputPath, gifFps);
    if (QFile::exists(tempVideoPath)) {
      QFile::remove(tempVideoPath);
    }
    if (!gifConverted && QFile::exists(m_options.outputPath)) {
      QFile::remove(m_options.outputPath);
    }
  }

  m_state = RecordingState::Idle;
  emit stateChanged();

  if (!gifConverted) {
    emit recordingFailed(tr("Failed to convert recording to GIF."));
    return true;
  }

  const QFileInfo outputInfo(m_options.outputPath);
  if (outputInfo.exists() && outputInfo.isFile() && outputInfo.size() > 0) {
    emit recordingFinished(m_options.outputPath, m_options.produceGif);
  } else {
    emit recordingFailed(tr("Recording did not produce a valid output file."));
  }
  return true;
}

void ScreenRecorderEngine::cancelRecording() {
  m_durationTimer->stop();
  m_audioTimer->stop();
  m_gifDurationTimer->stop();
  m_audioLevel = 0.0;
  emit audioLevelChanged();

  if (m_recorderProcess) {
    QProcess *proc = m_recorderProcess;
    m_recorderProcess = nullptr;
    proc->disconnect(this);
    if (proc->state() != QProcess::NotRunning) {
      proc->kill();
      proc->waitForFinished(2000);
    }
    proc->deleteLater();
  }
  if (!m_options.outputPath.isEmpty() && QFile::exists(m_options.outputPath)) {
    QFile::remove(m_options.outputPath);
  }
  if (!m_tempVideoPath.isEmpty() && QFile::exists(m_tempVideoPath)) {
    QFile::remove(m_tempVideoPath);
  }
  m_tempVideoPath.clear();
  m_state = RecordingState::Idle;
  emit stateChanged();
}

bool ScreenRecorderEngine::convertTempVideoToGif(const QString &tempVideoPath,
                                                 const QString &gifPath,
                                                 int fps) const {
  const QFileInfo srcInfo(tempVideoPath);
  if (!srcInfo.exists() || !srcInfo.isFile() || srcInfo.size() <= 0 ||
      gifPath.trimmed().isEmpty()) {
    return false;
  }

  const QString ffmpeg =
      QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
  if (ffmpeg.isEmpty()) {
    return false;
  }

  const int effectiveFps = fps > 0 ? fps : 15;
  QProcess process;
  process.start(
      ffmpeg,
      QStringList{
          QStringLiteral("-y"), QStringLiteral("-i"), tempVideoPath,
          QStringLiteral("-vf"),
          QStringLiteral(
              "fps=%1,split[s0][s1];[s0]palettegen[p];[s1][p]paletteuse")
              .arg(effectiveFps),
          gifPath});

  if (!process.waitForFinished(30000)) {
    process.kill();
    process.waitForFinished(2000);
    return false;
  }
  return process.exitStatus() == QProcess::NormalExit &&
         process.exitCode() == 0;
}

bool ScreenRecorderEngine::generateGifFromFrames(const QVector<QImage> &frames,
                                                 const QString &outputPath,
                                                 int fps) {
  if (frames.isEmpty() || outputPath.isEmpty()) {
    return false;
  }

  const QString ffmpeg =
      QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
  if (ffmpeg.isEmpty()) {
    return false;
  }

  QTemporaryDir tempDir;
  if (!tempDir.isValid()) {
    return false;
  }

  for (qsizetype i = 0; i < frames.size(); ++i) {
    const QString framePath = QStringLiteral("%1/frame_%2.png")
                                  .arg(tempDir.path())
                                  .arg(i, 5, 10, QLatin1Char('0'));
    if (!frames[i].save(framePath, "PNG")) {
      return false;
    }
  }

  QProcess process;
  process.start(
      ffmpeg,
      QStringList{
          QStringLiteral("-y"), QStringLiteral("-framerate"),
          QString::number(fps > 0 ? fps : 15), QStringLiteral("-i"),
          tempDir.path() + QStringLiteral("/frame_%05d.png"),
          QStringLiteral("-vf"),
          QStringLiteral("split[s0][s1];[s0]palettegen[p];[s1][p]paletteuse"),
          outputPath});

  if (!process.waitForFinished(15000)) {
    process.kill();
    process.waitForFinished(2000);
    return false;
  }
  return process.exitStatus() == QProcess::NormalExit &&
         process.exitCode() == 0;
}

} // namespace ro_screenshot
