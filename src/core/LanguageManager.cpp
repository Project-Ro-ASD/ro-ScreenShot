#include "LanguageManager.hpp"
#include <QDir>
#include <QLocale>
#include <QSettings>

namespace ro_screenshot {

namespace {
struct LanguageEntry {
  const char *code;
  const char *nativeLabel;
  const char *label;
};

constexpr LanguageEntry kSupportedLanguages[] = {{"tr", "Türkçe", "Turkish"},
                                                 {"en", "English", "English"},
                                                 {"de", "Deutsch", "German"},
                                                 {"es", "Español", "Spanish"}};

bool isSupported(const QString &code) {
  for (const auto &entry : kSupportedLanguages) {
    if (QString::fromLatin1(entry.code) == code) {
      return true;
    }
  }
  return false;
}
} // namespace

LanguageManager::LanguageManager(QCoreApplication *app, QQmlEngine *engine,
                                 QTranslator *translator, QObject *parent)
    : QObject(parent), m_app(app), m_engine(engine), m_translator(translator) {
  // The interface language always follows the system (KDE "Region & Language").
  // Older versions could store a manual override; drop it so it no longer wins.
  QSettings settings("ro-asd", "ro-screenshot");
  settings.remove("General/FollowSystemLanguage");
  settings.remove("General/LanguageOverride");
  settings.remove("General/Language");
  applyLanguage(systemLanguageCode());
}

QString LanguageManager::currentLanguage() const { return m_currentLanguage; }

QString LanguageManager::currentLanguageLabel() const {
  return displayNameForLanguage(m_currentLanguage);
}

QString
LanguageManager::displayNameForLanguage(const QString &languageCode) const {
  for (const auto &entry : kSupportedLanguages) {
    if (QString::fromLatin1(entry.code) == languageCode) {
      return QString::fromUtf8(entry.nativeLabel);
    }
  }
  return languageCode;
}

QString LanguageManager::systemLanguageCode() const {
  // uiLanguages() honours the ordered KDE/LANGUAGE list (e.g. "tr:en_US"), not
  // only LANG; the first language we have a translation for wins.
  for (const QString &language : QLocale::system().uiLanguages()) {
    QString code = language.trimmed().toLower();
    code = code.section('-', 0, 0).section('_', 0, 0);
    if (isSupported(code)) {
      return code;
    }
  }
  return QStringLiteral("en");
}

void LanguageManager::applyLanguage(const QString &code) {
  if (m_currentLanguage == code && m_app && m_translator &&
      !m_translator->isEmpty()) {
    return;
  }
  loadLanguage(code);
  m_currentLanguage = code;
}

bool LanguageManager::loadLanguage(const QString &code) {
  if (!m_app || !m_translator || !m_engine) {
    return false;
  }

  m_app->removeTranslator(m_translator);

  bool loaded = false;
  QString qmPath = QString(":/i18n/ro-screenshot_%1.qm").arg(code);

  loaded = m_translator->load(qmPath);

  if (loaded) {
    m_app->installTranslator(m_translator);
  }

  m_engine->setUiLanguage(code);
  m_engine->retranslate();
  return true;
}

} // namespace ro_screenshot
