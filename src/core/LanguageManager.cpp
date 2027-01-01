#include "LanguageManager.hpp"
#include <QDir>
#include <QLocale>
#include <QSettings>
#include <QVariantMap>

namespace ro_screenshot {

namespace {
struct LanguageEntry {
  const char *code;
  const char *nativeLabel;
  const char *label;
};

constexpr LanguageEntry kSupportedLanguages[] = {
    {"en", "English", "English"},
    {"tr", "Türkçe", "Turkish"},
    {"de", "Deutsch", "German"},
    {"es", "Español", "Spanish"},
    {"fr", "Français", "French"},
    {"it", "Italiano", "Italian"},
    {"pt_BR", "Português (BR)", "Portuguese (Brazil)"},
    {"ru", "Русский", "Russian"},
    {"uk", "Українська", "Ukrainian"},
    {"pl", "Polski", "Polish"},
    {"nl", "Nederlands", "Dutch"},
    {"zh_CN", "简体中文", "Chinese (Simplified)"},
    {"ja", "日本語", "Japanese"},
    {"ko", "한국어", "Korean"}};

QString normalizeLanguageCode(const QString &raw) {
  QString norm = raw.trimmed().replace('-', '_');
  if (norm.isEmpty()) {
    return {};
  }
  const QString lower = norm.toLower();
  if (lower == QStringLiteral("pt_br") || lower == QStringLiteral("pt")) {
    return QStringLiteral("pt_BR");
  }
  if (lower == QStringLiteral("zh_cn") || lower == QStringLiteral("zh_hans") ||
      lower == QStringLiteral("zh")) {
    return QStringLiteral("zh_CN");
  }
  return lower.section('_', 0, 0);
}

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
  // Drop deprecated legacy keys from older versions.
  QSettings settings("ro-asd", "ro-screenshot");
  settings.remove("General/FollowSystemLanguage");
  settings.remove("General/LanguageOverride");
  settings.remove("General/Language");

  const QString selected =
      normalizeLanguageCode(settings.value("General/SelectedLanguage").toString());
  if (!selected.isEmpty() && isSupported(selected)) {
    m_followSystemLanguage = false;
    applyLanguage(selected);
  } else {
    m_followSystemLanguage = true;
    applyLanguage(systemLanguageCode());
  }
}

void LanguageManager::setEngine(QQmlEngine *engine) {
  m_engine = engine;
  if (m_engine) {
    m_engine->setUiLanguage(m_currentLanguage);
    m_engine->retranslate();
  }
}

QString LanguageManager::currentLanguage() const { return m_currentLanguage; }

QString LanguageManager::currentLanguageLabel() const {
  return displayNameForLanguage(m_currentLanguage);
}

bool LanguageManager::followSystemLanguage() const {
  return m_followSystemLanguage;
}

QVariantList LanguageManager::supportedLanguages() const {
  QVariantList list;
  for (const auto &entry : kSupportedLanguages) {
    QVariantMap item;
    item.insert(QStringLiteral("code"), QString::fromLatin1(entry.code));
    item.insert(QStringLiteral("nativeLabel"),
                QString::fromUtf8(entry.nativeLabel));
    item.insert(QStringLiteral("label"), QString::fromLatin1(entry.label));
    list.append(item);
  }
  return list;
}

bool LanguageManager::setLanguage(const QString &languageCode) {
  const QString code = normalizeLanguageCode(languageCode);
  if (!isSupported(code)) {
    return false;
  }
  QSettings settings("ro-asd", "ro-screenshot");
  settings.setValue("General/SelectedLanguage", code);
  m_followSystemLanguage = false;
  applyLanguage(code);
  return true;
}

void LanguageManager::resetToSystemLanguage() {
  QSettings settings("ro-asd", "ro-screenshot");
  settings.remove("General/SelectedLanguage");
  m_followSystemLanguage = true;
  applyLanguage(systemLanguageCode());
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
    const QString code = normalizeLanguageCode(language);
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
  emit currentLanguageChanged();
}

bool LanguageManager::loadLanguage(const QString &code) {
  if (!m_app || !m_translator) {
    return false;
  }

  m_app->removeTranslator(m_translator);

  bool loaded = false;
  QString qmPath = QString(":/i18n/ro-screenshot_%1.qm").arg(code);

  loaded = m_translator->load(qmPath);

  if (loaded) {
    m_app->installTranslator(m_translator);
  }

  if (m_engine) {
    m_engine->setUiLanguage(code);
    m_engine->retranslate();
  }
  return loaded;
}

} // namespace ro_screenshot
