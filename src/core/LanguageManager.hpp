#pragma once

#include <QCoreApplication>
#include <QObject>
#include <QQmlEngine>
#include <QString>
#include <QTranslator>
#include <QVariantList>

namespace ro_screenshot {

class LanguageManager : public QObject {
  Q_OBJECT

  Q_PROPERTY(QString currentLanguage READ currentLanguage NOTIFY
                 currentLanguageChanged)
  Q_PROPERTY(QString currentLanguageLabel READ currentLanguageLabel NOTIFY
                 currentLanguageChanged)
  Q_PROPERTY(bool followSystemLanguage READ followSystemLanguage NOTIFY
                 currentLanguageChanged)
  Q_PROPERTY(QVariantList supportedLanguages READ supportedLanguages CONSTANT)

public:
  explicit LanguageManager(QCoreApplication *app, QQmlEngine *engine,
                           QTranslator *translator, QObject *parent = nullptr);
  ~LanguageManager() override = default;

  void setEngine(QQmlEngine *engine);

  QString currentLanguage() const;
  QString currentLanguageLabel() const;
  bool followSystemLanguage() const;
  QVariantList supportedLanguages() const;

  Q_INVOKABLE bool setLanguage(const QString &languageCode);
  Q_INVOKABLE void resetToSystemLanguage();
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
  bool m_followSystemLanguage{true};
};

} // namespace ro_screenshot
