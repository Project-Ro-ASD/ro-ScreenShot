#pragma once

#include <QObject>
#include <QString>

namespace ro_screenshot {

class AutostartManager : public QObject {
  Q_OBJECT
  Q_PROPERTY(bool autostartEnabled READ isAutostartEnabled WRITE
                 setAutostartEnabled NOTIFY autostartEnabledChanged)
  Q_PROPERTY(QString autostartFilePath READ autostartFilePath CONSTANT)

public:
  explicit AutostartManager(QObject *parent = nullptr);
  ~AutostartManager() override = default;

  Q_INVOKABLE bool isAutostartEnabled() const;
  Q_INVOKABLE bool setAutostartEnabled(bool enabled);
  Q_INVOKABLE QString autostartFilePath() const;

signals:
  void autostartEnabledChanged();

private:
  QString m_desktopFileName{QStringLiteral("org.ro_asd.ro_screenshot.desktop")};
};

} // namespace ro_screenshot
