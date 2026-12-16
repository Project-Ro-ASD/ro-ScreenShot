#pragma once

#include <QCoreApplication>
#include <QObject>
#include <QQmlEngine>
#include <QString>
#include <QTranslator>

namespace ro_screenshot {

class LanguageManager : public QObject {
  Q_OBJECT

  // Read-only: the language is taken from the system, never chosen in-app.
  Q_PROPERTY(QString currentLanguage READ currentLanguage NOTIFY
                 currentLanguageChanged)
  Q_PROPERTY(QString currentLanguageLabel READ currentLanguageLabel NOTIFY
                 currentLanguageChanged)

public:
  explicit LanguageManager(QCoreApplication *app, QQmlEngine *engine,
                           QTranslator *translator, QObject *parent = nullptr);
  ~LanguageManager() override = default;

  QString currentLanguage() const;
  QString currentLanguageLabel() const;

  Q_INVOKABLE QString displayNameForLanguage(const QString &languageCode) const;

signals:
  void currentLanguageChanged();

private:
  QString systemLanguageCode() const;
  void applyLanguage(const QString &code);
  bool loadLanguage(const QString &code);

  QCoreApplication *m_app{nullptr};
  QQmlEngine *m_engine{nullptr};
  QTranslator *m_translator{nullptr};
  QString m_currentLanguage{"en"};
};

} // namespace ro_screenshot
